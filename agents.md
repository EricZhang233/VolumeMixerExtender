母法：https://github.com/EricZhang233/EricRepoRule —— 需要完全读取并遵守此仓库所有规范，本文件其余部分为本仓库私有规范。

---

## 本仓库私有规范

### 1. 壳层与 Core 落位（补充母法第 7 条）
本仓库为 C++20 / CMake 工程，壳层与 Core 的对应关系固定如下：
- 宿主壳层 `vmex.exe`：根目录 `Program.cpp`，无控制台常驻，只做进程生命周期编排。
- 管理器壳层 `vmex_manager.exe`：`Manager/`，使用 C#、WPF 与 .NET Framework 4.8，只做界面与异步调用；主进程与自启入口不依赖管理器或 .NET。
- UI 层 `vmex_tap`：注入载荷（`Components/inject.tap`），只做 XAML 页面渲染。
- 注入入口 `vmex_launcher`：注入载荷（`Components/inject.launcher`），只做把 TAP 与诊断模块装进目标进程。
- 共享业务模块位于 `Core/`。

### 2. 文本资源（补充母法第 8 条）
构建期嵌入根目录 `text.yaml`，运行期经 `Core/TextService` 取用。

日志使用调用点固定英文字符串，不走 i18n，不在 `text.yaml` 保存日志模板。日志系统对齐 EricGameLauncher：有界异步写入、关键级别兜底、分卷与留存清理、脱敏、调用位置、操作关联与耗时、退出刷盘；独立更新器遵循同一规则。

### 3. 无注释原则的例外（补充母法第 1 条）
`docs/poc/` 为 PoC 证据归档，内容与注释保持原样，不适用无注释原则。

### 4. 版本唯一来源（补充母法第 10 条）
版本号唯一来源为根目录 `Version.h` 的 `VMEX_VERSION_STRING` 与 `VMEX_PRODUCT_NAME`。

### 5. 按需引入的母法规范
- `github-workflows.md`：采用 `post_release.yml` 与 `promote_prerelease.yml`。
- Release 工作流在打包前调用 `dotnet test`，跳过依赖交互桌面的 `manager.wpf`。无需提交本地 output 压缩包。
- 采用 `devrules.md` 的用户级小配置和缓存路径，日志放在缓存根目录下。

### 6. 无 CLI 架构（替代母法第 6 条）

本项目不提供 CLI 壳层、公开命令解析或内置命令行文档。管理能力由 WPF 管理器直接调用 Core；面板经本机管道调用 Core。录制保护使用后台宿主的内部入口，静默更新器直接调用 Core 完成停机和注入清理。

### 7. 测试入口

- 仓库根目录的 `dotnet test` 是唯一测试入口，本地无需参数即可执行全部套件。测试通过不自动提交、推送或发布。
- CMake 默认 BUILD_TESTING=OFF，dotnet test 内部自动准备 Debug 测试产物，执行适用的 CTest 和发布契约检查。根目录测试 csproj 仅用于编排，不改变原生程序的 CMake 构建方式。
- 发行构建保留依赖签名、哈希、架构及发布包完整性校验，这些校验不运行 Core、管理器等功能测试套件。
