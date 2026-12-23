#pragma once
#include <windows.h>
#include <thread>
#include <string>

namespace vmex::wsa
{
    inline constexpr wchar_t PackageFamily[] = L"MicrosoftCorporationII.WindowsSubsystemForAndroid_8wekyb3d8bbwe";
    constexpr DWORD Tag = 0xfa000000;
    constexpr GUID Group{0, 0xb37e, 0x4d15, {0xb1,0x3f,0x91,0x7d,0x11,0xea,0x45,0x24}};
    inline bool IsApp(DWORD id) { return (id & 0xff000000) == Tag; }
    inline bool IsGroup(GUID value)
    {
        if (!IsApp(value.Data1)) return false;
        value.Data1 = 0;
        return value == Group;
    }
    std::jthread Start();
    std::wstring Route(DWORD id);
    bool SetRoute(DWORD id, std::wstring_view device);
}
