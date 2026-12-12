param(
    [string]$LogPath = "D:\Steam\steamapps\common\Hearts of Iron IV\hoi4_real_calendar_probe.log"
)

$ErrorActionPreference = "Stop"
if (-not (Test-Path -LiteralPath $LogPath)) {
    throw "Probe log not found: $LogPath"
}

$samples = @()
$hookInstalled = $false
$loadFailures = @()
$reportedSequenceViolations = 0

foreach ($line in Get-Content -LiteralPath $LogPath) {
    if ($line -match "hourly_hook_installed") {
        $hookInstalled = $true
    }
    if ($line -match "(unsupported_build|hook_signature_resolution_failed|hook_installation_failed|experimental_leap_failed|inactive_host)") {
        $loadFailures += $line
    }
    if ($line -match "sequence_violation") {
        ++$reportedSequenceViolations
    }
    if ($line -match "sample=(?<sample>\d+).*raw_hours=(?<raw>-?\d+) hour=(?<hour>\d+) fixed=(?<year>-?\d+)-(?<month>\d+)-(?<day>\d+) cache=(?<cache_year>\d+)-(?<cache_month>\d+)-(?<cache_day>\d+) doy0=(?<doy>\d+) month_len=(?<month_len>\d+) cache_match=(?<cache_match>\d+)(?: leap_cache_match=(?<leap_match>\d+))? valid=(?<valid>\d+)") {
        $samples += [pscustomobject]@{
            Sample = [int]$matches["sample"]
            RawHours = [long]$matches["raw"]
            Hour = [int]$matches["hour"]
            Year = [int]$matches["year"]
            Month = [int]$matches["month"]
            Day = [int]$matches["day"]
            CacheYear = [int]$matches["cache_year"]
            CacheMonth = [int]$matches["cache_month"]
            CacheDay = [int]$matches["cache_day"]
            CacheMatch = [int]$matches["cache_match"]
            LeapMatch = if ($matches.ContainsKey("leap_match") -and $matches["leap_match"]) { [int]$matches["leap_match"] } else { $null }
            Valid = [int]$matches["valid"]
            Raw = $line
        }
        if ($samples[-1].LeapMatch -eq 1) {
            $samples[-1] | Add-Member -NotePropertyName EffectiveYear -NotePropertyValue $samples[-1].CacheYear
            $samples[-1] | Add-Member -NotePropertyName EffectiveMonth -NotePropertyValue $samples[-1].CacheMonth
            $samples[-1] | Add-Member -NotePropertyName EffectiveDay -NotePropertyValue $samples[-1].CacheDay
        } else {
            $samples[-1] | Add-Member -NotePropertyName EffectiveYear -NotePropertyValue $samples[-1].Year
            $samples[-1] | Add-Member -NotePropertyName EffectiveMonth -NotePropertyValue $samples[-1].Month
            $samples[-1] | Add-Member -NotePropertyName EffectiveDay -NotePropertyValue $samples[-1].Day
        }
    }
}

Write-Host "Hook installed: $hookInstalled"
Write-Host "Parsed samples: $($samples.Count)"

if ($loadFailures.Count -gt 0) {
    Write-Host "Load/signature failures:"
    $loadFailures | ForEach-Object { Write-Host "  $_" }
}

if ($samples.Count -eq 0) {
    Write-Host "No CHourlyTick samples yet. Start or load a campaign and unpause the game."
    exit 2
}

$cacheFailures = @($samples | Where-Object {
    $_.CacheMatch -ne 1 -and $_.LeapMatch -ne 1
})
$invalidSamples = @($samples | Where-Object { $_.Valid -ne 1 })
$rawDiscontinuities = @()
$dayRollovers = @()
for ($i = 1; $i -lt $samples.Count; $i++) {
    $a = $samples[$i - 1]
    $b = $samples[$i]
    # The probe intentionally logs only the first 64 samples and then one
    # sample per simulated day. Missing sample numbers are not discontinuities.
    if ($b.Sample -ne $a.Sample + 1) {
        continue
    }
    if ($b.RawHours -ne $a.RawHours + 1) {
        $rawDiscontinuities += "sample $($b.Sample): $($a.RawHours) -> $($b.RawHours)"
    }
    if ($a.Hour -eq 23 -and $b.Hour -eq 0 -and
        ($a.EffectiveYear -ne $b.EffectiveYear -or
         $a.EffectiveMonth -ne $b.EffectiveMonth -or
         $a.EffectiveDay -ne $b.EffectiveDay)) {
        $dayRollovers += "$($a.EffectiveYear)-$('{0:D2}' -f $a.EffectiveMonth)-$('{0:D2}' -f $a.EffectiveDay) 23 -> $($b.EffectiveYear)-$('{0:D2}' -f $b.EffectiveMonth)-$('{0:D2}' -f $b.EffectiveDay) 00"
    }
}

$crossedFebEnd = $false
$sawLeapDay = $false
for ($i = 1; $i -lt $samples.Count; $i++) {
    $a = $samples[$i - 1]
    $b = $samples[$i]
    if ($b.Sample -ne $a.Sample + 1) {
        continue
    }
    if ($a.Month -eq 2 -and $a.Day -eq 28 -and
        $b.Month -eq 3 -and $b.Day -eq 1) {
        $crossedFebEnd = $true
    }
}
$sawLeapDay = @($samples | Where-Object {
    $_.EffectiveMonth -eq 2 -and $_.EffectiveDay -eq 29
}).Count -gt 0

Write-Host "Date range: $($samples[0].EffectiveYear)-$('{0:D2}' -f $samples[0].EffectiveMonth)-$('{0:D2}' -f $samples[0].EffectiveDay) to $($samples[-1].EffectiveYear)-$('{0:D2}' -f $samples[-1].EffectiveMonth)-$('{0:D2}' -f $samples[-1].EffectiveDay)"
Write-Host "Calendar-cache mismatches: $($cacheFailures.Count)"
Write-Host "Invalid cache shapes: $($invalidSamples.Count)"
Write-Host "Reported sequence violations: $reportedSequenceViolations"
Write-Host "Raw-hour discontinuities: $($rawDiscontinuities.Count)"
Write-Host "Day rollovers observed: $($dayRollovers.Count)"
$dayRollovers | ForEach-Object { Write-Host "  $_" }
Write-Host "Observed February 28 -> March 1: $crossedFebEnd"
Write-Host "Observed February 29: $sawLeapDay"

if ($cacheFailures.Count -gt 0 -or $invalidSamples.Count -gt 0 -or
    $reportedSequenceViolations -gt 0 -or
    $rawDiscontinuities.Count -gt 0 -or $dayRollovers.Count -eq 0) {
    Write-Host "Result: structural verification FAILED or incomplete. Do not enable writes."
    exit 1
}

Write-Host "Result: calendar structure and continuous hourly progression VERIFIED."
if ($crossedFebEnd -and -not $sawLeapDay) {
    Write-Host "Fixed-calendar behavior confirmed; leap-day implementation is still required."
} elseif ($sawLeapDay) {
    Write-Host "Leap-calendar behavior confirmed: February 29 was present for a full hourly sequence."
} else {
    Write-Host "Cross February separately to confirm February 28 or 29 behavior."
}
