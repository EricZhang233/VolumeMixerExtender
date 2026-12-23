<!--
 readme编写规范：
  1. 所有readme都需要保留本说明且不可做任何翻译修改。主readme(中文版)是本说明的唯一源头(Source of Truth)，禁止将非中文版本中被修改的说明同步回主readme。非中文版的此说明需始终保持与主readme单向同步更新。
  2. 非中文版本的readme必须保留主readme(中文版)的所有视觉元素、HTML 标签、图标路径和排版格式，非中文版本的readme是中文版的完整对应精准同步翻译版，翻译不可笼统，不可修改原意，不可增减内容。
  3. 针对目标语言环境进行功能描述的本土化。
  4. 非中文版本的readme需要合理修改指向资源的路径，确保资源能够正确显示。
  5. 非中文版本的readme都需要保留并置顶本说明
  6. 非中文版本的readme都需要置顶以下元素，可以替换为相应的翻译版本但必须保留原意：
	    <div align="right">
	    <a href="../readme.md">For the latest updates, please refer to the Chinese README.</a>
	    </div>
  7. 任何关于项目内容的更新，必须首先在主readme(中文版)中完成。在主版确认无误后，再根据本规范同步至其他语言版本。
  8. 非中文版本的readme顶部的语言切换器仅保留指向主readme(中文版)的链接，不互相跳转。非中文版本的入口仅在主readme中统一显示。
-->
<div align="right">
  <a href="../../README.md">For the latest updates, please refer to the Chinese README.</a>
</div>
<div align="center">

# VolumeMixerExtender

