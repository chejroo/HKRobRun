# Start pasywnego loggera baseline (S-0a). Uruchamiaj w sesji gry.
# Uzycie: .\baseline-input-logger.ps1 [-Minutes 15] [-OutDir <katalog>]
param(
    [int]$Minutes = 15,
    [string]$OutDir = (Join-Path $env:TEMP 'hk-baseline')
)

$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
$csv = Join-Path $OutDir 'input.csv'
$devMap = Join-Path $OutDir 'devices.txt'
$stopFile = Join-Path $OutDir 'stop.txt'
Remove-Item -LiteralPath $stopFile -Force -ErrorAction SilentlyContinue

Add-Type -Path (Join-Path $PSScriptRoot 'baseline-input-logger.cs')

"logger start: $csv ($Minutes min); stop: $stopFile"
[RnLogger]::Run($csv, $devMap, $stopFile, $Minutes)
"logger stop: $((Get-Content $csv | Measure-Object -Line).Lines) wierszy"
'--- urzadzenia'
Get-Content $devMap
