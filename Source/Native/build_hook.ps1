# build_hook.ps1 -- build the injected hook DLL (32-bit) and its injector.
# ASCII only (Windows PowerShell 5.1 reads BOM-less .ps1 as ANSI).

[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$root = if ($PSScriptRoot) { $PSScriptRoot } else { (Get-Location).Path }
$dllName = 'UDamageWatcher.dll'

# 构建标记：git 短哈希 + 工作区脏标记 + 时间，写进 DLL 日志
$gitTag = 'dev'
try { $gitTag = (& git -C $root rev-parse --short HEAD) } catch { }
$gitDirty = ''
try { if (& git -C $root status --porcelain .) { $gitDirty = '-dirty' } } catch { }
$buildTag = "$gitTag$gitDirty " + (Get-Date -Format 'yyyy-MM-dd HH:mm')
Set-Content -LiteralPath (Join-Path $root 'ddh_build.h') -Value ("#define DDH_BUILD_TAG `"$buildTag`"") -Encoding ASCII
Set-Location $root

function Die($m) { Write-Host $m -ForegroundColor Red; exit 1 }

function Find-Cl {
    $bases = @(
        'C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Tools\MSVC',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC',
        'C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Tools\MSVC',
        'C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Tools\MSVC',
        'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Tools\MSVC',
        'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC'
    )
    $all = @()
    foreach ($b in $bases) { if (Test-Path $b) { $all += Get-ChildItem $b -Directory -ErrorAction SilentlyContinue } }
    if ($all.Count -eq 0) { Die 'MSVC not found' }
    $ver = $all | Sort-Object Name -Descending | Select-Object -First 1
    $cl = Join-Path $ver.FullName 'bin\Hostx64\x86\cl.exe'
    if (-not (Test-Path $cl)) { $cl = Join-Path $ver.FullName 'bin\Hostx86\x86\cl.exe' }
    if (-not (Test-Path $cl)) { Die "cl.exe (x86) not found under $($ver.FullName)" }
    return @{ Cl = $cl; Root = $ver.FullName }
}
function Find-Sdk([string]$Kind) {
    foreach ($b in @('C:\Windows Kits\10', 'D:\Windows Kits\10', 'C:\Program Files (x86)\Windows Kits\10')) {
        $k = Join-Path $b $Kind
        if (Test-Path $k) {
            $ver = Get-ChildItem $k -Directory -ErrorAction SilentlyContinue | Sort-Object Name -Descending | Select-Object -First 1
            if ($ver) { return $ver.FullName }
        }
    }
    Die "Windows SDK $Kind not found"
}

$msvc = Find-Cl
$sdkInc = Find-Sdk 'Include'
$sdkLib = Find-Sdk 'Lib'
$env:INCLUDE = "$($msvc.Root)\include;$sdkInc\ucrt;$sdkInc\shared;$sdkInc\um"
$env:LIB     = "$($msvc.Root)\lib\x86;$sdkLib\ucrt\x86;$sdkLib\um\x86"
$env:PATH    = (Split-Path $msvc.Cl -Parent) + ';' + $env:PATH

# SDK version dir is also needed to locate rc.exe (embedded UI resources).
$sdkVer = Split-Path $sdkInc -Leaf
$sdkRoot = Split-Path (Split-Path $sdkInc -Parent) -Parent
$rc = Join-Path $sdkRoot "bin\$sdkVer\x86\rc.exe"
if (-not (Test-Path $rc)) {
    $rc = Join-Path $sdkRoot "bin\$sdkVer\x64\rc.exe"
}
if (-not (Test-Path $rc)) { Die "rc.exe not found under $sdkRoot\bin\$sdkVer" }

Write-Host "cl: $($msvc.Cl)" -ForegroundColor DarkGray
Write-Host "rc: $rc" -ForegroundColor DarkGray

Write-Host "== 1/2 combined $dllName ==" -ForegroundColor Cyan
& $rc /nologo /fo ddh_ui_assets.res ddh_ui_assets.rc
if ($LASTEXITCODE -ne 0) { Die "rc UI assets failed ($LASTEXITCODE)" }

& $msvc.Cl /nologo /LD /O2 /MD /EHsc /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I"sqlite" /I"third_party\detours" /DSQLITE_THREADSAFE=1 /DSQLITE_OMIT_LOAD_EXTENSION ddh.cpp ddh_ui_assets.res "third_party\detours\detours.cpp" "third_party\detours\modules.cpp" "third_party\detours\disasm.cpp" "third_party\detours\image.cpp" "third_party\detours\creatwth.cpp" "third_party\detours\disolx86.cpp" "third_party\detours\disolx64.cpp" "third_party\detours\disolia64.cpp" "third_party\detours\disolarm.cpp" "third_party\detours\disolarm64.cpp" "sqlite\sqlite3.c" /link "/OUT:$dllName" /INCREMENTAL:NO user32.lib shell32.lib ole32.lib uuid.lib
if ($LASTEXITCODE -ne 0) { Die "combined $dllName build failed ($LASTEXITCODE)" }

Remove-Item *.obj, *.exp, *.lib, *.res -ErrorAction SilentlyContinue
Write-Host '== done ==' -ForegroundColor Green
Get-ChildItem $dllName | Select-Object Length, Name | Format-Table -AutoSize
