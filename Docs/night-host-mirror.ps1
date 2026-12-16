# Host follows the client onto a map the client already owns. The session host stays the session host.
$ErrorActionPreference = "Continue"
$root = "E:\utor dwnlds\Anomaly"
$hostRoot = Join-Path $root "Game"
$clientRoot = Join-Path $root "Game copy"
$procs = @()

function LogPath([string]$gameRoot) { Join-Path $gameRoot "appdata\logs\xray_barrington.log" }
function Say([string]$text) { Write-Host $text }
function Send-Cmd([string]$gameRoot, [string]$text) {
  $dir = Join-Path $gameRoot "appdata"
  New-Item -ItemType Directory -Force -Path $dir | Out-Null
  $path = Join-Path $dir "coop_cmd.txt"
  [System.IO.File]::WriteAllText($path, ($text + "`n"), [System.Text.Encoding]::ASCII)
  Say ("cmd " + (Split-Path $gameRoot -Leaf) + ": " + $text)
}
function Read-Log([string]$log) {
  if (-not (Test-Path -LiteralPath $log)) { return @() }
  try {
    $fs = [System.IO.File]::Open($log, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
    $sr = New-Object System.IO.StreamReader($fs)
    $text = $sr.ReadToEnd()
    $sr.Close()
    if (-not $text) { return @() }
    return @($text -split "`r?`n")
  } catch { return @() }
}
function LineCount([string]$log) { return @(Read-Log $log).Count }
function Wait-New([string]$log, [string]$pat, [int]$sec, [int]$from) {
  $deadline = (Get-Date).AddSeconds($sec)
  while ((Get-Date) -lt $deadline) {
    $lines = @(Read-Log $log)
    if ($lines.Count -gt $from) {
      $hit = $lines[$from..($lines.Count - 1)] | Select-String -Pattern $pat | Select-Object -Last 1
      if ($hit) { return [string]$hit.Line }
    }
    Start-Sleep -Seconds 2
  }
  return $null
}
function Dump([string]$log, [string]$title) {
  Say "---- $title ----"
  $lines = @(Read-Log $log)
  if ($lines.Count -eq 0) { Say "missing $log"; return }
  $lines | Select-String -Pattern "COOP-DBG|! coop|\* coop |FATAL|Failed to start|Cannot find saved|Can't start" |
    Select-Object -Last 50 | ForEach-Object { Say $_.Line }
}
function Stop-Games {
  cmd /c "taskkill /F /IM AnomalyDX11AVX.exe >nul 2>&1"
}

Stop-Games
Start-Sleep -Seconds 2
$sg = Join-Path $hostRoot "appdata\savedgames"
if (-not (Test-Path -LiteralPath (Join-Path $sg "night.scop"))) {
  Copy-Item -LiteralPath (Join-Path $sg "coop - quicksave_6.scop") -Destination (Join-Path $sg "night.scop") -Force
}
$stamp = Get-Date -Format "HHmmss"
foreach ($g in @($hostRoot, $clientRoot)) {
  $log = LogPath $g
  if (Test-Path -LiteralPath $log) { Move-Item -LiteralPath $log -Destination "$log.$stamp" -Force }
  foreach ($stale in @("coop_cmd.txt", "coop_cmd.txt.read")) {
    $cmd = Join-Path $g "appdata\$stale"
    if (Test-Path -LiteralPath $cmd) { Remove-Item -LiteralPath $cmd -Force }
  }
}

Say "start host"
$procs += Start-Process -FilePath (Join-Path $hostRoot "bin\AnomalyDX11AVX.exe") -WorkingDirectory (Join-Path $hostRoot "bin") -PassThru
$hostLog = LogPath $hostRoot
if (-not (Wait-New $hostLog "Starting Main Loop" 180 0)) { Dump $hostLog "host boot"; Stop-Games; exit 1 }
Start-Sleep -Seconds 2
$from = LineCount $hostLog
Send-Cmd $hostRoot "g_always_active 1"
if (-not (Wait-New $hostLog "\[COOP-DBG\] exec g_always_active" 15 $from)) { Say "FAIL always active"; Dump $hostLog "active"; Stop-Games; exit 1 }
$from = LineCount $hostLog
Send-Cmd $hostRoot "start server(night/single/alife/load)"
if (-not (Wait-New $hostLog "\[COOP-DBG\] exec start server" 20 $from)) { Say "FAIL command file"; Dump $hostLog "host cmd"; Stop-Games; exit 1 }
$where = $null
for ($i = 0; $i -lt 45; $i++) {
  Start-Sleep -Seconds 4
  Send-Cmd $hostRoot "coop_dbg where"
  $where = Wait-New $hostLog "\[COOP-DBG\] where level=\S+ at=" 6 $from
  if ($where) { break }
  $bad = Wait-New $hostLog "Failed to start server|Cannot find saved|Can't start game|FATAL ERROR" 1 $from
  if ($bad) { Say "FAIL load: $bad"; Dump $hostLog "host load"; Stop-Games; exit 1 }
}
if (-not $where) { Say "FAIL host never entered a level"; Dump $hostLog "host load"; Stop-Games; exit 1 }
Say "HOST $where"
$from = LineCount $hostLog
Send-Cmd $hostRoot "g_god 1"
if (-not (Wait-New $hostLog "\[COOP-DBG\] exec g_god" 15 $from)) { Say "FAIL god"; Stop-Games; exit 1 }
$from = LineCount $hostLog
Send-Cmd $hostRoot "host"
if (-not (Wait-New $hostLog "listening on port 5447" 30 $from)) { Say "FAIL not listening"; Dump $hostLog "listen"; Stop-Games; exit 1 }
$quietFrom = Get-Date
$lastLines = LineCount $hostLog
$quietDeadline = (Get-Date).AddMinutes(12)
while ((Get-Date) -lt $quietDeadline) {
  Start-Sleep -Seconds 5
  $nowLines = LineCount $hostLog
  if ($nowLines -eq $lastLines) {
    if (((Get-Date) - $quietFrom).TotalSeconds -ge 20) { break }
  } else {
    $lastLines = $nowLines
    $quietFrom = Get-Date
  }
}
Say ("host log quiet lines=" + $lastLines)

Say "start client"
$procs += Start-Process -FilePath (Join-Path $clientRoot "bin\AnomalyDX11AVX.exe") -WorkingDirectory (Join-Path $clientRoot "bin") -PassThru
$clientLog = LogPath $clientRoot
if (-not (Wait-New $clientLog "Starting Main Loop" 180 0)) { Dump $clientLog "client boot"; Stop-Games; exit 1 }
Start-Sleep -Seconds 2
$activeFrom = LineCount $clientLog
Send-Cmd $clientRoot "g_always_active 1"
if (-not (Wait-New $clientLog "\[COOP-DBG\] exec g_always_active" 15 $activeFrom)) { Dump $clientLog "client active"; Stop-Games; exit 1 }
$hostFrom = LineCount $hostLog
$accept = 'run_string local i=1; while true do local n,v=debug.getupvalue(ui_coop_character_create.show,i); if not n then break end; if n=="dialog" and v then local f=v[string.char(79,110,83,116,97,114,116,71,97,109,101)]; if f then f(v) end end; i=i+1 end'
$accepted = $false
$welcome = $null
for ($try = 1; $try -le 8 -and -not $welcome; $try++) {
  $joinFrom = LineCount $clientLog
  Send-Cmd $clientRoot "join 127.0.0.1"
  $deadline = (Get-Date).AddSeconds(40)
  while ((Get-Date) -lt $deadline -and -not $welcome) {
    if (-not $accepted -and (Wait-New $clientLog "waiting for character offer" 1 0)) {
      Send-Cmd $clientRoot $accept
      $accepted = $true
      Say "character accepted"
    }
    $welcome = Wait-New $hostLog "coop welcome player=" 2 $hostFrom
    if ($welcome) { break }
    $refused = Wait-New $clientLog "connect failed" 1 $joinFrom
    if ($refused) { Say "join refused, retry $try"; break }
  }
}
if (-not $welcome) { Say "FAIL client join"; Dump $hostLog "host join"; Dump $clientLog "client join"; Stop-Games; exit 1 }
Say $welcome
$clientWhere = $null
$from = LineCount $clientLog
for ($i = 0; $i -lt 40; $i++) {
  if (-not $accepted) {
    $offer = Wait-New $clientLog "waiting for character offer" 1 0
    if ($offer) { Send-Cmd $clientRoot $accept; $accepted = $true; Say "character accepted" }
  }
  Send-Cmd $clientRoot "coop_dbg where"
  $clientWhere = Wait-New $clientLog "\[COOP-DBG\] where level=\S+ at=" 6 $from
  if ($clientWhere) { break }
}
Say "CLIENT $clientWhere"
if (-not $clientWhere) { Dump $clientLog "client where"; Stop-Games; exit 1 }
$from = LineCount $clientLog
Send-Cmd $clientRoot "g_god 1"
Say ("GOD " + (Wait-New $clientLog "\[COOP-DBG\] exec g_god" 15 $from))

$from = LineCount $clientLog
Send-Cmd $clientRoot "coop_dbg go k00_marsh"
$fired = Wait-New $clientLog "\[COOP-DBG\] travel fire" 20 $from
Say "FIRE $fired"
if (-not $fired -or $fired -match "missed") { Dump $clientLog "travel"; Stop-Games; exit 1 }
$loaded = Wait-New $clientLog "\* coop travel loaded level=k00_marsh" 360 $from
Say "CLIENT LOADED $loaded"
if (-not $loaded) { Dump $clientLog "marsh"; Dump $hostLog "host marsh"; Stop-Games; exit 1 }
$from = LineCount $clientLog
Send-Cmd $clientRoot "g_god 1"
Wait-New $clientLog "\[COOP-DBG\] exec g_god" 15 $from | Out-Null

$hostFrom = LineCount $hostLog
Send-Cmd $hostRoot "coop_dbg go k00_marsh"
$enter = Wait-New $hostLog "\* coop host mirror enter level=k00_marsh" 30 $hostFrom
Say "ENTER $enter"
if (-not $enter) { Say "FAIL host did not start the mirror entry"; Dump $hostLog "enter"; Stop-Games; exit 1 }
$arrived = Wait-New $hostLog "\* coop host mirror loaded level=k00_marsh" 600 $hostFrom
Say "ARRIVED $arrived"
if (-not $arrived) { Say "FAIL host did not arrive"; Dump $hostLog "arrive"; Dump $clientLog "arrive client"; Stop-Games; exit 1 }

$closed = Wait-New $hostLog "session closed|level unloaded" 4 0
if ($closed) { Say "FAIL session died: $closed"; Dump $hostLog "closed"; Stop-Games; exit 1 }
$from = LineCount $hostLog
Send-Cmd $hostRoot "coop_dbg where"
$hostThere = Wait-New $hostLog "\[COOP-DBG\] where level=k00_marsh" 30 $from
Say "HOST THERE $hostThere"
$from = LineCount $clientLog
Send-Cmd $clientRoot "coop_dbg where"
$clientThere = Wait-New $clientLog "\[COOP-DBG\] where level=k00_marsh" 30 $from
Say "CLIENT THERE $clientThere"
$from = LineCount $hostLog
Send-Cmd $hostRoot "status"
$status = Wait-New $hostLog "\* coop status .*session_host=1 .*level=k00_marsh" 20 $from
Say "STATUS $status"
$rebind = Wait-New $hostLog "\* coop replica rebound" 30 0
Say "REBIND $rebind"
if ($hostThere -and $clientThere -and $status -and $rebind) {
  Say "PASS host is on the client's map and still the session host"
  Stop-Games
  exit 0
}
Say "FAIL where or status or rebind"
Dump $hostLog "final host"
Dump $clientLog "final client"
Stop-Games
exit 1
