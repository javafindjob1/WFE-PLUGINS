# build_native_exe.ps1 -- build the small Win32 native desktop EXE (x64).
# ASCII only (Windows PowerShell 5.1 reads BOM-less .ps1 as ANSI).

[CmdletBinding()]
param(
    [string]$OutDir = ''
)

$ErrorActionPreference = 'Stop'
$root = if ($PSScriptRoot) { $PSScriptRoot } else { (Get-Location).Path }
$sourceRoot = Split-Path $root -Parent
$repoRoot = Split-Path $sourceRoot -Parent
if (-not $OutDir) {
    $OutDir = Join-Path $repoRoot 'release\exes'
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

function Die($message) { Write-Host $message -ForegroundColor Red; exit 1 }

function Find-Msvc {
    $bases = @(
        'C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Tools\MSVC',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC',
        'C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Tools\MSVC',
        'C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Tools\MSVC',
        'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Tools\MSVC',
        'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC'
    )
    $all = @()
    foreach ($base in $bases) {
        if (Test-Path $base) {
            $all += Get-ChildItem $base -Directory -ErrorAction SilentlyContinue
        }
    }
    if ($all.Count -eq 0) { Die 'MSVC not found' }
    $ver = $all | Sort-Object Name -Descending | Select-Object -First 1
    $cl = Join-Path $ver.FullName 'bin\Hostx64\x64\cl.exe'
    if (-not (Test-Path $cl)) { $cl = Join-Path $ver.FullName 'bin\Hostx86\x64\cl.exe' }
    if (-not (Test-Path $cl)) { Die "cl.exe (x64) not found under $($ver.FullName)" }
    return @{ Cl = $cl; Root = $ver.FullName }
}

function Find-Sdk([string]$kind) {
    foreach ($base in @('C:\Windows Kits\10', 'D:\Windows Kits\10', 'C:\Program Files (x86)\Windows Kits\10')) {
        $path = Join-Path $base $kind
        if (Test-Path $path) {
            $ver = Get-ChildItem $path -Directory -ErrorAction SilentlyContinue |
                Sort-Object Name -Descending | Select-Object -First 1
            if ($ver) { return $ver.FullName }
        }
    }
    Die "Windows SDK $kind not found"
}

$msvc = Find-Msvc
$sdkInc = Find-Sdk 'Include'
$sdkLib = Find-Sdk 'Lib'
$env:INCLUDE = "$($msvc.Root)\include;$sdkInc\ucrt;$sdkInc\shared;$sdkInc\um"
$env:LIB = "$($msvc.Root)\lib\x64;$sdkLib\ucrt\x64;$sdkLib\um\x64"
$sdkVer = Split-Path $sdkInc -Leaf
$sdkRoot = Split-Path (Split-Path $sdkInc -Parent) -Parent
$env:PATH = (Split-Path $msvc.Cl -Parent) + ';' + (Join-Path $sdkRoot "bin\$sdkVer\x64") + ';' + $env:PATH
$rc = Join-Path $sdkRoot "bin\$sdkVer\x64\rc.exe"
if (-not (Test-Path $rc)) { $rc = Join-Path $sdkRoot "bin\$sdkVer\x86\rc.exe" }
if (-not (Test-Path $rc)) { Die "rc.exe not found under $sdkRoot\bin" }

Write-Host "cl: $($msvc.Cl)" -ForegroundColor DarkGray
Write-Host "rc: $rc" -ForegroundColor DarkGray

$sqliteDir = Join-Path $sourceRoot 'Native\sqlite'
$buildDir = Join-Path $root 'build'
if (Test-Path $buildDir) { Remove-Item -LiteralPath $buildDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
Push-Location $buildDir
try {
    Write-Host '== compile rc ==' -ForegroundColor Cyan
    & $rc /nologo /fo desktop_native.res (Join-Path $root 'desktop_native.rc')
    if ($LASTEXITCODE -ne 0) { Die "rc failed ($LASTEXITCODE)" }

    Write-Host '== compile cpp ==' -ForegroundColor Cyan
    & $msvc.Cl /nologo /c /O2 /MT /EHsc /std:c++20 /utf-8 /DUNICODE /D_UNICODE `
        /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DSQLITE_OMIT_LOAD_EXTENSION `
        /DSQLITE_THREADSAFE=0 /DSQLITE_OMIT_DEPRECATED `
        /I"$sqliteDir" (Join-Path $root 'desktop_native.cpp')
    if ($LASTEXITCODE -ne 0) { Die "cl cpp failed ($LASTEXITCODE)" }

    Write-Host '== compile sqlite ==' -ForegroundColor Cyan
    & $msvc.Cl /nologo /c /O2 /MT /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN `
        /DNOMINMAX /DSQLITE_OMIT_LOAD_EXTENSION /DSQLITE_THREADSAFE=0 `
        /DSQLITE_OMIT_DEPRECATED /I"$sqliteDir" (Join-Path $sqliteDir 'sqlite3.c')
    if ($LASTEXITCODE -ne 0) { Die "cl sqlite failed ($LASTEXITCODE)" }

    Write-Host '== link ==' -ForegroundColor Cyan
    $manifest = Join-Path $root 'desktop_native.manifest'
    $out = Join-Path $OutDir 'War3DeathSettlement.Native.exe'
    & $msvc.Cl /nologo /MT /O2 /utf-8 /DUNICODE /D_UNICODE desktop_native.obj sqlite3.obj `
        desktop_native.res /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED `
        "/MANIFESTINPUT:$manifest" /OUT:"$out" `
        user32.lib gdi32.lib comctl32.lib shell32.lib ole32.lib advapi32.lib `
        uxtheme.lib dwmapi.lib
    if ($LASTEXITCODE -ne 0) { Die "link failed ($LASTEXITCODE)" }

    $file = Get-Item -LiteralPath $out
    $hash = (Get-FileHash -LiteralPath $out -Algorithm SHA256).Hash.ToLowerInvariant()
    Write-Host ''
    Write-Host ("OUTPUT={0}" -f $file.FullName) -ForegroundColor Green
    Write-Host ("SIZE={0}" -f $file.Length) -ForegroundColor Green
    Write-Host ("SHA256={0}" -f $hash) -ForegroundColor Green
}
finally {
    Pop-Location
}