**Turning the volume panel in Quick Settings into a complete mixer**

  <a href="https://github.com/EricZhang233/VolumeMixerExtender/releases/latest"><img alt="version" src="https://img.shields.io/github/v/release/EricZhang233/VolumeMixerExtender?label=version&color=512BD4" /></a>
  <a href="https://github.com/EricZhang233/VolumeMixerExtender/releases/latest"><img alt="downloads" src="https://img.shields.io/github/downloads/EricZhang233/VolumeMixerExtender/total?label=downloads&color=0078D4" /></a>
  <a href="https://github.com/EricZhang233/VolumeMixerExtender/stargazers"><img alt="stars" src="https://img.shields.io/github/stars/EricZhang233/VolumeMixerExtender?label=stars&color=E3B341" /></a>

  [![C++ 20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus)](https://isocpp.org/)
  [![CMake](https://img.shields.io/badge/Build-CMake-064F8C?logo=cmake)](https://cmake.org/)
  [![Windows 11](https://img.shields.io/badge/Windows-11%2026H2%2B-0078D4?logo=microsoft)](https://www.microsoft.com/windows)
  [![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg?logo=gnu)](https://www.gnu.org/licenses/gpl-3.0.html)

<a href="#highlights">Highlights</a> • <a href="#quickstart">Quick Start</a> • <a href="#features">Features</a> • <a href="#architecture">Architecture</a> • <a href="#faq">FAQ</a>

</div>

---

<a name="highlights"></a>

## Highlights

*   🎛️ **The entry is the page**: picking the audio output entry in Quick Settings no longer lands on the system's native sound page, but goes straight to the custom page; opening the sound page with `Win+Ctrl+V` behaves the same way.
*   🔊 **Default devices in one click**: output and input devices each get their own list — click a device row to make it the system default, with the current default highlighted in the accent colour.
*   🎚️ **Endpoint and per-app volume**: device master volume, per-app volume and mute, and live level meters all live on one page, so there is no more digging through system settings.
*   🔀 **Per-app output redirection**: send a single app to a specific output device — "game to the headset, player to the speakers"; a redirected app always shows where its audio goes.
*   🧹 **One-click clear**: the left footer slot returns all apps to the default device and clears saved application volume preferences, restoring them to 100%; endpoint volume stays unchanged.
*   🪟 **Independent manager**: the footer gear opens a WPF manager; custom and system pages remain switchable, and the manager exits when closed.
*   🚀 **Background host**. `vmex.exe` runs as a single instance and integrates with the shell.
*   🔄 **Update notifications**. The installed host checks GitHub for stable releases at startup and every 6 hours. Windows notifications show the version and release title. Update now, postpone for 24 hours, or skip this version. After confirmation, the updater downloads and verifies Setup for an in-place ESI upgrade. If the upgrade fails, the host offers a retry notification. Manual checks remain available in the manager.

---

<a name="quickstart"></a>

## Quick Start

### Requirements

| Item | Requirement |
| :--- | :--- |
| Operating system | Windows 11 26H2 (Build 26300) or later, x64 |
| Runtime dependencies | No extra runtime for the host; the WPF manager uses Windows 11’s built-in .NET Framework 4.8 without bundling a runtime |
| Administrator rights | Not needed for normal operation; recording-driver installation and removal elevate separately |
| Installation | Run Setup for the current Windows user |

### Three steps

1. Download and run `VolumeMixerExtender_Setup_<version>.exe`. Setup selects **Start with Windows** by default. [Releases](https://github.com/EricZhang233/VolumeMixerExtender/releases)
2. Open the VolumeMixerExtender manager and start the background host. You can change **Start with Windows** in the manager at any time.
3. **Use it**: press `Win+A` to open Quick Settings and pick the audio output entry — what you see is the custom page.

> 💡 The manager provides running status, preferences, driver management and software updates in one place.

If you are switching from the old archive, turn off startup and stop the background host in the old manager first. Stop the host before a manual upgrade or uninstall from Windows Installed apps.

---

<a name="features"></a>

## Features

### Taking over the audio output entry

*   **Content swapped, navigation untouched**: once the sound page appears its content area is replaced, the original content is kept intact and handed back as-is when you switch to the system page.
*   **All four paths are covered**: the entry button and `Win+Ctrl+V` both land on the custom page; Accessibility, Cast and other pages stay untouched, so nothing is taken over by mistake.
*   **Re-evaluated on every open**: the panel is rebuilt each time it opens and the page is applied again — no restart needed and no "works only once" behaviour.

### Default devices and endpoint volume

*   **The "Volume" layer is the default-device switch**: every output device is listed; select a device row to make it the system default, with the current default highlighted in the accent colour.
*   **One row per device**: name, mute button, volume slider and live level meter sit side by side, and dragging takes effect immediately.
*   **Capture devices are collapsed**: capture devices fold into a single "Input devices (N)" row that expands on click, so they never crowd out the output list.
*   **The "Show driver name" switch**: device rows, the redirect drop-down and the "→ endpoint" line all decide together whether names carry the driver suffix. On by default, remembered as soon as you change it.

### Volume mixer

*   **Per-app control**: app icon, name, volume slider and mute button share one row, so adjusting a single app no longer means digging through system settings.
*   **Icons come from the program itself**: when no icon can be extracted the row falls back to an initial-letter tile instead of a blank.
*   **Sessions heal themselves**: sessions are re-enumerated every time the panel opens, so after an audio-service restart or a user switch the list is rebuilt automatically instead of staying blank forever.
*   **Empty lists say so**: when nothing is playing you see "(No apps are currently playing sound)".

### Per-app output redirection

*   **Click the redirection bottom to expand**: choose a target output device from the drop-down; the first entry, "Default device", clears the redirect and follows the system default again.
*   **The destination is always visible**: a redirected app shows a "→ endpoint" line under its name, so you can see at a glance which device it is currently using.
*   **System sounds stay out**: the `System sounds` row offers no redirection.
*   **One-click clear**: the left footer slot, "Clear redirection", returns all apps to the default device, clears the current user's saved application volume preferences and restores current application sessions to 100%. System master and endpoint volumes stay unchanged. Preferences set with other tools are also cleared.
*   **Stereo levels**: two peak bars sit above and below the slider track, using a lighter system accent colour while the volume track uses a darker shade of the same colour.

### Independent manager

Recording mode provides a clean audio stream before the physical output device's APO post-processing. This avoids recording device effects and applying them again during playback. Recording software captures VB-CABLE, while the physical device handles monitoring and applies its effects to the monitoring path.

Recording mode appears as the last row in the output-device list, with a native toggle. It switches the default output to VB-CABLE's CABLE Input (V), using the previous default device as monitor R. The application mixer controls V directly, so application volume and mute affect both recording and monitoring; R's master volume only affects monitoring. V is always hidden from the main device list and is available in application routing menus only while recording is enabled. Disabling recording restores the remembered default devices and returns all applications explicitly routed to V to the default, preserving routes to other devices and application volumes. Recording state is not persisted. A separate guard process attempts to restore defaults and clear V routes if the host crashes or is terminated.

Recording mode uses VB-Audio's standard VB-CABLE driver. The manager installs and removes it through Windows. Both operations require administrator privileges. Restart Windows after removal. While a restart is pending, the manager shows a persistent notice and blocks driver installation and removal. During installation, VMEX extracts the original driver files from `vmex_core.dll` into a Windows system temporary directory, verifies the Microsoft signature, binds the driver to the virtual device, and cleans up the extracted files. Host startup and completed installation disable all three virtual endpoints for standby when a restart is no longer pending. Recording temporarily enables `CABLE Input` while keeping `CABLE In 16 Ch` and `CABLE Output` disabled. Turning recording off restores default devices and application routes, stops monitoring, then disables `CABLE Input`. Failed cleanup remains pending for retry. The guard process also attempts recovery after a host crash. Record system audio through the default output's desktop audio or loopback and use physical microphones. VB-CABLE is shared, so these state changes also affect other applications using it. Physical-machine audio validation on Windows 11 26H2 remains pending.

The recording-mode button depends on configuration: the driver must be installed and running, CABLE Input must exist with verified hardware identity, and a physical monitor output must be available. Enumeration includes disabled endpoints, so disabling CABLE Input for standby does not hide the button. Virtual audio streams are created after enabling the endpoint; startup failure rolls back. Core prepares recording state before injection, the panel reads it on first display, and the host continues checking. Availability changes update only the footer, without rebuilding device and application lists. Installation, repair and status queries are available through the manager.

Endpoint operations apply to standard VB-CABLE endpoints with verified hardware identity. VMEX skips unverified endpoints and logs the reason. Restoration reverses only this program's recorded hiding operations, preserving endpoints previously disabled by the user. Records are stored under `HiddenCableEndpoints` in the user configuration and survive program restarts. VMEX attempts to restore endpoint state if elevation is cancelled or the driver operation fails. Program cleanup also restores its hidden endpoints before deleting configuration, retaining recovery records if restoration fails. Hidden states from older versions without ownership records must be restored manually in Windows sound settings.

The manager and recording requests connect only to a host in the current session running from the same program directory. After moving or copying the program, exit the host from the old directory before starting the new copy.

The About icon to the left of the manager's title-bar close button shows the current version, developer, project homepage and third-party references, with links to VB-CABLE's source website, licensing and donation/purchase page. VB-CABLE is donationware; supporting its authors is welcome. Professional use and distribution to businesses or organizations must follow [VB-Audio's official licensing terms](https://vb-audio.com/Services/licensing.htm), independently of this project's GPL license.

Click the footer gear or run `vmex_manager.exe` to open the WPF manager. The settings page has been removed from the audio panel. Opening the manager automatically starts the host and provides an Open audio panel button; closing it leaves no manager process or tray icon. The host and sign-in auto-start retain their original entry point and use Core directly. Opening it again activates the existing window.

| Item | Description |
| :--- | :--- |
| **Start with Windows** | Registers or removes the sign-in auto-start. The switch reads the auto-start entry itself, so it also honestly shows "off" when Windows has disabled it under Task Manager → Startup |
| **Show driver name** | Whether device names carry the driver suffix; on by default, applied the next time the panel opens |
| **Status and start** | Shows the background host and panel integration status; starts the host when stopped |
| **Exit** | Ends panel integration and the background host, then closes the manager on success; keeps auto-start and user data |
| **Register to Start menu** | Creates a manager shortcut in the system Start menu, overwriting an existing one |
| **Recording-mode driver** | Shows VB-CABLE status and lets you install or remove the driver. Recording mode exits before either operation |
| **About** | Title-bar icon opens version, developer and third-party source, licensing and support information |
| **Open log folder** | Opens this program's log folder for troubleshooting |
| **Software update** | Checks stable releases. Download update verifies Setup, closes the manager and stops the host before ESI upgrades the installed copy. The host and manager reopen if they were running before the update |
| **Uninstall and clean up** | After a standard confirmation dialog, stops integration and clears auto-start, configuration, logs, cache, all application redirections and volume preferences; keeps program files and leaves the window open with details if a step fails |

Logs are stored in `%TEMP%\EricSoft\VolumeMixerExtender\log` and use fixed English diagnostic text independently of UI translations. Entries include UTC time, level, module, process and thread, caller file and line, with correlation IDs for timed operations. A bounded asynchronous queue holds 4096 entries and writes batches of up to 256; overflow counts discarded low-priority entries while synchronously preserving warnings and errors in a separate critical log. Primary files roll at 5 MB, and startup removes logs older than 30 days or beyond a total of 100 MB. Output is UTF-8 without a BOM and redacts GitHub tokens. The host, injected modules, manager and standalone updater follow the same rules, draining queued entries during normal shutdown.

### Background host

*   Double-clicking `vmex.exe` is all it takes: no console window, no tray icon, no main window.
*   Single instance: when it is already running, a second launch is refused instead of starting another copy.

---

<a name="architecture"></a>

## Architecture

Every line of business logic in **VolumeMixerExtender** exists exactly once: the host and WPF manager share a single Core. The manager renders the interface and does not run a resident service.

```mermaid
flowchart TB
    subgraph Shell["Shells · no business logic"]
        HOST["vmex.exe<br/>console-less background host"]
        GUI["vmex_manager.exe<br/>WPF manager"]
    end
    subgraph Core["Core · the only business layer"]
        SVC["Injection and monitoring · audio devices and sessions<br/>endpoint policy · payload deployment<br/>auto-start · user settings · logging"]
    end
    subgraph Payload["Injected payload · rendering only"]
        TAP["vmex_tap.dll<br/>the custom page"]
    end
    HOST --> SVC
    GUI --> SVC
    SVC -->|deploy and hook| TAP
    TAP -->|page actions · named pipe| SVC
    SVC --> OS["Windows audio APIs · registry"]
```

*   **Implementation**. CMake builds the C++20 Core and C# WPF manager. Setup installs `vmex.exe`, `vmex_manager.exe`, `vmex_core.dll`, `vmex_tap.dll`, `vmex_launcher.dll` and `xamldiagnostics.dll` in one directory. The host can run on its own.
*   **One Core**: the background host and manager share the business layer and unified logging.
*   **The page is the payload**: the interface is rendered by a module injected into the system shell, following the system light/dark theme and accent colour — no extra window and no tray presence.
*   **Actions go through a local pipe**: write operations from the page are handed to the host over a named pipe, so the page itself never holds system handles for long.
*   **Facts, not mirrors**: default devices and redirections are read straight from the current system state, with no local copy that could drift out of sync.
*   **Security boundary**: normal operation uses the system shell's integrity level and does not patch system components. Driver installation and removal request administrator privileges separately.

---

<a name="faq"></a>

## FAQ

<details>
<summary><b>Why is there a vmex.exe in Task Manager?</b></summary>

It is the background host: it hooks into the system shell and makes the actions you take on the page actually happen. It has no window and no tray icon, and it uploads nothing. When you no longer need it, click the footer gear and select **Manager → Exit**.
</details>

<details>
<summary><b>How do I exit completely instead of staying in the background?</b></summary>

Click the footer gear to open the manager, then select "Exit": panel integration ends, the host exits and the manager closes. If a payload is loaded, the system sound panel briefly restarts and returns to its native behaviour. Auto-start is preserved. Closing only the manager does not stop the host.
</details>

<details>
<summary><b>Does it need installing, and does it write to the registry?</b></summary>

Setup and Core use the same `VolumeMixerExtender` entry under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`. User settings are stored under `HKCU\Software\EricSoft\VolumeMixerExtender`. Logs and cached icons are stored under `%TEMP%\EricSoft\VolumeMixerExtender`. The program loads its components from the installation directory. Installing or removing the recording driver requires administrator privileges.
</details>

<details>
<summary><b>Where is my data stored?</b></summary>

| Content | Location |
| :--- | :--- |
| User settings | `HKCU\Software\EricSoft\VolumeMixerExtender` |
| Cache and logs | `%TEMP%\EricSoft\VolumeMixerExtender`: logs in `log\` (one file per process session) and app icon cache in `icons\`, both safe to delete at any time |

Per-app redirections and the system default devices are stored by Windows itself (the persisted default endpoint table); the program keeps no second copy.
</details>

<details>
<summary><b>How do I upgrade?</b></summary>

Use **Software update** in the manager to upgrade in place. For a manual upgrade, select **Exit** in the manager, then run the new Setup.
</details>

<details>
<summary><b>What if my security software flags or blocks it?</b></summary>

It hooks in through the system's own XAML diagnostics interface (the same mechanism the system itself uses for extensions), but "sending a module into another process" is a pattern security software tends to treat as suspicious. If it is blocked or flagged, add the program folder to your trust list and try again.
</details>

<details>
<summary><b>Why does a long app list need so much scrolling?</b></summary>

That is the current trade-off: endpoint volume and the app list share one scrolling area, so a long list has to be scrolled. Later versions will look at compressing or grouping it.
</details>

<details>
<summary><b>Is Windows 10 supported?</b></summary>

No. **Windows 11 26H2 (Build 26300)** or later is required; on older builds the program refuses to start and explains why.
</details>

---

## Contribution & Support

### Build and self tests

The build requires the Visual Studio C++ toolchain, Windows SDK, CMake, PowerShell 7 and .NET 10 SDK. `global.json` restricts the build SDK to stable .NET 10.0 releases. CI uses Visual Studio 2026. The first build obtains the x64 XAML diagnostics component from a pinned Windows SDK package on Microsoft's official NuGet feed, verifies its SHA-256 hash, Microsoft signature and architecture, and caches it in `obj/sdk-deps`. The build also caches the official VB-CABLE Pack45 with a pinned SHA-256 hash in `obj/driver-deps/vbcable` and embeds the original INF, CAT and both SYS files referenced by the INF in `vmex_core.dll`. The WPF manager targets .NET Framework 4.8, built into Windows 11.

```powershell
dotnet test
```

CTest verifies uninstall failure protection, partial audio reset failures, command parsing and real local pipes, configuration and resources. A separate WPF window smoke test checks real controls, light and dark themes, control templates and layout. Tests do not clear user audio preferences. Routing on real devices, saved volume after restarting applications and meter readability at different scale factors still require machine validation.

Release automation runs tests before packaging, excluding the interactive `manager.wpf` check. Locally, run `dotnet test` in the repository root to automatically prepare fixtures and run every CTest suite and release workflow contract, with no arguments or additional entry points. Tests never commit or push, and normal builds do not run tests. See [testing instructions](../../Test/README.md) for coverage and report locations.

When a matching lowercase `v` tag is published as a Release, the workflow verifies the payload and builds a single Setup EXE with EricSoftInstaller v1.0.0. After uploading Setup, it reads the first line of `.releasenote.md` as the Release title and the remaining lines as the body. Failed releases return to draft. Promotion requires 48 hours, the Setup asset, a successful release run for that tag, and clearance of open `block-release` issues and `[no-release]` markers in the title or body.

We welcome contributions of any kind — bug reports, documentation improvements or code (PRs).

*   Found a problem or have an idea? Open an [Issue](https://github.com/EricZhang233/VolumeMixerExtender/issues) with reproduction steps and the logs from `%TEMP%\EricSoft\VolumeMixerExtender\log`, and it will be handled faster.
*   Want to get involved in development? The project builds with CMake and Visual Studio, and the background host and manager share one Core, so a single change takes effect on both sides.

If you find this project helpful, please give it a heart-felt ⭐️ **Star**!

<a name="thanks"></a>

## Special Thanks

*   Recording mode uses the standard VB-CABLE virtual audio driver from VB-Audio. VB-CABLE is donationware, and donations or license purchases are welcome. [VB-CABLE website](https://www.vb-cable.com/) · [Independent licensing terms](https://vb-audio.com/Services/licensing.htm)
*   [**Windows App SDK / XAML diagnostics**](https://learn.microsoft.com/windows/apps/): the ability to take over the page rests on the XAML diagnostics and visual tree interfaces that ship with the system.

---

This project is licensed under [GPL-3.0](../../LICENSE).

<div align="center">
  Developed by EricSoft
</div>
