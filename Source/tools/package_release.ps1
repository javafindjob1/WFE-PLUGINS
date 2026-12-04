[CmdletBinding()]
param(
    [string]$Version = '2.3.0',
    [string]$OutputRoot = '',
    [string]$NuGetSource = 'https://api.nuget.org/v3/index.json'
)

$ErrorActionPreference = 'Stop'
$sourceRoot = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceRoot -Parent
if (-not $OutputRoot) {
    $OutputRoot = Join-Path $repoRoot 'release'
}

. (Join-Path $PSScriptRoot 'layout_runtime.ps1')

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$packageName = "War3DeathSettlement-v$Version-$stamp"
$packageDir = Join-Path $OutputRoot $packageName
if (Test-Path -LiteralPath $packageDir) { throw "Package directory already exists: $packageDir" }

function Get-FileSha256WithRetry([string]$Path) {
    for ($attempt = 1; $attempt -le 20; $attempt++) {
        try {
            return (Get-FileHash -LiteralPath $Path -Algorithm SHA256 -ErrorAction Stop).Hash.ToLowerInvariant()
        }
        catch {
            if ($attempt -eq 20) { throw }
            Start-Sleep -Milliseconds 250
        }
    }
}

$desktopDir = Join-Path $packageDir 'Desktop'
$gameDir = Join-Path $packageDir 'Game'
$wfeDir = Join-Path $gameDir 'WFE-Libraries'
New-Item -ItemType Directory -Force -Path $desktopDir, $wfeDir | Out-Null

Write-Host '== build Vue ==' -ForegroundColor Cyan
Push-Location (Join-Path $sourceRoot 'web')
try {
    npm ci
    if ($LASTEXITCODE -ne 0) { throw "npm ci failed ($LASTEXITCODE)" }
    npm run build
    if ($LASTEXITCODE -ne 0) { throw "Vue build failed ($LASTEXITCODE)" }
}
finally {
    Pop-Location
}

Write-Host '== build native UDamageWatcher.dll ==' -ForegroundColor Cyan
& (Join-Path $sourceRoot 'Native\build_hook.ps1')
if (-not (Test-Path -LiteralPath (Join-Path $sourceRoot 'Native\UDamageWatcher.dll'))) {
    throw 'Native build did not produce Native\UDamageWatcher.dll'
}

Write-Host '== publish desktop (framework-dependent, app-relative runtime) ==' -ForegroundColor Cyan
$publishOk = $false
for ($attempt = 1; $attempt -le 3; $attempt++) {
    dotnet publish (Join-Path $sourceRoot 'DesktopHost\War3DeathSettlement.Desktop.csproj') `
        -c Release -r win-x64 --self-contained false `
        -o $desktopDir `
        -p:PublishSingleFile=false `
        -p:AppHostRelativeDotNet=runtime `
        -p:PublishReadyToRun=false `
        -p:UseSharedCompilation=false `
        --nologo `
        --source $NuGetSource
    if ($LASTEXITCODE -eq 0) {
        $publishOk = $true
        break
    }
    if ($attempt -lt 3) {
        Write-Host "Desktop publish retry $($attempt + 1)/3 after temporary file lock..." -ForegroundColor Yellow
        Start-Sleep -Seconds 2
    }
}
if (-not $publishOk) { throw 'Desktop publish failed after 3 attempts' }

Write-Host '== copy app-relative .NET runtime ==' -ForegroundColor Cyan
$runtimeLayout = Add-AppRelativeRuntime -DesktopDir $desktopDir -MinimumRuntime ([version]'10.0.0')
Write-Host ("   runtime: {0}  (desktop {1}, hostfxr {2})" -f $runtimeLayout.CoreVersion,
    $runtimeLayout.DesktopVersion, $runtimeLayout.HostFxrVersion) -ForegroundColor DarkGray

Write-Host '== arrange WebView2 assemblies ==' -ForegroundColor Cyan
$movedWebView2 = Move-WebView2Assemblies -DesktopDir $desktopDir
Write-Host ("   webview2: " + ($movedWebView2 -join ', ')) -ForegroundColor DarkGray

Get-ChildItem -LiteralPath $desktopDir -Filter '*.xml' -File | Remove-Item -Force
Get-ChildItem -LiteralPath $desktopDir -Filter '*.pdb' -File | Remove-Item -Force

