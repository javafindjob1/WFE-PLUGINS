# War3DeathSettlement

中文 | [English](README.en.md)

魔兽争霸本地伤害采集、死亡结算和伤害复盘工具。

项目使用 WFE 注入原生采集模块 `UDamageWatcher.dll`，由采集模块记录逐笔伤害并写入本机
SQLite；桌面程序只读取 SQLite，提供死亡结算、伤害事件、战场单位和历史会话。

## 目录结构

| 路径 | 用途 |
| --- | --- |
| `Source/` | 正式源码、构建工具和项目说明 |
| `Source/Native/` | 游戏内原生采集模块和伤害钩子 |
| `Source/DesktopHost/` | Vue 桌面包壳（.NET + WebView2，原生界面回退） |
| `Source/DesktopNative/` | Win32/C++ 原生桌面版（约 1.3 MB，静态 SQLite） |
| `Source/web/` | Vue 3 页面源码 |
| `Source/tools/` | 部署、安装和发布脚本 |
| `TempAnalysis/` | 逆向、探针、截图、提取数据和一次性验证产物 |
| `release/` | 构建生成的发布包，不纳入 Git |
| `需求文档.md` | 产品需求、数据口径和验收标准 |
| `问题.md` | 问题记录、排查过程和解决方案 |
| `AGENTS.md` | 项目开发约定 |

`Source` 只放正式源码；分析、排查和验证产物统一放入 `TempAnalysis`。

## 构建与发布

构建机需要：

- .NET 10 SDK
- Node.js 和 npm
- Visual Studio C++ Build Tools 与 Windows SDK

从源码目录执行：

```powershell
cd Source
powershell -ExecutionPolicy Bypass -File tools\package_release.ps1
```

脚本会：

1. 安装前端依赖并构建 Vue 页面。
2. 从 `Source/Native` 重新编译 `UDamageWatcher.dll`。
3. 发布 .NET 10 多文件桌面程序，并把 app 相对运行时整理到 `Desktop\runtime\`。
4. 将完整发布包写入仓库根目录 `release/`。

发布物就是 `release/<包名>/` 目录本身，不再生成 zip 压缩包。

最终用户不需要安装 .NET。桌面有 WebView2 Runtime 时使用 Vue 页面，没有时自动降级到
原生界面。

## 使用方式

1. 安装`UDamageWatcher.dll`到Libraries中，并在 WFE 启动器里启用附加库。
2. 启动魔兽、进入地图，使用WFE，并注入。
3. 运行 `Desktop\War3DeathSettlement.exe` 查看本机 SQLite 数据。

![安装并开启附加库](安装并开启附加库.png)

桌面版提供两个 EXE：

- `War3DeathSettlement.exe`：Vue 界面；有 WebView2 Runtime 时用 Vue，没有时自动切换到原生界面（约 104 MB）。
- `War3DeathSettlement.Native.exe`：Win32/C++ 原生界面，约 1.3 MB，不依赖 .NET 或 WebView2，
  网吧/精简系统可直接运行。

两个 EXE 读取同一份 SQLite，原生版也支持死亡结算、伤害事件、战场单位、历史会话和伤害构成明细。

更新 `UDamageWatcher.dll` 后重启魔兽。

`Desktop` 目录必须整体保留：`War3DeathSettlement.exe` 依赖同目录的 `runtime\`
（app 相对 .NET 运行时），只复制 exe 无法启动。目录结构见
[需求文档 13.1](需求文档.md) 与 [Source/DesktopHost/README.md](Source/DesktopHost/README.md)。

## 文档

- 完整架构、数据口径、开发与排障说明：[Source/README.md](Source/README.md)
- 产品需求和验收标准：[需求文档.md](需求文档.md)
- 历史问题和解决方案：[问题.md](问题.md)
- 开发与目录约定：[AGENTS.md](AGENTS.md)
