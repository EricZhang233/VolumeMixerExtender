#include <winsock2.h>
#include "WsaBridge.h"
#include "WsaAdb.h"
#include "UserSettings.h"
#include "AppIcons.h"
#include "AudioInterop.h"
#include "AudioDeviceManager.h"
#include "Strings.h"
#include "Logger.h"
#include <appmodel.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <wrl/client.h>
#include <map>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <charconv>
#include <stdexcept>

namespace vmex::wsa
{
    using Microsoft::WRL::ComPtr;
    constexpr auto Routes = L"Software\\EricSoft\\VolumeMixerExtender\\WsaRoutes";
    static std::atomic_uint64_t routeRevision{};

    std::wstring Route(DWORD id)
    {
        wchar_t value[1024]{};
        DWORD bytes = sizeof(value);
        if (RegGetValueW(HKEY_CURRENT_USER, Routes, std::to_wstring(id).c_str(), RRF_RT_REG_SZ,
            nullptr, value, &bytes) != ERROR_SUCCESS) return {};
        return value;
    }

    bool SetRoute(DWORD id, std::wstring_view device)
    {
        std::wstring value(device);
        if (RegSetKeyValueW(HKEY_CURRENT_USER, Routes, std::to_wstring(id).c_str(), REG_SZ,
            value.c_str(), DWORD((value.size()+1)*sizeof(wchar_t))) != ERROR_SUCCESS) return false;
        ++routeRevision;
        return true;
    }

    static bool Installed()
    {
        UINT32 count = 0, length = 0;
        return GetPackagesByPackageFamily(PackageFamily,
            &count, nullptr, &length, nullptr) == ERROR_INSUFFICIENT_BUFFER && count > 0;
    }

    static void Check(HRESULT status)
    {
        if (FAILED(status)) throw std::runtime_error("WSA render failed");
    }

    struct Output
    {
        ComPtr<IAudioClient> client;
        ComPtr<IAudioRenderClient> renderer;
        ComPtr<ISimpleAudioVolume> volume;
        UINT32 capacity{};
        std::wstring endpoint;