# WebView2Loader.dll is registered in deps.json under runtimes\win-x64\native\,
# which the host adds to the native search path; the flat copy is redundant.
$nativeLoader = Join-Path $desktopDir 'runtimes\win-x64\native\WebView2Loader.dll'
$rootLoader = Join-Path $desktopDir 'WebView2Loader.dll'
if ((Test-Path -LiteralPath $nativeLoader) -and (Test-Path -LiteralPath $rootLoader)) {
    Remove-Item -LiteralPath $rootLoader -Force
}

Write-Host '== collect game files ==' -ForegroundColor Cyan
Copy-Item -LiteralPath (Join-Path $sourceRoot 'Native\UDamageWatcher.dll') -Destination $wfeDir -Force

$desktopDocs = @(
    @{ Path = (Join-Path $sourceRoot 'README.md'); Name = 'README.md' },
    @{ Path = (Join-Path $repoRoot 'README.en.md'); Name = 'README.en.md' }
)
foreach ($doc in $desktopDocs) {
    Copy-Item -LiteralPath $doc.Path -Destination (Join-Path $packageDir $doc.Name) -Force
}
Copy-Item -LiteralPath (Join-Path $sourceRoot 'tools\install_release.ps1') -Destination $packageDir -Force
Copy-Item -LiteralPath (Join-Path $sourceRoot 'tools\install_release.cmd') -Destination $packageDir -Force
Copy-Item -LiteralPath (Join-Path $sourceRoot 'tools\release-notes.txt') `
    -Destination (Join-Path $packageDir 'INSTALL.txt') -Force

if (Test-Path -LiteralPath (Join-Path $wfeDir 'dss.html')) {
    throw 'dss.html must not be placed in WFE-Libraries'
}
if (Test-Path -LiteralPath (Join-Path $wfeDir 'dss-assets')) {
    throw 'dss-assets must not be placed in WFE-Libraries'
}
if (Test-Path -LiteralPath (Join-Path $wfeDir 'ddh_core.bin')) {
    throw 'ddh_core.bin must not be included; the injected module is a single UDamageWatcher.dll'
}
if (-not (Test-Path -LiteralPath (Join-Path $wfeDir 'UDamageWatcher.dll'))) {
    throw 'Missing UDamageWatcher.dll in WFE-Libraries'
}
if (Test-Path -LiteralPath (Join-Path $desktopDir 'hook')) {
    throw 'Desktop injection files must not be included'
}
if (Test-Path -LiteralPath (Join-Path $gameDir 'ddh_web')) {
    throw 'Game-side ddh_web must not be included in the desktop-only release'
}

Write-Host '== verify desktop layout ==' -ForegroundColor Cyan
$desktopExe = Join-Path $desktopDir 'War3DeathSettlement.exe'
if (-not (Test-Path -LiteralPath $desktopExe)) { throw "Missing desktop exe: $desktopExe" }
$exeSize = (Get-Item -LiteralPath $desktopExe).Length
if ($exeSize -gt 5MB) {
    throw "Desktop exe is $exeSize bytes; publish is not framework-dependent"
}

$appFiles = @('War3DeathSettlement.dll', 'War3DeathSettlement.deps.json',
    'War3DeathSettlement.runtimeconfig.json')
foreach ($name in $appFiles) {
    if (-not (Test-Path -LiteralPath (Join-Path $desktopDir $name))) {
        throw "Missing desktop file: $name"
    }
}

$packageAssemblies = @('Microsoft.Web.WebView2.Core.dll',
    'Microsoft.Web.WebView2.WinForms.dll', 'Microsoft.Web.WebView2.Wpf.dll')
foreach ($name in $packageAssemblies) {
    if (-not (Test-Path -LiteralPath (Join-Path $desktopDir "webview2\$name"))) {
        throw "Missing WebView2 package assembly under webview2: $name"
    }
    if (Test-Path -LiteralPath (Join-Path $desktopDir $name)) {
        throw "WebView2 package assembly left at desktop root: $name"
    }
}

$loader = Join-Path $desktopDir 'runtimes\win-x64\native\WebView2Loader.dll'
if (-not (Test-Path -LiteralPath $loader)) { throw 'Missing runtimes\win-x64\native\WebView2Loader.dll' }
if (Test-Path -LiteralPath (Join-Path $desktopDir 'WebView2Loader.dll')) {
    throw 'Redundant WebView2Loader.dll at desktop root'
}

$runtimeDir = Join-Path $desktopDir 'runtime'
$fxrCandidates = @(Get-ChildItem -LiteralPath (Join-Path $runtimeDir 'host\fxr') -Directory -ErrorAction SilentlyContinue)
if ($fxrCandidates.Count -eq 0) { throw 'Missing runtime\host\fxr' }
$hostFxr = Join-Path $fxrCandidates[0].FullName 'hostfxr.dll'
if (-not (Test-Path -LiteralPath $hostFxr)) { throw "Missing hostfxr.dll under $($fxrCandidates[0].FullName)" }

$coreDirs = @(Get-ChildItem -LiteralPath (Join-Path $runtimeDir 'shared\Microsoft.NETCore.App') -Directory -ErrorAction SilentlyContinue)
if ($coreDirs.Count -eq 0) { throw 'Missing runtime\shared\Microsoft.NETCore.App' }
if (-not (Test-Path -LiteralPath (Join-Path $coreDirs[0].FullName 'System.Private.CoreLib.dll'))) {
    throw 'Microsoft.NETCore.App runtime is incomplete'
}

$desktopFwDirs = @(Get-ChildItem -LiteralPath (Join-Path $runtimeDir 'shared\Microsoft.WindowsDesktop.App') -Directory -ErrorAction SilentlyContinue)
if ($desktopFwDirs.Count -eq 0) { throw 'Missing runtime\shared\Microsoft.WindowsDesktop.App' }
if (-not (Test-Path -LiteralPath (Join-Path $desktopFwDirs[0].FullName 'System.Windows.Forms.dll'))) {
    throw 'Microsoft.WindowsDesktop.App runtime is incomplete'
}

$depsText = Get-Content -LiteralPath (Join-Path $desktopDir 'War3DeathSettlement.deps.json') -Raw
if ($depsText -match 'runtimepack') {
    throw 'deps.json still lists runtime packs; the desktop build is not framework-dependent'
}
$runtimeConfigText = Get-Content -LiteralPath (Join-Path $desktopDir 'War3DeathSettlement.runtimeconfig.json') -Raw
if ($runtimeConfigText -match 'includedFrameworks') {
    throw 'runtimeconfig.json still describes a self-contained build'
}
if ($runtimeConfigText -notmatch '"frameworks"') {
    throw 'runtimeconfig.json does not request shared frameworks'
}

$strayFramework = @(Get-ChildItem -LiteralPath $desktopDir -Filter 'System.*.dll' -File)
if ($strayFramework.Count -gt 0) {
    throw ("Framework assemblies left at desktop root: " + (($strayFramework | Select-Object -First 3 -ExpandProperty Name) -join ', '))
}

$commit = (git -C $repoRoot rev-parse --short HEAD).Trim()
$builtAt = (Get-Date).ToString('yyyy-MM-dd HH:mm:ss')
$info = @(
    "Product=War3DeathSettlement"
    "Version=$Version"
    "BuildTime=$builtAt"
    "Commit=$commit"
    "Package=$packageName"
    "DesktopLayout=app-relative .NET runtime (runtime\host\fxr, runtime\shared)"
    "WebView2Layout=webview2\"
    "RuntimeVersion=$($runtimeLayout.CoreVersion)"
    "HostFxrVersion=$($runtimeLayout.HostFxrVersion)"
)
[IO.File]::WriteAllLines(
    (Join-Path $packageDir 'BUILD-INFO.txt'),
    $info,
    (New-Object Text.UTF8Encoding($false)))

Write-Host '== hashes ==' -ForegroundColor Cyan
$hashFile = Join-Path $packageDir 'SHA256SUMS.txt'
$hashLines = Get-ChildItem -Path $packageDir -Recurse -File |
    Where-Object { $_.FullName -ne $hashFile } |
    Sort-Object FullName |
    ForEach-Object {
        $relative = $_.FullName.Substring($packageDir.Length + 1).Replace('\', '/')
        $hash = Get-FileSha256WithRetry $_.FullName
        "$hash  $relative"
    }
[IO.File]::WriteAllLines($hashFile, $hashLines, (New-Object Text.UTF8Encoding($false)))

# The release artifact is the package folder itself; no zip archive is produced.
Write-Host ''
Write-Host "PACKAGE_DIR=$packageDir" -ForegroundColor Green
$packageBytes = (Get-ChildItem -Path $packageDir -Recurse -File | Measure-Object Length -Sum).Sum
$sizeMb = [Math]::Round($packageBytes / 1MB, 2)
Write-Host "PACKAGE_SIZE_MB=$sizeMb" -ForegroundColor Green
