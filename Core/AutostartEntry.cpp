#include "AutostartEntry.h"

#include "Logger.h"
#include "Platform.h"
#include "TextService.h"

#include <windows.h>
#include <shellapi.h>

#include <array>

namespace vmex::autostart
{
    namespace
    {
        constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
        constexpr wchar_t kApprovalKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
        constexpr wchar_t kHostExecutable[] = L"vmex.exe";
        constexpr wchar_t kHostArgument[] = L"-autorun";

        struct Key final
        {
            HKEY handle = nullptr;
            ~Key() { if (handle) ::RegCloseKey(handle); }
        };

        std::filesystem::path HostPath()
        {
            const auto directory = platform::GetApplicationDirectory();
            return directory.empty() ? std::filesystem::path{} : directory / kHostExecutable;
        }

        bool OwnsCommand(const wchar_t* command, const std::filesystem::path& host)
        {
            if (host.empty() || !command[0]) return false;
            int count = 0;
            auto arguments = ::CommandLineToArgvW(command, &count);
            if (!arguments) return false;
            const bool matches = count >= 1 && _wcsicmp(arguments[0], host.c_str()) == 0;
            ::LocalFree(arguments);
            return matches;
        }

        LSTATUS ReadCommand(std::array<wchar_t, 261>& command)
        {
            DWORD size = static_cast<DWORD>(sizeof(command));
            return ::RegGetValueW(HKEY_CURRENT_USER, kRunKey, AutostartEntry::kValueName, RRF_RT_REG_SZ,
                nullptr, command.data(), &size);
        }

        bool IsSuppressedBySystem()
        {
            std::array<BYTE, 16> approval{};
            DWORD size = static_cast<DWORD>(approval.size());
            return ::RegGetValueW(HKEY_CURRENT_USER, kApprovalKey, AutostartEntry::kValueName, RRF_RT_REG_BINARY,
                nullptr, approval.data(), &size) == ERROR_SUCCESS && size >= 2 && (approval.front() & 1) != 0;
        }

        void ClearSuppression()
        {
            ::RegDeleteKeyValueW(HKEY_CURRENT_USER, kApprovalKey, AutostartEntry::kValueName);
        }

        bool ReportError(std::wstring& error, std::wstring_view key, LSTATUS status)
        {
            const auto detail = std::to_wstring(status);
            error = text::Embedded().ResolveFormat(key, { detail });
            log::Logger::Instance().WriteFormat(log::Level::Warn, L"autostart",
                L"Autostart registry operation failed code={0}", { detail });
            return false;
        }
    }

    bool AutostartEntry::IsEnabled()
    {
        std::array<wchar_t, 261> command{};
        return ReadCommand(command) == ERROR_SUCCESS && OwnsCommand(command.data(), HostPath()) &&
            !IsSuppressedBySystem();
    }

    bool AutostartEntry::Enable(std::wstring& error)
    {
        error.clear();
        const auto host = HostPath();
        if (!platform::FileExists(host))
        {
            error = text::Embedded().ResolveFormat(L"autostart.error.exe_missing", { host.wstring() });
            return false;
        }

        const auto command = L"\"" + host.wstring() + L"\" \"" + kHostArgument + L"\"";
        if (command.size() > 260)
            return ReportError(error, L"autostart.error.write_failed", ERROR_FILENAME_EXCED_RANGE);

        std::array<wchar_t, 261> current{};
        LSTATUS status = ReadCommand(current);
        if (status == ERROR_SUCCESS && !OwnsCommand(current.data(), host))
            return ReportError(error, L"autostart.error.write_failed", ERROR_ALREADY_EXISTS);
        if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND && status != ERROR_PATH_NOT_FOUND)
            return ReportError(error, L"autostart.error.write_failed", status);

        Key run;
        status = ::RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &run.handle, nullptr);
        if (status == ERROR_SUCCESS)
            status = ::RegSetValueExW(run.handle, kValueName, 0, REG_SZ,
                reinterpret_cast<const BYTE*>(command.c_str()), static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
        if (status != ERROR_SUCCESS) return ReportError(error, L"autostart.error.write_failed", status);

        ClearSuppression();
        log::Logger::Instance().Write(log::Level::Info, L"autostart", L"Autostart registered");
        return true;
    }

    bool AutostartEntry::Disable(std::wstring& error)
    {
        error.clear();
        std::array<wchar_t, 261> command{};
        const auto status = ReadCommand(command);
        if (status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND) return true;
        if (status != ERROR_SUCCESS) return ReportError(error, L"autostart.error.delete_failed", status);
        if (!OwnsCommand(command.data(), HostPath())) return true;

        const auto deleted = ::RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kValueName);
        if (deleted != ERROR_SUCCESS && deleted != ERROR_FILE_NOT_FOUND)
            return ReportError(error, L"autostart.error.delete_failed", deleted);
        ClearSuppression();
        log::Logger::Instance().Write(log::Level::Info, L"autostart", L"Autostart removed");
        return true;
    }
}
