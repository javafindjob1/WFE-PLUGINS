# Vue Desktop

主界面使用 Vue 3，桌面容器使用 WinForms + WebView2。旧 WinForms 页面保留作回滚参考，
正式发布由 `War3DeathSettlement.Desktop.csproj` 生成多文件桌面程序：
`War3DeathSettlement.exe` 必须和同目录的应用 dll、`runtime\`（app 相对 .NET 运行时）一起分发。

## 职责划分

- Vue：死亡结算、伤害事件、战场单位、搜索、分页、历史抽屉与桌面工具栏。
- C#：读取 ddh 写入的 SQLite，不扫描游戏内存、不打开共享内存、不注入游戏。
- WebView2：承载内嵌的 Vue 静态资源，并通过 `postMessage` 与 C# 双向通信。
  WebView2 包程序集放在 `Desktop\webview2\`；`AssemblyProbe` 在启动时注册
  `AssemblyLoadContext.Default.Resolving`，因为宿主只按文件名在应用目录解析 NuGet 包资产。

## 构建

```powershell
cd <DeathSettlement>
.\tools\package_release.ps1
```

脚本会：

1. 安装前端依赖并构建 `web`。
2. 重新编译 `Native\UDamageWatcher.dll`。
3. 以框架依赖方式发布桌面程序，并把 app 相对 .NET 运行时复制到 `runtime\`。
4. 将发布包写入仓库根目录 `..\release\`。

### 单文件发布（部署到 WFE 根目录）

```powershell
dotnet publish Source\DesktopHost\War3DeathSettlement.Desktop.csproj `
  -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true `
  -o Source\publish_single
```

`IncludeNativeLibrariesForSelfExtract=true` 已固定在 csproj：发布目录应只有 EXE
（以及可忽略的 `*.xml` 文档），**不能**再出现外部 `WebView2Loader.dll`。出现外部 loader
说明属性没生效，单独分发 EXE 会报 `WebView2 初始化失败… Dll was not found.`
（见 问题.md P191）。分发时只取 EXE，部署到 WFE 根目录。

对外分发前建议用公开可信的代码签名证书对 EXE 和 `UDamageWatcher.dll` 做 Authenticode
签名（SHA-256 + 时间戳）。未签名的单文件 EXE 容易被 360 等国产杀软误报（见 问题.md P192）；
自签名证书无效。

### 两个 EXE（Vue + 原生）

```powershell
powershell -ExecutionPolicy Bypass -File Source\tools\package_exes.ps1
```

输出到 `release\exes\`：

- `War3DeathSettlement.exe`：Vue 界面，WebView2 缺失时自动切到 .NET 原生界面；
- `War3DeathSettlement.Native.exe`：`Source\DesktopNative` 下的 Win32/C++ 原生界面，
  静态链接 SQLite，约 1.3 MB，不依赖 .NET 或 WebView2；
- 同名 `.zip` 各含一个 EXE。

C++ 原生版由 `DesktopNative\build_native_exe.ps1` 用 MSVC x64 构建；`package_exes.ps1`
会先发布 Vue 版，再调用该脚本。原生版读取同一份 `%LOCALAPPDATA%\War3DeathSettlement\ddh\ddh-events.db`，
支持死亡结算、伤害事件、战场单位、历史会话、搜索、分页和伤害构成明细。

### 无 WebView2 Runtime 时（网吧 / 精简系统）

启动时先尝试 WebView2；初始化失败会自动打开原生 WinForms 界面，不再弹错误后退出。
也可以用 `War3DeathSettlement.exe --native` 或环境变量 `DSS_DESKTOP_NATIVE=1` 强制原生界面。
原生界面读取同一份 SQLite，支持死亡结算、伤害事件、战场单位、历史会话、搜索、分页和
伤害构成明细；设置/皮肤仍由 Vue 界面或插件侧管理（见 问题.md P193）。

## 桌面命令

当前支持：

- `history-list`
- `history-load`
- `resume-live`
- `open-logs`
- `settings-get`
- `settings-save`

设置命令同时保存游戏内阵亡总结开关和界面语言；语言支持 `EN`、`RU`、`SE`、
`DE`、`VN`、`CN`、`KR`、`ES`、`PT`。
同一命令还保存界面皮肤：`ember`、`frost`、`crimson`、`jade`。

Vue 静态资源内嵌到 `War3DeathSettlement.dll`，不依赖同目录网页文件。有 WebView2 时使用
Vue 界面；缺少 WebView2 Runtime 时自动降级到原生 WinForms 界面。

## WFE 采集 + 桌面查看

发布包中运行所需文件：

```text
Desktop\
  War3DeathSettlement.exe           apphost，双击运行
  War3DeathSettlement.dll           应用与内嵌 Vue 页面
  War3DeathSettlement.deps.json
  War3DeathSettlement.runtimeconfig.json
  WebView2Loader.dll                 WebView2 原生加载器（必须在根目录，不能删）
  webview2\                          WebView2 包程序集（由 AssemblyProbe 从子目录加载）
    Microsoft.Web.WebView2.Core.dll
    Microsoft.Web.WebView2.WinForms.dll
    Microsoft.Web.WebView2.Wpf.dll
  runtime\
    host\fxr\<版本>\hostfxr.dll     app 相对 .NET 宿主
    shared\Microsoft.NETCore.App\<版本>\
    shared\Microsoft.WindowsDesktop.App\<版本>\
  runtimes\win-x64\native\WebView2Loader.dll   发布产物副本，实际加载根目录那份
Game\
  WFE-Libraries\
    UDamageWatcher.dll
```

运行顺序：

1. 通过 WFE 启动魔兽并进入地图，由 WFE 加载 `Game\WFE-Libraries\UDamageWatcher.dll`。
2. 运行 `Desktop\War3DeathSettlement.exe`。
3. 桌面程序只读取 ddh 写入的 SQLite，不注入游戏，也不请求 CUnit 属性。
