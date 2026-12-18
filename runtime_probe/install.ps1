param(
    [string]$GamePath = "D:\Steam\steamapps\common\Hearts of Iron IV",
    [switch]$Force
)

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $root "file_hash.ps1")
$sourceVersion = Join-Path $root "build\version.dll"
$sourceProbe = Join-Path $root "build\hoi4_real_calendar_probe.dll"
$gameExe = Join-Path $GamePath "hoi4.exe"

foreach ($path in @($gameExe, $sourceVersion, $sourceProbe)) {
    if (-not (Test-Path -LiteralPath $path)) {
        throw "Required file not found: $path"
    }
}

if (Get-Process hoi4 -ErrorAction SilentlyContinue) {
    throw "Close Hearts of Iron IV before installing the probe."
}

$expectedGameHash = "D4584FDAF6593CA08696715C8FB773A87BDE28727C92B6B7F796C9B01AAB16FE"
$gameHash = Get-Sha256Hex $gameExe
if ($gameHash -ne $expectedGameHash) {
    throw "Unsupported hoi4.exe. Expected $expectedGameHash, got $gameHash."
}

$plugins = Join-Path $GamePath "plugins"
$stateDir = Join-Path $GamePath ".hoirc"
$targetVersion = Join-Path $GamePath "version.dll"
$targetProbe = Join-Path $plugins "hoi4_real_calendar_probe.dll"
$backupVersion = Join-Path $stateDir "version.dll.original"

New-Item -ItemType Directory -Path $plugins -Force | Out-Null
New-Item -ItemType Directory -Path $stateDir -Force | Out-Null

if ((Test-Path -LiteralPath $targetVersion) -and
    -not (Test-Path -LiteralPath $backupVersion)) {
    $targetHash = Get-Sha256Hex $targetVersion
    $sourceHash = Get-Sha256Hex $sourceVersion
    if ($targetHash -ne $sourceHash -and -not $Force) {
        throw "An unrelated version.dll already exists. Back it up and rerun with -Force."
    }
    if ($targetHash -ne $sourceHash) {
        Copy-Item -LiteralPath $targetVersion -Destination $backupVersion
    }
}

Copy-Item -LiteralPath $sourceVersion -Destination $targetVersion -Force
Copy-Item -LiteralPath $sourceProbe -Destination $targetProbe -Force

$manifest = [ordered]@{
    installed_at = (Get-Date).ToString("o")
    game_path = (Resolve-Path -LiteralPath $GamePath).Path
    game_sha256 = $gameHash
    version_sha256 = Get-Sha256Hex $targetVersion
    probe_sha256 = Get-Sha256Hex $targetProbe
    had_existing_version = Test-Path -LiteralPath $backupVersion
}
$manifest | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $stateDir "install.json") -Encoding UTF8

Write-Host "Installed read-only probe:"
Write-Host "  $targetVersion"
Write-Host "  $targetProbe"
Write-Host "Log: $(Join-Path $GamePath 'hoi4_real_calendar_probe.log')"
