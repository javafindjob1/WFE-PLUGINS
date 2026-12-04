# layout_runtime.ps1 -- copy the app-relative .NET runtime into Desktop\runtime\.
#
# The desktop app is published framework-dependent with AppHostRelativeDotNet=runtime,
# so the apphost resolves the runtime from the desktop folder itself:
#
#   Desktop\runtime\host\fxr\<version>\hostfxr.dll
#   Desktop\runtime\shared\Microsoft.NETCore.App\<version>\...
#   Desktop\runtime\shared\Microsoft.WindowsDesktop.App\<version>\...
#
# The folders are copied from the locally installed .NET root (the SDK that built the
# package). Culture satellite folders of the desktop framework are skipped: framework
# resources then fall back to the neutral (English) resources, which keeps the package
# about 17 MB smaller.
#
# ASCII only (Windows PowerShell 5.1 reads BOM-less .ps1 as ANSI).

function Get-DotNetRoot {
    $cmd = Get-Command dotnet -ErrorAction SilentlyContinue
    if (-not $cmd) { throw 'dotnet was not found on PATH' }
    return (Split-Path $cmd.Source -Parent)
}

function Find-FrameworkVersion([string]$SharedRoot, [string]$Name, [version]$Minimum) {
    $dir = Join-Path $SharedRoot $Name
    if (-not (Test-Path -LiteralPath $dir)) { throw "Missing shared framework: $dir" }

    $candidates = @(Get-ChildItem -LiteralPath $dir -Directory | ForEach-Object {
        $parsed = $null
        if ([version]::TryParse($_.Name, [ref]$parsed)) {
            [pscustomobject]@{ Version = $parsed; Path = $_.FullName }
        }
    } | Where-Object {
        $_.Version.Major -eq $Minimum.Major -and $_.Version -ge $Minimum
    } | Sort-Object Version)

    if ($candidates.Count -eq 0) {
        throw "No $Name framework >= $Minimum installed under $SharedRoot"
    }
    return $candidates[$candidates.Count - 1]
}

function Add-AppRelativeRuntime {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory = $true)][string]$DesktopDir,
        [version]$MinimumRuntime = [version]'10.0.0'
    )

    $dotnetRoot = Get-DotNetRoot
    $sharedRoot = Join-Path $dotnetRoot 'shared'
    $core = Find-FrameworkVersion $sharedRoot 'Microsoft.NETCore.App' $MinimumRuntime
    $desktop = Find-FrameworkVersion $sharedRoot 'Microsoft.WindowsDesktop.App' $MinimumRuntime

    $fxrDir = Join-Path $dotnetRoot ("host\fxr\" + $core.Version)
    if (-not (Test-Path -LiteralPath (Join-Path $fxrDir 'hostfxr.dll'))) {
        throw "Missing hostfxr.dll under $fxrDir"
    }

    $runtimeDir = Join-Path $DesktopDir 'runtime'
    $hostDir = Join-Path $runtimeDir ("host\fxr\" + $core.Version)
    $coreDir = Join-Path $runtimeDir ("shared\Microsoft.NETCore.App\" + $core.Version)
    $desktopDir = Join-Path $runtimeDir ("shared\Microsoft.WindowsDesktop.App\" + $desktop.Version)
    foreach ($dir in @($hostDir, $coreDir, $desktopDir)) {
        New-Item -ItemType Directory -Force -Path $dir | Out-Null
    }

    Copy-Item -Path (Join-Path $fxrDir '*') -Destination $hostDir -Recurse -Force
    Copy-Item -Path (Join-Path $core.Path '*') -Destination $coreDir -Recurse -Force
    Copy-Item -Path (Join-Path $desktop.Path '*') -Destination $desktopDir -Recurse -Force
    Get-ChildItem -LiteralPath $desktopDir -Directory | Remove-Item -Recurse -Force

    return [pscustomobject]@{
        DotNetRoot     = $dotnetRoot
        HostFxrVersion = $core.Version
        CoreVersion    = $core.Version
        DesktopVersion = $desktop.Version
    }
}

<#
    WebView2 managed assemblies are resolved by file name in the application directory,
    so the app registers an AssemblyLoadContext resolving handler and the package keeps
    them under Desktop\webview2\. This moves the published assemblies into that folder.
#>
function Move-WebView2Assemblies {
    [CmdletBinding()]
    param([Parameter(Mandatory = $true)][string]$DesktopDir)

    $names = @(
        'Microsoft.Web.WebView2.Core.dll',
        'Microsoft.Web.WebView2.WinForms.dll',
        'Microsoft.Web.WebView2.Wpf.dll'
    )
    $target = Join-Path $DesktopDir 'webview2'
    New-Item -ItemType Directory -Force -Path $target | Out-Null

    $moved = @()
    foreach ($name in $names) {
        $source = Join-Path $DesktopDir $name
        if (Test-Path -LiteralPath $source) {
            Move-Item -LiteralPath $source -Destination (Join-Path $target $name) -Force
            $moved += $name
        }
    }
    return $moved
}