        Output(DWORD id, const std::wstring& name, const std::wstring& target, Output* previous)
        {
            ComPtr<IMMDeviceEnumerator> devices;
            Check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices)));
            ComPtr<IMMDevice> device;
            DWORD state{};
            if (target.empty() || FAILED(devices->GetDevice(target.c_str(), &device)) ||
                FAILED(device->GetState(&state)) || state != DEVICE_STATE_ACTIVE)
            {
                device.Reset();
                Check(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &device));
            }
            LPWSTR raw{};
            Check(device->GetId(&raw));
            endpoint = raw;
            CoTaskMemFree(raw);
            Check(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client));
            WAVEFORMATEX format{WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0};
            auto group = Group;
            group.Data1 = id;
            Check(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0, &format, &group));
            ComPtr<IAudioSessionControl> session;
            Check(client->GetService(IID_PPV_ARGS(&session)));
            const auto displayName = text::Embedded().ResolveFormat(L"audio.session.android", { name });
            Check(session->SetDisplayName(displayName.c_str(), nullptr));
            Check(session->SetGroupingParam(&group, nullptr));
            Check(client->GetService(IID_PPV_ARGS(&volume)));
            if (previous)
            {
                float level{};
                BOOL muted{};
                if (SUCCEEDED(previous->volume->GetMasterVolume(&level))) Check(volume->SetMasterVolume(level, nullptr));
                if (SUCCEEDED(previous->volume->GetMute(&muted))) Check(volume->SetMute(muted, nullptr));
            }
            Check(client->GetBufferSize(&capacity));
            Check(client->GetService(IID_PPV_ARGS(&renderer)));
            Check(client->Start());
        }

        void Play(std::stop_token stop, std::string_view bytes)
        {
            while (!bytes.empty() && !stop.stop_requested())
            {
                UINT32 padding{};
                Check(client->GetCurrentPadding(&padding));
                UINT32 frames = (std::min)(capacity - padding, UINT32(bytes.size()/4));
                if (!frames)
                {
                    Sleep(2);
                    continue;
                }
                BYTE* destination{};
                Check(renderer->GetBuffer(frames, &destination));
                memcpy(destination, bytes.data(), frames*4);
                Check(renderer->ReleaseBuffer(frames, 0));
                bytes.remove_prefix(frames*4);
            }
        }
    };

    class Stream
    {
        std::mutex mutex;
        std::condition_variable_any ready;
        std::deque<std::string> queue;
        std::jthread worker;

        void Render(std::stop_token stop, DWORD id, const std::wstring& name)
        {
            std::unique_ptr<Output> output;
            uint64_t revision = 0;
            std::wstring target;
            while (!stop.stop_requested())
            {
                std::unique_lock lock(mutex);
                if (!ready.wait(lock, stop, [&] { return !queue.empty(); })) return;
                auto samples = std::move(queue.front());
                queue.pop_front();
                lock.unlock();
                const auto current = routeRevision.load();
                if (!output || revision != current)
                {
                    auto requested = Route(id);
                    std::wstring fallback;
                    if (!output || requested != target || (requested.empty() &&
                        vmex::audio::detail::GetDefaultEndpointId(eRender, fallback) && fallback != output->endpoint))
                    {
                        output = std::make_unique<Output>(id, name, requested, output.get());
                        target = std::move(requested);
                        log::Logger::Instance().WriteFormat(log::Level::Info, L"wsa",
                            L"Android audio output started uid={0}", { std::to_wstring(id & 0xFFFFFF) });
                    }
                    revision = current;
                }
                output->Play(stop, samples);
            }
        }

    public:
        std::atomic_bool failed{};
        Stream(unsigned uid, std::wstring name)
        {
            worker = std::jthread([this, uid, name = std::move(name)](std::stop_token token)
            {
                if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
                {
                    failed = true;
                    return;
                }
                try { Render(token, Tag | uid, name); }
                catch (...)
                {
                    failed = true;
                    log::Logger::Instance().WriteException(L"wsa", L"Android audio route closed");
                }
                CoUninitialize();
            });
        }

        ~Stream() { worker = {}; }

        void Push(std::string samples)
        {
            std::lock_guard lock(mutex);
            if (queue.size() >= 30) queue.pop_front();
            queue.push_back(std::move(samples));
            ready.notify_one();
        }
    };

    static void Watch(std::stop_token stop)
    {
        Adb monitor;
        monitor.Start(stop);
        std::map<unsigned, Stream> streams;
        std::string buffer;
        unsigned pending = 0;
        while (!stop.stop_requested())
        {
            if (pending)
            {
                constexpr size_t frame = 1920;
                while (buffer.size() < frame) buffer += monitor.Read();
                auto& stream = streams.at(pending);
                if (stream.failed) throw std::runtime_error("WSA render unavailable");
                stream.Push(buffer.substr(0, frame));
                buffer.erase(0, frame);
                pending = 0;
                continue;
            }
            auto end = buffer.find('\n');
            if (end == std::string::npos)
            {
                if (buffer.size() > 65536) throw std::runtime_error("WSA response too large");
                buffer += monitor.Read();
                continue;
            }
            auto line = buffer.substr(0,end);
            buffer.erase(0,end+1);
            if (line == ".ready")
            {
                log::Logger::Instance().Write(log::Level::Info, L"wsa", L"Android route pool ready");
                continue;
            }
            if (line.size() < 2 || line.size() > 65536) throw std::runtime_error("Invalid WSA event");
            unsigned uid{};
            auto result = std::from_chars(line.data()+1, line.data()+line.size(), uid);
            if (result.ec != std::errc{} || uid < 10000 || uid >= 0x1000000) throw std::runtime_error("Invalid WSA uid");
            if (line.front() == '=') pending = uid;
            else if (line.front() == '-')
            {
                streams.erase(uid);
                log::Logger::Instance().WriteFormat(log::Level::Info, L"wsa",
                    L"Android stream closed uid={0}", { std::to_wstring(uid) });
            }
            else if (line.front() == '!')
                log::Logger::Instance().Write(log::Level::Warn, L"wsa", L"Android application mix unavailable");
            else if (line.front() == '+' && streams.size() < 10)
            {
                auto icon = size_t(result.ptr-line.data())+1;
                auto label = line.find(' ', icon);
                if (label == std::string::npos) throw std::runtime_error("Invalid WSA label");
                icons::CacheWsaIcon(Tag | uid, std::string_view(line).substr(icon, label-icon));
                streams.try_emplace(uid, uid, strings::ToWide(line.substr(label+1)));
                log::Logger::Instance().WriteFormat(log::Level::Info, L"wsa",
                    L"Android stream opened uid={0}", { std::to_wstring(uid) });
            }
            else throw std::runtime_error("Unexpected WSA event");
        }
    }

    static std::jthread StartAudio()
    {
        return std::jthread([](std::stop_token stop)
        {
            WSADATA data{};
            if (WSAStartup(MAKEWORD(2,2), &data)) return;
            const auto com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            auto watcher = audio::CreateAudioDeviceWatcher();
            if (SUCCEEDED(com))
                static_cast<void>(watcher->Start([](const audio::DeviceEvent& event)
                {
                    if (event.kind != audio::DeviceEventKind::PropertyChanged) ++routeRevision;
                }));
            while (!stop.stop_requested() && Installed())
            {
                try { Watch(stop); }
                catch (...)
                {
                    if (!stop.stop_requested())
                        log::Logger::Instance().Write(log::Level::Debug, L"wsa", L"WSA audio monitor unavailable");
                }
                for (int i = 0; i < 50 && !stop.stop_requested(); ++i) Sleep(100);
            }
            watcher->Stop();
            watcher.reset();
            if (SUCCEEDED(com)) CoUninitialize();
            WSACleanup();
        });
    }

    std::jthread Start()
    {
        if (!Installed()) return {};
        return std::jthread([](std::stop_token stop)
        {
            HKEY key{};
            if (RegCreateKeyExW(HKEY_CURRENT_USER, settings::kRootKey.data(), 0, nullptr, 0,
                KEY_NOTIFY, nullptr, &key, nullptr) != ERROR_SUCCESS) return;
            HANDLE changed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (changed)
            {
                std::stop_callback wake(stop, [changed] { SetEvent(changed); });
                std::jthread audio;
                while (!stop.stop_requested())
                {
                    if (RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET, changed, TRUE) != ERROR_SUCCESS) break;
                    const bool enabled = settings::ReadBool(settings::kWsaEnabled, true);
                    if (enabled != audio.joinable())
                    {
                        audio = enabled ? StartAudio() : std::jthread{};
                        log::Logger::Instance().Write(log::Level::Info, L"wsa",
                            enabled ? L"Android audio support enabled" : L"Android audio support disabled");
                    }
                    if (WaitForSingleObject(changed, INFINITE) != WAIT_OBJECT_0) break;
                }
            }
            RegCloseKey(key);
            if (changed) CloseHandle(changed);
        });
    }
}
