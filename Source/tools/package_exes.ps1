# package_exes.ps1 -- build the two desktop EXEs.
#
#   War3DeathSettlement.exe        Vue UI (.NET single-file, auto native fallback)
#   War3DeathSettlement.Native.exe small Win32/C++ native viewer (no .NET/WebView2)
#
# Output: release\exes\ (EXEs + one-file ZIPs). ASCII only.

[CmdletBinding()]
param(
    [string]$OutputRoot = '',
    [switch]$NoZip
)

$ErrorActionPreference = 'Stop'
$sourceRoot = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceRoot -Parent
if (-not $OutputRoot) {
    $OutputRoot = Join-Path $repoRoot 'release\exes'
}
New-Item -ItemType Directory -Force -Path $OutputRoot | Out-Null

$project = Join-Path $sourceRoot 'DesktopHost\War3DeathSettlement.Desktop.csproj'
$vueOut = Join-Path $sourceRoot 'publish_single'

function Assert-ExitCode([string]$what) {
    if ($LASTEXITCODE -ne 0) { throw "$what failed ($LASTEXITCODE)" }
}

Write-Host '== publish Vue exe ==' -ForegroundColor Cyan
# Clean first so an older build state cannot leak into the Vue build.
Remove-Item -LiteralPath (Join-Path $sourceRoot 'DesktopHost\obj') -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath (Join-Path $sourceRoot 'DesktopHost\bin') -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath $vueOut -Recurse -Force -ErrorAction SilentlyContinue
dotnet publish $project -c Release -r win-x64 --self-contained true `
    -p:PublishSingleFile=true -o $vueOut --nologo
Assert-ExitCode 'Vue publish'
if (Test-Path -LiteralPath (Join-Path $vueOut 'WebView2Loader.dll')) {
    throw 'Vue exe must embed WebView2Loader.dll; the external loader must not be published'
}

$vueExe = Join-Path $vueOut 'War3DeathSettlement.exe'
if (-not (Test-Path -LiteralPath $vueExe)) { throw "Missing: $vueExe" }
$vueTarget = Join-Path $OutputRoot 'War3DeathSettlement.exe'
Copy-Item -LiteralPath $vueExe -Destination $vueTarget -Force

Write-Host '== build C++ native exe ==' -ForegroundColor Cyan
Get-Process -Name 'War3DeathSettlement.Native' -ErrorAction SilentlyContinue |
    Stop-Process -Force -ErrorAction SilentlyContinue
& (Join-Path $sourceRoot 'DesktopNative\build_native_exe.ps1') -OutDir $OutputRoot
if ($LASTEXITCODE -ne 0) { throw "Native build failed ($LASTEXITCODE)" }
$nativeTarget = Join-Path $OutputRoot 'War3DeathSettlement.Native.exe'
if (-not (Test-Path -LiteralPath $nativeTarget)) { throw "Missing: $nativeTarget" }
$nativeSize = (Get-Item -LiteralPath $nativeTarget).Length
if ($nativeSize -gt 10MB) {
    throw "Native exe is unexpectedly large ($nativeSize bytes); expected the small Win32 build"
}

Write-Host '== zip ==' -ForegroundColor Cyan
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
function New-SingleFileZip([string]$exePath, [string]$zipPath) {
    if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
    $archive = [IO.Compression.ZipFile]::Open($zipPath, [IO.Compression.ZipArchiveMode]::Create)
    try {
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive, $exePath, [IO.Path]::GetFileName($exePath),
            [IO.Compression.CompressionLevel]::Optimal) | Out-Null
    }
    finally {
        $archive.Dispose()
    }
}
if (-not $NoZip) {
    New-SingleFileZip $vueTarget (Join-Path $OutputRoot 'War3DeathSettlement.zip')
    New-SingleFileZip $nativeTarget (Join-Path $OutputRoot 'War3DeathSettlement.Native.zip')
}

Write-Host ''
foreach ($file in Get-ChildItem -LiteralPath $OutputRoot -File | Sort-Object Name) {
    $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    Write-Host ("{0,12:N0}  {1}  {2}" -f $file.Length, $hash, $file.Name) -ForegroundColor Green
}
Write-Host "OUTPUT=$OutputRoot" -ForegroundColor Green
