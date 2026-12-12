param(
    [string]$GamePath
)

$ErrorActionPreference = "Stop"
$probeRoot = $PSScriptRoot

function Normalize-DirectoryPath([string]$Path) {
    if ([string]::IsNullOrWhiteSpace($Path)) {
        return $null
    }
    return [System.IO.Path]::GetFullPath(
        $Path.Replace('"', "").Replace("/", "\")
    ).TrimEnd('\')
}

function Find-SteamRoot {
    $locations = @(
        "HKCU:\Software\Valve\Steam",
        "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam"
    )
    foreach ($location in $locations) {
        if (-not (Test-Path -LiteralPath $location)) {
            continue
        }
        $entry = Get-ItemProperty -LiteralPath $location
        foreach ($candidate in @($entry.SteamPath, $entry.InstallPath)) {
            if ([string]::IsNullOrWhiteSpace($candidate)) {
                continue
            }
            $root = Normalize-DirectoryPath $candidate
            if (Test-Path -LiteralPath (Join-Path $root "steam.exe")) {
                return $root
            }
        }
        if (-not [string]::IsNullOrWhiteSpace($entry.SteamExe)) {
            $root = Split-Path -Parent (Normalize-DirectoryPath $entry.SteamExe)
            if (Test-Path -LiteralPath (Join-Path $root "steam.exe")) {
                return $root
            }
        }
    }
    return $null
}

function Get-SteamLibraries([string]$SteamRoot) {
    $libraries = New-Object System.Collections.Generic.List[string]
    if ($SteamRoot) {
        $libraries.Add($SteamRoot)
    }
    if (-not $SteamRoot) {
        return $libraries
    }

    $vdfFiles = @(
        (Join-Path $SteamRoot "steamapps\libraryfolders.vdf"),
        (Join-Path $SteamRoot "config\libraryfolders.vdf")
    )
    foreach ($vdf in $vdfFiles) {
        if (-not (Test-Path -LiteralPath $vdf)) {
            continue
        }
        foreach ($line in Get-Content -LiteralPath $vdf) {
            $libraryPath = $null
            if ($line -match '"path"\s+"([^"]+)"') {
                $libraryPath = $Matches[1]
            } elseif ($line -match '^\s*"\d+"\s+"([^"]+)"') {
                $libraryPath = $Matches[1]
            }
            if (-not $libraryPath) {
                continue
            }
            $libraryPath = $libraryPath.Replace("\\", "\")
            if (-not [System.IO.Path]::IsPathRooted($libraryPath)) {
                continue
            }
            $normalized = Normalize-DirectoryPath $libraryPath
            if (Test-Path -LiteralPath $normalized -PathType Container) {
                $libraries.Add($normalized)
            }
        }
    }

    return $libraries |
        Group-Object { $_.ToLowerInvariant() } |
        ForEach-Object { $_.Group[0] }
}

function Find-Hoi4Path {
    if ($GamePath) {
        $root = Normalize-DirectoryPath $GamePath
        if (Test-Path -LiteralPath (Join-Path $root "hoi4.exe")) {
            return $root
        }
        throw "hoi4.exe was not found under -GamePath '$GamePath'."
    }

    $steamRoot = Find-SteamRoot
    $found = @(
        Get-SteamLibraries $steamRoot |
            ForEach-Object {
                $candidate = Join-Path $_ "steamapps\common\Hearts of Iron IV"
                if (Test-Path -LiteralPath (Join-Path $candidate "hoi4.exe")) {
                    Normalize-DirectoryPath $candidate
                }
            } |
            Group-Object { $_.ToLowerInvariant() } |
            ForEach-Object { $_.Group[0] }
    )

    if ($found.Count -eq 1) {
        return $found[0]
    }
    if ($found.Count -eq 0) {
        throw "Hearts of Iron IV was not found. Pass -GamePath explicitly."
    }
    throw "Multiple HOI4 installations were found. Pass -GamePath explicitly."
}

$root = Find-Hoi4Path
if (Get-Process hoi4 -ErrorAction SilentlyContinue) {
    throw "Close Hearts of Iron IV before switching to vanilla."
}

$manifest = Join-Path $root ".hoirc\install.json"
$versionDll = Join-Path $root "version.dll"
$probeDll = Join-Path $root "plugins\hoi4_real_calendar_probe.dll"
$leapFlag = Join-Path $root "hoirc_enable_leap.flag"
$pausedScanFlag = Join-Path $root "hoirc_enable_paused_scan.flag"
$alreadyVanilla = $false

if (Test-Path -LiteralPath $manifest) {
    & (Join-Path $probeRoot "uninstall.ps1") -GamePath $root
} elseif (-not (Test-Path -LiteralPath $versionDll) -and
          -not (Test-Path -LiteralPath $probeDll)) {
    $alreadyVanilla = $true
} else {
    throw "HOIRC files exist, but .hoirc\install.json is missing. Open the game folder and inspect version.dll manually."
}

if (Test-Path -LiteralPath $leapFlag) {
    Remove-Item -LiteralPath $leapFlag -Force
}
if (Test-Path -LiteralPath $pausedScanFlag) {
    Remove-Item -LiteralPath $pausedScanFlag -Force
}

$proxyStillPresent = Test-Path -LiteralPath $versionDll
$probeStillPresent = Test-Path -LiteralPath $probeDll
if ($proxyStillPresent -or $probeStillPresent) {
    throw "Switching to vanilla was incomplete. Check version.dll and plugins\hoi4_real_calendar_probe.dll."
}

if ($alreadyVanilla) {
    Write-Host "HOI4 is already using the vanilla game."
} else {
    Write-Host "HOI4 is now using the vanilla game."
}
Write-Host "Launch Hearts of Iron IV from Steam normally."
