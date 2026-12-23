#include "InjectionMonitor.h"
#include "InjectionContract.h"
#include "Platform.h"

#include "Logger.h"

#include <windows.h>

#include <utility>

namespace vmex::inject
{
    namespace
    {
        constexpr std::wstring_view kChannel = L"monitor";
    }

    InjectionMonitor::InjectionMonitor(IInjectionService& service, Options options, unsigned long pollIntervalMs)
        : m_service(service)
        , m_options(std::move(options))
        , m_pollIntervalMs(pollIntervalMs == 0 ? 1000 : pollIntervalMs)
    {
    }

    InjectionMonitor::~InjectionMonitor()
    {
        Stop();

        if (m_stopEvent != nullptr)
        {
            ::CloseHandle(static_cast<HANDLE>(m_stopEvent));
            m_stopEvent = nullptr;
        }
    }

    void InjectionMonitor::Start()
    {
        if (m_running.exchange(true))
        {
            return;
        }

        m_stopRequested.store(false);
        if (!m_stopEvent)
            m_stopEvent = ::CreateEventW(nullptr, TRUE, FALSE, TapStopEventName(platform::GetCurrentSessionId()).c_str());
        if (m_stopEvent) ::ResetEvent(m_stopEvent);
        m_thread = std::thread([this]() { Loop(); });

        log::Logger::Instance().WriteFormat(
            log::Level::Info, kChannel, L"Injection monitor started interval={0}ms", { std::to_wstring(m_pollIntervalMs) });
    }

    void InjectionMonitor::Stop()
    {
        m_stopRequested.store(true);
        if (m_stopEvent != nullptr)
        {
            ::SetEvent(static_cast<HANDLE>(m_stopEvent));
        }

        if (m_thread.joinable())
        {
            m_thread.join();
        }

        if (m_running.exchange(false))
        {
            log::Logger::Instance().Write(log::Level::Info, kChannel, L"Injection monitor stopped");
        }
    }

    bool InjectionMonitor::IsRunning() const noexcept
    {
        return m_running.load();
    }

    State InjectionMonitor::Snapshot() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_state;
    }

    Status InjectionMonitor::Snapshot(std::wstring& detail) const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        detail = m_last.detail;
        return m_last;
    }

    void InjectionMonitor::Record(const State& state, const Status& status)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_state = state;
        m_last = status;
    }

    void InjectionMonitor::Loop()
    {
        while (!m_stopRequested.load())
        {
            State current;
            const auto query = m_service.QueryState(current);

            if (query.IsOk() && (current.launcherLoaded || current.tapLoaded))
            {
                Record(current, current.tapReady ? Status::Ok() : Status::Failed(L"tap-not-ready"));
            }
            else
            {
                State injected;
                const auto status = m_service.Inject(m_options, injected);
                Record(injected, status.IsOk() && !injected.tapReady ? Status::Failed(L"tap-not-ready") : status);
            }

            const auto state = Snapshot();
            if (m_stopEvent && state.tapReady)
            {
                const auto process = ::OpenProcess(SYNCHRONIZE, FALSE, state.target.processId);
                if (process)
                {
                    HANDLE events[]{m_stopEvent, process};
                    const auto result = ::WaitForMultipleObjects(2, events, FALSE, INFINITE);
                    ::CloseHandle(process);
                    if (result != WAIT_FAILED) continue;
                }
            }
            if (m_stopEvent != nullptr)
            {
                ::WaitForSingleObject(static_cast<HANDLE>(m_stopEvent), m_pollIntervalMs);
            }
            else
            {
                ::Sleep(m_pollIntervalMs);
            }
        }
    }
}
