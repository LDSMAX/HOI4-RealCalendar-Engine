param(
    [string]$GamePath,
    [switch]$Rebuild,
    [switch]$NoLaunch,
    [switch]$CheckOnly
)

$ErrorActionPreference = "Stop"

$probeRoot = $PSScriptRoot
$gamePath = $GamePath
. (Join-Path $probeRoot "file_hash.ps1")
$buildDir = Join-Path $probeRoot "build"
$sourceVersion = Join-Path $buildDir "version.dll"
$sourceProbe = Join-Path $buildDir "hoi4_real_calendar_probe.dll"
$expectedGameHash = "D4584FDAF6593CA08696715C8FB773A87BDE28727C92B6B7F796C9B01AAB16FE"

function Normalize-DirectoryPath([string]$Path) {
    if ([string]::IsNullOrWhiteSpace($Path)) {
        return $null
    }
    return [System.IO.Path]::GetFullPath(
        $Path.Replace('"', "").Replace("/", "\")
    ).TrimEnd('\')
}

function Find-SteamRoot {
    $registryLocations = @(
        "HKCU:\Software\Valve\Steam",
        "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam"
    )

    foreach ($location in $registryLocations) {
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

    $fallback = Join-Path ${env:ProgramFiles(x86)} "Steam"
    if (Test-Path -LiteralPath (Join-Path $fallback "steam.exe")) {
        return $fallback
    }
    return $null
}

function Get-SteamLibraries([string]$SteamRoot) {
    $libraries = New-Object System.Collections.Generic.List[string]
    if (-not $SteamRoot) {
        return $libraries
    }

    $libraries.Add($SteamRoot)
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
            if ($libraryPath) {
                $libraryPath = $libraryPath.Replace("\\", "\")
                if ([System.IO.Path]::IsPathRooted($libraryPath)) {
                    $normalized = Normalize-DirectoryPath $libraryPath
                    if (Test-Path -LiteralPath $normalized -PathType Container) {
                        $libraries.Add($normalized)
                    }
                }
            }
        }
    }

    return $libraries |
        Group-Object { $_.ToLowerInvariant() } |
        ForEach-Object { $_.Group[0] }
}

function Find-Hoi4Path([string]$SteamRoot) {
    if ($gamePath) {
        $explicitRoot = Normalize-DirectoryPath $gamePath
        if (Test-Path -LiteralPath (Join-Path $explicitRoot "hoi4.exe")) {
            return $explicitRoot
        }
        if ((Test-Path -LiteralPath $explicitRoot -PathType Leaf) -and
            ((Split-Path -Leaf $explicitRoot) -ieq "hoi4.exe")) {
            return Split-Path -Parent $explicitRoot
        }
        throw "hoi4.exe was not found under -GamePath '$gamePath'."
    }

    $found = New-Object System.Collections.Generic.List[string]
    foreach ($library in (Get-SteamLibraries $SteamRoot)) {
        $candidate = Join-Path $library "steamapps\common\Hearts of Iron IV"
        $exe = Join-Path $candidate "hoi4.exe"
        if (Test-Path -LiteralPath $exe) {
            $found.Add((Normalize-DirectoryPath $candidate))
        }
    }

    $unique = @(
        $found |
            Group-Object { $_.ToLowerInvariant() } |
            ForEach-Object { $_.Group[0] }
    )
    if ($unique.Count -eq 1) {
        return $unique[0]
    }
    if ($unique.Count -eq 0) {
        throw "Hearts of Iron IV was not found in the detected Steam libraries. Pass -GamePath explicitly."
    }
    throw "Multiple HOI4 installations were found. Pass -GamePath explicitly."
}

function Build-Probe {
    $cmake = Get-Command cmake -ErrorAction SilentlyContinue
    if (-not $cmake) {
        throw "CMake is required because runtime_probe\build is incomplete."
    }

    & $cmake.Source -S $probeRoot -B $buildDir -G Ninja
    if ($LASTEXITCODE -ne 0) {
        throw "CMake configuration failed."
    }
    & $cmake.Source --build $buildDir
    if ($LASTEXITCODE -ne 0) {
        throw "Probe build failed."
    }
}

function File-HashesMatch([string]$Left, [string]$Right) {
    if (-not (Test-Path -LiteralPath $Left) -or
        -not (Test-Path -LiteralPath $Right)) {
        return $false
    }
    return (Get-Sha256Hex $Left) -eq (Get-Sha256Hex $Right)
}

$steamRoot = Find-SteamRoot
$gameRoot = Find-Hoi4Path $steamRoot
$gameExe = Join-Path $gameRoot "hoi4.exe"
$targetVersion = Join-Path $gameRoot "version.dll"
$targetProbe = Join-Path $gameRoot "plugins\hoi4_real_calendar_probe.dll"
$manifestPath = Join-Path $gameRoot ".hoirc\install.json"

$gameHash = Get-Sha256Hex $gameExe
if ($gameHash -ne $expectedGameHash) {
    throw "Unsupported hoi4.exe. Expected the verified build, got SHA-256 $gameHash."
}

if ($CheckOnly) {
    [pscustomobject]@{
        GamePath = $gameRoot
        SteamPath = $steamRoot
        ProbeBuilt = (Test-Path -LiteralPath $sourceVersion) -and
            (Test-Path -LiteralPath $sourceProbe)
        Installed = (File-HashesMatch $sourceVersion $targetVersion) -and
            (File-HashesMatch $sourceProbe $targetProbe) -and
            (Test-Path -LiteralPath $manifestPath)
        GameRunning = [bool](Get-Process hoi4 -ErrorAction SilentlyContinue)
    } | Format-List
    exit 0
}

if (Get-Process hoi4 -ErrorAction SilentlyContinue) {
    throw "Close Hearts of Iron IV before launching through this script."
}

if ($Rebuild -or
    -not (Test-Path -LiteralPath $sourceVersion) -or
    -not (Test-Path -LiteralPath $sourceProbe)) {
    Build-Probe
}

$installed = (File-HashesMatch $sourceVersion $targetVersion) -and
    (File-HashesMatch $sourceProbe $targetProbe) -and
    (Test-Path -LiteralPath $manifestPath)

if (-not $installed) {
    & (Join-Path $probeRoot "install.ps1") -GamePath $gameRoot
}

& (Join-Path $probeRoot "set_leap_mode.ps1") -GamePath $gameRoot -Enable

Write-Host "HOI4 real-calendar hook is ready."
Write-Host "Game: $gameRoot"
Write-Host "Log:  $(Join-Path $gameRoot 'hoi4_real_calendar_probe.log')"

if (-not $NoLaunch) {
    $steamExe = if ($steamRoot) { Join-Path $steamRoot "steam.exe" } else { $null }
    if ($steamExe -and (Test-Path -LiteralPath $steamExe)) {
        Start-Process -FilePath $steamExe -ArgumentList @("-applaunch", "394360")
    } else {
        Start-Process "steam://rungameid/394360"
    }
    Write-Host "Starting Hearts of Iron IV through Steam."
}
