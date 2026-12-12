# War3DeathSettlement

[中文](README.md) | English

A local damage-capture, death-settlement, and damage-review tool for Warcraft III.

The project uses WFE to inject a native capture module, `UDamageWatcher.dll`. That module records
every damage event and writes it to a local SQLite database; the desktop application only reads that
SQLite file and presents death settlement, damage events, battlefield units, and historical sessions.

## Repository layout

| Path | Purpose |
| --- | --- |
| `Source/` | Production source code, build tooling, and project documentation |
| `Source/Native/` | In-game native capture module and damage hooks |
| `Source/DesktopHost/` | Vue desktop shell (.NET + WebView2 with native fallback) |
| `Source/DesktopNative/` | Win32/C++ native desktop viewer (~1.3 MB, static SQLite) |
| `Source/web/` | Vue 3 UI source |
| `Source/tools/` | Deployment, installation, and release scripts |
| `TempAnalysis/` | Reverse-engineering notes, probes, screenshots, extracted data, and one-off verification output |
| `release/` | Build output packages; not tracked by Git |
| `需求文档.md` | Product requirements, data definitions, and acceptance criteria |
| `问题.md` | Issue log, investigation notes, and solutions |
| `AGENTS.md` | Project development conventions |

`Source` holds production code only; analysis, investigation, and verification artifacts belong in
`TempAnalysis`.

## Build and release

The build machine requires:

- .NET 10 SDK
- Node.js and npm
- Visual Studio C++ Build Tools and the Windows SDK

From the repository root, run:

```powershell
cd Source
powershell -ExecutionPolicy Bypass -File tools\package_release.ps1
```

The script will:

1. Install front-end dependencies and build the Vue pages.
2. Recompile `UDamageWatcher.dll` from `Source/Native`.
3. Publish the .NET 10 multi-file desktop application and copy the app-relative .NET runtime into `Desktop\runtime\`.
4. Write the complete release package to `release/` at the repository root.

The deliverable is the `release/<package>/` folder itself; no zip archive is produced.

End users do not need to install .NET. The desktop uses the Vue UI when the Microsoft Edge
WebView2 Runtime is present and falls back to a native WinForms window when it is not.

## Usage

1. Install `UDamageWatcher.dll` into WFE's `Libraries` directory
   (`WFE\Application\Libraries`) and enable additional libraries in the WFE launcher.
2. Launch Warcraft III and enter a map, then use WFE to inject.
3. Run `Desktop\War3DeathSettlement.exe` to inspect the local SQLite data.

![Install and enable additional library](安装并开启附加库.png)

Two desktop EXEs are provided:

- `War3DeathSettlement.exe`: Vue UI; falls back to the native window when WebView2 is absent (~104 MB).
- `War3DeathSettlement.Native.exe`: Win32/C++ native viewer, about 1.3 MB, no .NET or
  WebView2 dependency.

Both read the same SQLite database; the native build also supports settlements, events,
units, history, and the damage breakdown dialog.

After updating `UDamageWatcher.dll`, restart Warcraft III.

Keep the whole `Desktop` folder together: `War3DeathSettlement.exe` resolves the .NET runtime from
`runtime\` (app-relative layout), so copying the exe alone will not start.
See [需求文档 13.1](需求文档.md) and [Source/DesktopHost/README.md](Source/DesktopHost/README.md).

## Documentation

The detailed documents are currently written in Chinese:

- Full architecture, data definitions, development, and troubleshooting: [Source/README.md](Source/README.md)
- Product requirements and acceptance criteria: [需求文档.md](需求文档.md)
- Historical issues and solutions: [问题.md](问题.md)
- Development and directory conventions: [AGENTS.md](AGENTS.md)
