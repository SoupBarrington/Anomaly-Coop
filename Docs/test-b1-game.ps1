param([string[]]$Case)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$cases = [ordered]@{
    cash = @('--cash')
    arrival = @('--arriving-items')
    mutant_squad = @('--dynamic-squad', '--offmap-squad', '--mutant-squad', '--depart-squad')
    stalker_squad = @('--dynamic-squad', '--offmap-squad', '--depart-squad')
    busy_join = @('--busy-join')
    storage = @('--box-lifecycle', '--box-switch', '--offline-stock')
    earned_shot = @('--earned-shot', '--converted')
    gear_trade = @('--gear-trade')
    host_gear = @('--gear-host')
    pickup_race = @()
    harvesting = @('--harvest')
    ground_gear = @('--world-gear', '--ground-motion', '--ground-switch')
    solo = @('--solo-regression')
    corpse_view = @('--corpse-view')
}
if (!$Case) { $Case = @($cases.Keys) }
foreach ($name in $Case) {
    if (!$cases.Contains($name)) { throw "Unknown B1 game case $name" }
}
$image = Join-Path $root 'Game/bin/AnomalyDX11AVX.exe'
$clientImage = Join-Path $root 'Game copy/bin/AnomalyDX11AVX.exe'
$hash = (Get-FileHash -LiteralPath $image).Hash
if ($hash -ne (Get-FileHash -LiteralPath $clientImage).Hash) { throw 'Host and client builds differ' }
$previousProtocol = $env:B1_GAME_PROTOCOL
$protocol = $previousProtocol
if (!$protocol) {
    $source = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/coop_session.cpp') -Raw
    $protocol = [regex]::Match($source,'\bCOOP_PROTO\s*=\s*(\d+)\s*;').Groups[1].Value
}
$output = Join-Path $root ('.graphify-build/b1-acceptance-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
[void](New-Item -ItemType Directory -Path $output)
$summary = Join-Path $output 'results.txt'
"Executable SHA256 $hash" | Set-Content -LiteralPath $summary
Write-Output $output
$failed = 0
foreach ($name in $Case) {
    foreach ($game in 'Game','Game copy') {
        if (Test-Path -LiteralPath (Join-Path $root "$game/b1gameapp")) { throw "Occupied test profile in $game" }
    }
    $flags = $cases[$name]
    $started = Get-Date
    $log = Join-Path $output "$name.txt"
    try {
        $env:B1_GAME_PROTOCOL = $protocol
        python -B (Join-Path $PSScriptRoot 'tests/b1-game-pickup.py') @flags *> $log
        $code = $LASTEXITCODE
    } finally {
        $env:B1_GAME_PROTOCOL = $previousProtocol
    }
    $seconds = [int]((Get-Date) - $started).TotalSeconds
    "$name exit=$code seconds=$seconds" | Tee-Object -FilePath $summary -Append
    if ($code) { $failed++ }
}
if ($failed) { exit 1 }
