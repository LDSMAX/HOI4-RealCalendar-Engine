param(
    [string]$GamePath = "D:\Steam\steamapps\common\Hearts of Iron IV",
    [switch]$Disable,
    [switch]$Enable
)

$ErrorActionPreference = "Stop"
if ($Enable -eq $Disable) {
    throw "Specify exactly one of -Enable or -Disable."
}
if (-not (Test-Path -LiteralPath (Join-Path $GamePath "hoi4.exe"))) {
    throw "hoi4.exe not found under $GamePath."
}

$flag = Join-Path $GamePath "hoirc_enable_leap.flag"
if ($Enable) {
    Set-Content -LiteralPath $flag -Value "experimental-calendar-v1" -Encoding ASCII
    Write-Host "Experimental leap-calendar mode enabled for the next game launch."
} else {
    Remove-Item -LiteralPath $flag -Force -ErrorAction SilentlyContinue
    Write-Host "Experimental leap-calendar mode disabled."
}
