param(
    [string]$GamePath = "D:\Steam\steamapps\common\Hearts of Iron IV"
)

$ErrorActionPreference = "Stop"

. (Join-Path $PSScriptRoot "file_hash.ps1")

if (Get-Process hoi4 -ErrorAction SilentlyContinue) {
    throw "Close Hearts of Iron IV before removing the probe."
}

$targetVersion = Join-Path $GamePath "version.dll"
$targetProbe = Join-Path $GamePath "plugins\hoi4_real_calendar_probe.dll"
$stateDir = Join-Path $GamePath ".hoirc"
$manifestPath = Join-Path $stateDir "install.json"
$backupVersion = Join-Path $stateDir "version.dll.original"

if (-not (Test-Path -LiteralPath $manifestPath)) {
    throw "No HOIRC installation manifest found at $manifestPath."
}
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json

if (Test-Path -LiteralPath $targetVersion) {
    $currentHash = Get-Sha256Hex $targetVersion
    if ($currentHash -eq $manifest.version_sha256) {
        Remove-Item -LiteralPath $targetVersion -Force
    } else {
        Write-Warning "version.dll changed after installation; preserving it."
    }
}

if (Test-Path -LiteralPath $backupVersion) {
    $backupHash = Get-Sha256Hex $backupVersion
    if ($backupHash -eq $manifest.version_sha256) {
        Remove-Item -LiteralPath $backupVersion -Force
        Write-Host "Removed a redundant backup of the HOIRC proxy."
    } else {
        Copy-Item -LiteralPath $backupVersion -Destination $targetVersion -Force
        Write-Host "Restored the pre-existing version.dll."
    }
}

if (Test-Path -LiteralPath $targetProbe) {
    Remove-Item -LiteralPath $targetProbe -Force
}
Remove-Item -LiteralPath $manifestPath -Force

Write-Host "HOIRC probe removed. Log and backup directory were left in place."
