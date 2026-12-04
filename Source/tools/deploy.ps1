# deploy.ps1 -- publish the desktop app into publish\ with the app-relative .NET runtime.
#
# The desktop project is framework-dependent and uses AppHostRelativeDotNet=runtime, so
# the apphost needs the runtime under publish\runtime\. This helper produces the same
# folder shape as the release package, for quick local runs.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File tools\deploy.ps1
#   powershell -ExecutionPolicy Bypass -File tools\deploy.ps1 -NoBuild
#
# ASCII only (Windows PowerShell 5.1 reads BOM-less .ps1 as ANSI).

[CmdletBinding()]
param(
    [string]$Configuration = 'Release',
    [switch]$NoBuild
)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
. (Join-Path $PSScriptRoot 'layout_runtime.ps1')
Push-Location $root
try {
    $dst = Join-Path $root 'publish'

    if (-not $NoBuild) {
        Write-Host "== publish ($Configuration) ==" -ForegroundColor Cyan
        dotnet publish (Join-Path $root 'DesktopHost\War3DeathSettlement.Desktop.csproj') `
            -c $Configuration -r win-x64 --self-contained false `
            -o $dst `
            -p:PublishSingleFile=false `
            -p:AppHostRelativeDotNet=runtime `
            --nologo
        if ($LASTEXITCODE -ne 0) { throw "publish failed ($LASTEXITCODE)" }
    }

    if (-not (Test-Path -LiteralPath $dst)) { throw "publish output not found: $dst" }

    Write-Host "== copy app-relative runtime ==" -ForegroundColor Cyan
    $layout = Add-AppRelativeRuntime -DesktopDir $dst -MinimumRuntime ([version]'10.0.0')
    Write-Host ("   runtime: {0} (desktop {1})" -f $layout.CoreVersion, $layout.DesktopVersion) -ForegroundColor DarkGray

    Write-Host "== arrange WebView2 assemblies ==" -ForegroundColor Cyan
    $moved = Move-WebView2Assemblies -DesktopDir $dst
    Write-Host ("   webview2: " + ($moved -join ', ')) -ForegroundColor DarkGray

    Get-ChildItem -LiteralPath $dst -Filter '*.xml' -File | Remove-Item -Force

    Write-Host "== clear Mark-of-the-Web ==" -ForegroundColor Cyan
    & (Join-Path $PSScriptRoot 'unblock.ps1') -Path $dst

    $exe = Join-Path $dst 'War3DeathSettlement.exe'
    $stamp = (Get-Item $exe).LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss')
    $hasAdmin = $false
    try {
        $bytes = [IO.File]::ReadAllBytes($exe)
        $ascii = [Text.Encoding]::ASCII.GetString($bytes)
        $hasAdmin = $ascii.Contains('requireAdministrator')
    } catch { }

    Write-Host ""
    Write-Host "publish\War3DeathSettlement.exe" -ForegroundColor Green
    Write-Host ("  build stamp : {0}   (title bar shows this)" -f $stamp)
    Write-Host ("  elevation   : {0}" -f $(if ($hasAdmin) { 'requireAdministrator (UAC shield)' } else { 'asInvoker' }))
} finally {
    Pop-Location
}
