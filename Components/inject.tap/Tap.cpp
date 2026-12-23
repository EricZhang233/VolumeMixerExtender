#include "Tap.h"

#include "InjectionContract.h"
#include "Logger.h"
#include "Page.h"
#include "Platform.h"

#include "inspectable.h"
#include "ocidl.h"
#include "xamlOM.h"

#include <windows.h>

#include <array>
#include <mutex>
#include <string>

namespace vmex::tap
{
    namespace
    {
        constexpr std::wstring_view kChannel = L"tap";

        std::once_flag g_logging;
    }

    void AttachLoggingOnce()
    {
        std::call_once(g_logging, []()
        {
            log::Logger::Instance().AddSink(log::CreateFileSink(log::SessionLogFile(L"tap")));
            log::Logger::Instance().SetMinimumLevel(log::Level::Trace);
        });
    }

    void LogClassRequest(const CLSID& clsid, const IID& iid)
    {
        std::array<wchar_t, 48> clsidText{};
        std::array<wchar_t, 48> iidText{};
        ::StringFromGUID2(clsid, clsidText.data(), static_cast<int>(clsidText.size()));
        ::StringFromGUID2(iid, iidText.data(), static_cast<int>(iidText.size()));

        log::Logger::Instance().WriteFormat(
            log::Level::Info, kChannel, L"DllGetClassObject request {0} {1}",
            { L"clsid=" + std::wstring(clsidText.data()), L"iid=" + std::wstring(iidText.data()) });
    }

    std::wstring Hex(std::uint32_t value)
    {
        wchar_t buffer[16] = {};
        swprintf_s(buffer, L"0x%08X", value);
        return buffer;
    }

    void Log(std::wstring_view message, std::vector<std::wstring> arguments = {}, std::source_location location = std::source_location::current())
    {
        log::Logger::Instance().WriteFormat(log::Level::Info, kChannel, message, arguments, location);
    }

    void LogGuid(std::wstring_view message, const GUID& guid, std::source_location location = std::source_location::current())
    {
        std::array<wchar_t, 48> text{};
        ::StringFromGUID2(guid, text.data(), static_cast<int>(text.size()));
        Log(message, { std::wstring(text.data()) }, location);
    }

    class Tap final : public IVisualTreeServiceCallback, public IObjectWithSite
    {
    public:
        ~Tap()
        {
            if (m_readyEvent) ::CloseHandle(m_readyEvent);
        }

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
        {
            if (ppv == nullptr) return E_POINTER;
            *ppv = nullptr;

            if (riid == __uuidof(IUnknown) || riid == __uuidof(IVisualTreeServiceCallback))
            {
                *ppv = static_cast<IVisualTreeServiceCallback*>(this);
                AddRef();
                LogGuid(L"Tap::QueryInterface accepted iid={0}", riid);
                return S_OK;
            }

            if (riid == __uuidof(IObjectWithSite))
            {
                *ppv = static_cast<IObjectWithSite*>(this);
                AddRef();
                LogGuid(L"Tap::QueryInterface accepted iid={0}", riid);
                return S_OK;
            }

            LogGuid(L"Tap::QueryInterface unsupported iid={0}", riid);
            return E_NOINTERFACE;
        }

        ULONG STDMETHODCALLTYPE AddRef() override
        {
            return static_cast<ULONG>(::InterlockedIncrement(&m_ref));
        }

        ULONG STDMETHODCALLTYPE Release() override
        {
            const long remaining = ::InterlockedDecrement(&m_ref);
            if (remaining == 0) delete this;
            return static_cast<ULONG>(remaining);
        }

        HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site) override
        {
            if (m_vts) m_vts->UnadviseVisualTreeChange(this);
            if (m_readyEvent)
            {
                ::CloseHandle(m_readyEvent);
                m_readyEvent = nullptr;
            }
            m_vts = nullptr;
            m_diag = nullptr;

            log::Logger::Instance().Write(log::Level::Info, kChannel,
                site == nullptr ? L"SetSite detached" : L"SetSite attached");

            if (site == nullptr)
            {
                return S_OK;
            }

            site->QueryInterface(__uuidof(IXamlDiagnostics), m_diag.put_void());
            if (!m_diag)
            {
                log::Logger::Instance().Write(log::Level::Warn, kChannel, L"SetSite: IXamlDiagnostics unavailable");
                return E_NOINTERFACE;
            }

            m_vts = m_diag.try_as<IVisualTreeService>();
            if (!m_vts)
            {
                log::Logger::Instance().Write(log::Level::Warn, kChannel, L"SetSite: IVisualTreeService unavailable");
                return E_NOINTERFACE;
            }

            const HRESULT hr = m_vts->AdviseVisualTreeChange(this);
            log::Logger::Instance().WriteFormat(SUCCEEDED(hr) ? log::Level::Info : log::Level::Warn, kChannel,
                L"Visual tree subscription completed {0}", { L"hr=" + std::to_wstring(static_cast<long>(hr)) });
            if (FAILED(hr))
            {
                m_vts = nullptr;
                return hr;
            }

            m_readyEvent = ::CreateEventW(nullptr, TRUE, TRUE,
                inject::TapReadyEventName(::GetCurrentProcessId()).c_str());
            if (!m_readyEvent)
            {
                const auto error = ::GetLastError();
                log::Logger::Instance().WriteFormat(log::Level::Warn, kChannel,
                    L"TAP readiness event creation failed error={0}", { std::to_wstring(error) });
            }
            return hr;
        }

        HRESULT STDMETHODCALLTYPE GetSite(REFIID riid, void** ppvSite) override
        {
            if (ppvSite == nullptr) return E_POINTER;
            *ppvSite = nullptr;
            if (!m_diag) return E_FAIL;
            return m_diag->QueryInterface(riid, ppvSite);
        }

        HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation relation,
                                                     VisualElement element,
                                                     VisualMutationType mutationType) override
        {
            (void)relation;

            const wchar_t* name = element.Name ? element.Name : L"";

            if (mutationType != Add || name[0] == L'\0')
            {
                return S_OK;
            }

            const std::wstring_view elementName(name);
            const bool bridge = elementName == L"MediaTransportControlsRoot";
            if (!bridge && elementName != L"Footer") return S_OK;

            winrt::com_ptr<::IInspectable> object;
            if (FAILED(m_diag->GetIInspectableFromHandle(element.Handle, object.put())) || !object) return S_OK;

            if (bridge)
            {
                if (auto module = GetModuleHandleW(L"WsaSmtcQuickSettings.Shared.dll"))
                {
                    using ObserveBridge = void (WINAPI*)(::IInspectable*);
                    auto observe = reinterpret_cast<ObserveBridge>(GetProcAddress(module, "WsaSmtcBridgeObserveQuickSettingsElement"));
                    if (observe) observe(object.get());
                }
            }
            else ObserveElement(object.get());
            return S_OK;
        }

        static void ObserveElement(::IInspectable* object) noexcept
        {
            try
            {
                if (!object || !page::Monitoring()) return;
                winrt::Windows::Foundation::IInspectable inspectable{nullptr};
                winrt::copy_from_abi(inspectable, object);
                auto element = inspectable.try_as<winrt::Windows::UI::Xaml::FrameworkElement>();
                if (!element) return;
                page::Observe(element);
            }
            catch (...)
            {
                log::Logger::Instance().WriteException(kChannel, L"Sound page observation failed");
            }
        }

    private:
        long m_ref = 1;
        HANDLE m_readyEvent = nullptr;
        winrt::com_ptr<IXamlDiagnostics> m_diag;
        winrt::com_ptr<IVisualTreeService> m_vts;
    };

    class TapFactory final : public IClassFactory
    {
    public:
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
        {
            if (ppv == nullptr) return E_POINTER;
            *ppv = nullptr;

            if (riid == __uuidof(IUnknown) || riid == __uuidof(IClassFactory))
            {
                *ppv = static_cast<IClassFactory*>(this);
                AddRef();
                LogGuid(L"TapFactory::QueryInterface accepted iid={0}", riid);
                return S_OK;
            }
            LogGuid(L"TapFactory::QueryInterface unsupported iid={0}", riid);
            return E_NOINTERFACE;
        }

        ULONG STDMETHODCALLTYPE AddRef() override
        {
            return static_cast<ULONG>(::InterlockedIncrement(&m_ref));
        }

        ULONG STDMETHODCALLTYPE Release() override
        {
            const long remaining = ::InterlockedDecrement(&m_ref);
            if (remaining == 0) delete this;
            return static_cast<ULONG>(remaining);
        }

        HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override
        {
            LogGuid(L"TapFactory::CreateInstance requested iid={0}", riid);

            if (ppv == nullptr) return E_POINTER;
            *ppv = nullptr;
            if (outer != nullptr) return CLASS_E_NOAGGREGATION;

            auto* tap = new (std::nothrow) Tap();
            if (tap == nullptr) return E_OUTOFMEMORY;

            const HRESULT hr = tap->QueryInterface(riid, ppv);
            tap->Release();
            Log(L"TapFactory::CreateInstance completed {0}", { L"hr=" + Hex(static_cast<std::uint32_t>(hr)) });
            return hr;
        }

        HRESULT STDMETHODCALLTYPE LockServer(BOOL) override { return S_OK; }

    private:
        long m_ref = 1;
    };

    IClassFactory* CreateFactory()
    {
        return new (std::nothrow) TapFactory();
    }
}

