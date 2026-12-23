#include "UpdateNotifications.h"
#include "Platform.h"
#include "Strings.h"
#include "TextService.h"
#include "Version.h"
#include <windows.h>
#include <objbase.h>
#include <notificationactivationcallback.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <gdiplus.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.UI.Notifications.h>
#include <utility>

namespace vmex::update
{
    namespace
    {
        using namespace winrt::Windows::UI::Notifications;
        constexpr auto id = L"VolumeMixerExtender";
        constexpr auto identity = L"Software\\Classes\\AppUserModelId\\VolumeMixerExtender";
        constexpr auto clsid = L"{1874ABE8-2573-4B7E-8E25-5A17D3DC3184}";
        constexpr auto server = L"Software\\Classes\\CLSID\\{1874ABE8-2573-4B7E-8E25-5A17D3DC3184}";

        struct Activator : winrt::implements<Activator, IClassFactory, INotificationActivationCallback>
        {
            explicit Activator(std::shared_ptr<ActionQueue> queue) : actions(std::move(queue)) {}
            std::shared_ptr<ActionQueue> actions;
            HRESULT __stdcall CreateInstance(IUnknown* outer, REFIID iid, void** object) noexcept override
            {
                if (outer) return CLASS_E_NOAGGREGATION;
                return static_cast<INotificationActivationCallback*>(this)->QueryInterface(iid, object);
            }
            HRESULT __stdcall LockServer(BOOL) noexcept override { return S_OK; }
            HRESULT __stdcall Activate(LPCWSTR app, LPCWSTR args, const NOTIFICATION_USER_INPUT_DATA*, ULONG) noexcept override
            {
                try
                {
                    if (!app || std::wstring_view(app) != id || !args || wcslen(args) > 64) return E_INVALIDARG;
                    if (std::wstring_view(args) == L"dismiss") return S_OK;
                    std::lock_guard lock(actions->mutex);
                    actions->pending = args;
                    actions->wake.notify_one();
                    return S_OK;
                }
                catch (...) { return E_FAIL; }
            }
        };

        void Set(const std::wstring& key, LPCWSTR name, const std::wstring& value)
        {
            winrt::check_win32(RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, value.c_str(),
                static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t))));
        }

        std::wstring Icon()
        {
            const auto path = platform::GetCacheDirectory() / L"NotificationIcon.png";
            std::filesystem::create_directories(path.parent_path());
            HMODULE module{};
            winrt::check_bool(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&Icon), &module));
            auto resource = FindResourceW(module, MAKEINTRESOURCEW(199), RT_RCDATA);
            auto bytes = resource ? LockResource(LoadResource(module, resource)) : nullptr;
            if (!bytes) throw std::runtime_error("update-icon-missing");
            winrt::com_ptr<IStream> stream;
            stream.attach(SHCreateMemStream(static_cast<const BYTE*>(bytes), SizeofResource(module, resource)));
            if (!stream) throw std::bad_alloc();
            Gdiplus::GdiplusStartupInput input;
            ULONG_PTR token{};
            if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) throw std::runtime_error("update-icon-init");
            struct Cleanup { ULONG_PTR token; ~Cleanup() { Gdiplus::GdiplusShutdown(token); } } cleanup{ token };
            Gdiplus::Bitmap source(stream.get());
            Gdiplus::Bitmap icon(source.GetWidth(), source.GetHeight());
            {
                Gdiplus::Graphics graphics(&icon);
                graphics.Clear(Gdiplus::Color(2, 255, 255, 255));
                graphics.DrawImage(&source, 0, 0, static_cast<int>(source.GetWidth()), static_cast<int>(source.GetHeight()));
            }
            const CLSID png{ 0x557cf406, 0x1a04, 0x11d3, {0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e} };
            if (icon.Save(path.c_str(), &png) != Gdiplus::Ok) throw std::runtime_error("update-icon-save");
            return path.wstring();
        }

        std::wstring T(std::wstring key, std::wstring arg = {})
        {
            key = L"update.toast." + key;
            auto& source = text::Embedded();
            if (PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_CHINESE || !source.Contains(key)) key += L".en";
            return source.ResolveFormat(key, { arg });
        }

        void Show(const std::wstring& version, const std::wstring& headline, const std::wstring& detail, bool failed)
        {
            using namespace winrt::Windows::Data::Xml::Dom;
            XmlDocument xml;
            xml.LoadXml(L"<toast launch='dismiss'><visual><binding template='ToastGeneric'/></visual><actions/></toast>");
            auto binding = xml.SelectSingleNode(L"//binding");
            for (const auto& line : { headline, detail })
            {
                auto element = xml.CreateElement(L"text");
                element.InnerText(line);
                binding.AppendChild(element);
            }
            auto actions = xml.SelectSingleNode(L"//actions");
            for (const auto key : { failed ? L"retry" : L"install", L"later", L"ignore" })
            {
                auto button = xml.CreateElement(L"action");
                button.SetAttribute(L"content", T(key));
                button.SetAttribute(L"arguments", version + L":" + key);
                button.SetAttribute(L"activationType", L"foreground");
                actions.AppendChild(button);
            }
            ToastNotification toast(xml);
            toast.Tag(L"update");
            toast.Group(L"releases");
            toast.ExpirationTime(winrt::clock::now() + std::chrono::hours(24));
            ToastNotificationManager::CreateToastNotifier(id).Show(toast);
        }

        std::int64_t Ticks()
        {
            return winrt::clock::now().time_since_epoch().count() + 504911232000000000LL;
        }

        bool Suppressed(const std::wstring& version)
        {
            auto state = text::CreateFileTextSource(platform::GetCacheDirectory() / L"update-reminder.yaml");
            std::wstring saved, next;
            std::int64_t ticks{};
            return state && state->TryGet(L"version", saved) && version == saved &&
                state->TryGet(L"nextUtcTicks", next) && strings::TryParseInt(next, ticks) && ticks > Ticks();
        }
    }

    Notifications::Notifications()
    {
        CLSID key{};
        winrt::check_hresult(CLSIDFromString(clsid, &key));
        auto factory = winrt::make_self<Activator>(actions);
        const auto host = platform::GetApplicationDirectory() / L"vmex.exe";
        winrt::check_hresult(SetCurrentProcessExplicitAppUserModelID(id));
        const auto icon = Icon();
        Set(std::wstring(server) + L"\\LocalServer32", nullptr, L"\"" + host.wstring() + L"\"");
        Set(identity, L"DisplayName", id);
        Set(identity, L"IconUri", icon);
        Set(identity, L"CustomActivator", clsid);
        winrt::check_hresult(CoRegisterClassObject(key, static_cast<IClassFactory*>(factory.get()),
            CLSCTX_LOCAL_SERVER, REGCLS_MULTIPLEUSE, &m_cookie));
    }

    Notifications::~Notifications()
    {
        CoRevokeClassObject(m_cookie);
        try { ToastNotificationManager::History().Remove(L"update", L"releases", id); } catch (...) {}
        RegDeleteKeyW(HKEY_CURRENT_USER, (std::wstring(server) + L"\\LocalServer32").c_str());
        RegDeleteKeyW(HKEY_CURRENT_USER, server);
        RegDeleteKeyValueW(HKEY_CURRENT_USER, identity, L"CustomActivator");
        RegDeleteKeyValueW(HKEY_CURRENT_USER, identity, L"IconUri");
        RegDeleteKeyValueW(HKEY_CURRENT_USER, identity, L"DisplayName");
        RegDeleteKeyW(HKEY_CURRENT_USER, identity);
    }

    std::wstring ActionQueue::Wait(std::stop_token stop)
    {
        std::unique_lock lock(mutex);
        wake.wait_for(lock, stop, std::chrono::seconds(5), [&] { return !pending.empty(); });
        return std::exchange(pending, {});
    }

    void Notifications::Remind(const std::wstring& version, bool ignore)
    {
        const auto path = platform::GetCacheDirectory() / L"update-reminder.yaml";
        const auto temp = path.wstring() + L".tmp";
        auto data = "version: " + strings::ToNarrow(version) + "\nnextUtcTicks: " +
            std::to_string(ignore ? INT64_MAX : Ticks() + 864000000000LL) + "\n";
        if (!platform::WriteAllBytes(temp, std::as_bytes(std::span(data)))) throw std::runtime_error("update-cache-write");
        winrt::check_bool(MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING));
    }

    void Notifications::Offer(const Release& release)
    {
        if (Suppressed(release.version)) return;
        Show(release.version, T(L"title", release.version), release.title, false);
        Remind(release.version, false);
    }

    void Notifications::Failed(const std::wstring& version, bool recording, std::wstring code)
    {
        Show(version, T(L"failure"), recording ? T(L"recording") : code.empty() ? T(L"failed") : T(L"setup", code), true);
        if (!Suppressed(version)) Remind(version, false);
    }

    bool Notifications::ConsumeFailure()
    {
        const auto path = platform::GetCacheDirectory() / L"update-failure.yaml";
        if (!std::filesystem::exists(path)) return false;
        auto state = text::CreateFileTextSource(path);
        std::wstring version, code;
        if (state && state->TryGet(L"version", version) && ParseVersion(version) > ParseVersion(strings::ToWide(VMEX_VERSION_STRING)))
        {
            if (!state->TryGet(L"exitCode", code)) code.clear();
            Failed(version, false, code);
        }
        std::filesystem::remove(path);
        return true;
    }
}