int TapPageSendPipe(const char* line)
{
    if (line == nullptr) return 0;

    const std::wstring pipe = vmex::inject::TapPipeName(vmex::platform::GetCurrentSessionId());
    HANDLE handle = ::CreateFileW(pipe.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
    {
        vmex::log::Logger::Instance().Write(vmex::log::Level::Warn, L"tap", L"Host pipe unavailable");
        return 0;
    }

    const DWORD length = static_cast<DWORD>(::strlen(line));
    DWORD written = 0;
    const BOOL ok = ::WriteFile(handle, line, length, &written, nullptr);
    ::CloseHandle(handle);
    return (ok != FALSE && written == length) ? 1 : 0;
}

extern "C" __declspec(dllexport) void __stdcall VmExtTapProvideInitData(const wchar_t*)
{
    vmex::tap::AttachLoggingOnce();
}

extern "C" __declspec(dllexport) void WINAPI VmExtTapObserveQuickSettingsElement(::IInspectable* element) noexcept
{
    vmex::tap::Tap::ObserveElement(element);
}

extern "C" HRESULT __stdcall DllGetClassObject(const CLSID& clsid, const IID& iid, void** ppv)
{
    if (ppv == nullptr) return E_POINTER;
    *ppv = nullptr;

    vmex::tap::AttachLoggingOnce();
    vmex::tap::LogClassRequest(clsid, iid);

    CLSID expected{};
    const std::wstring id(vmex::inject::kTapClassId);
    if (FAILED(::CLSIDFromString(id.c_str(), &expected)) || clsid != expected)
    {
        vmex::log::Logger::Instance().WriteFormat(vmex::log::Level::Warn, vmex::tap::kChannel,
            L"DllGetClassObject class mismatch clsid={0}", { id });
        return CLASS_E_CLASSNOTAVAILABLE;
    }

    auto* factory = vmex::tap::CreateFactory();
    if (factory == nullptr) return E_OUTOFMEMORY;

    const HRESULT hr = factory->QueryInterface(iid, ppv);
    factory->Release();
    return hr;
}

extern "C" HRESULT __stdcall DllCanUnloadNow()
{
    return S_FALSE;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        ::DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
