# Night check A. Host loads night.scop, client joins, travel is the same gate touch the game uses.
$ErrorActionPreference = "Continue"
$root = "E:\utor dwnlds\Anomaly"
$hostRoot = Join-Path $root "Game"
$clientRoot = Join-Path $root "Game copy"
$clientFallback = Join-Path $root "Game copy 2"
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
    Select-Object -Last 40 | ForEach-Object { Say $_.Line }
}
function Stop-Games {
  cmd /c "taskkill /F /IM AnomalyDX11AVX.exe >nul 2>&1"
}

Stop-Games
Start-Sleep -Seconds 2
$sg = Join-Path $hostRoot "appdata\savedgames"
if (-not (Test-Path -LiteralPath (Join-Path $sg "night.scop"))) {
  Copy-Item -LiteralPath (Join-Path $sg "coop - quicksave_6.scop") -Destination (Join-Path $sg "night.scop") -Force
  if (Test-Path -LiteralPath (Join-Path $sg "coop - quicksave_6.scoc")) {
    Copy-Item -LiteralPath (Join-Path $sg "coop - quicksave_6.scoc") -Destination (Join-Path $sg "night.scoc") -Force
  }
}
$stamp = Get-Date -Format "HHmmss"
foreach ($g in @($hostRoot, $clientRoot, $clientFallback)) {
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
if (-not (Wait-New $hostLog "\[COOP-DBG\] exec g_always_active" 15 $from)) { Say "FAIL always active was not applied"; Dump $hostLog "active"; Stop-Games; exit 1 }
$from = LineCount $hostLog
Send-Cmd $hostRoot "start server(night/single/alife/load)"
$exec = Wait-New $hostLog "\[COOP-DBG\] exec start server" 20 $from
if (-not $exec) { Say "FAIL command file was not read"; Dump $hostLog "host cmd"; Stop-Games; exit 1 }
Say $exec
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
$god = Wait-New $hostLog "\[COOP-DBG\] exec g_god" 15 $from
if (-not $god) { Say "FAIL god mode was not applied"; Dump $hostLog "god"; Stop-Games; exit 1 }
Say $god
$from = LineCount $hostLog
Send-Cmd $hostRoot "g_always_active 1"
if (-not (Wait-New $hostLog "\[COOP-DBG\] exec g_always_active" 15 $from)) { Say "FAIL always active dropped after load"; Stop-Games; exit 1 }
$from = LineCount $hostLog
Send-Cmd $hostRoot "host"
$listen = Wait-New $hostLog "listening on port 5447" 30 $from
if (-not $listen) { Say "FAIL not listening"; Dump $hostLog "host listen"; Stop-Games; exit 1 }
Say $listen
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

function Join-Client([string]$gameRoot) {
  Say ("start client " + (Split-Path $gameRoot -Leaf))
  $script:procs += Start-Process -FilePath (Join-Path $gameRoot "bin\AnomalyDX11AVX.exe") -WorkingDirectory (Join-Path $gameRoot "bin") -PassThru
  $log = LogPath $gameRoot
  if (-not (Wait-New $log "Starting Main Loop" 180 0)) { Dump $log "client boot"; return $false }
  Start-Sleep -Seconds 2
  $activeFrom = LineCount $log
  Send-Cmd $gameRoot "g_always_active 1"
  if (-not (Wait-New $log "\[COOP-DBG\] exec g_always_active" 15 $activeFrom)) { Dump $log "client active"; return $false }
  Send-Cmd $gameRoot "join 127.0.0.1"
  $hostFrom = LineCount $hostLog
  $welcome = Wait-New $hostLog "coop welcome player=" 600 $hostFrom
  if ($welcome) { Say $welcome; return $true }
  Dump $hostLog "host join"
  Dump $log "client join"
  return $false
}

if (-not (Join-Client $clientRoot)) {
  Stop-Games
  Say "FAIL client join"
  exit 1
}
$clientLog = LogPath $clientRoot
$from = LineCount $clientLog
Send-Cmd $clientRoot "coop_dbg where"
$clientWhere = Wait-New $clientLog "\[COOP-DBG\] where level=\S+ at=" 180 $from
Say "CLIENT $clientWhere"
if (-not $clientWhere) { Dump $clientLog "client where"; Stop-Games; exit 1 }
$from = LineCount $clientLog
Send-Cmd $clientRoot "g_god 1"
Say ("GOD " + (Wait-New $clientLog "\[COOP-DBG\] exec g_god" 15 $from))

$from = LineCount $clientLog
Send-Cmd $clientRoot "coop_dbg go k00_marsh"
$fired = Wait-New $clientLog "\[COOP-DBG\] travel fire" 20 $from
Say "FIRE $fired"
if ($fired -match "missed") { Dump $clientLog "travel"; Stop-Games; exit 1 }
$loaded = Wait-New $clientLog "\* coop travel loaded level=k00_marsh" 360 $from
Say "LOADED $loaded"
if (-not $loaded) { Dump $clientLog "marsh"; Dump $hostLog "host marsh"; Stop-Games; exit 1 }
$from = LineCount $clientLog
Send-Cmd $clientRoot "g_god 1"
Say ("GOD " + (Wait-New $clientLog "\[COOP-DBG\] exec g_god" 15 $from))

$from = LineCount $clientLog
$hostFrom = LineCount $hostLog
Send-Cmd $clientRoot "coop_dbg kill"
$sent = Wait-New $clientLog "\* coop map death sent" 30 $from
$id = $null
if ($sent -match "id=(\d+)") { $id = $Matches[1] }
# The host rewrites the whole log every second, so a line index taken before the kill can sit past the rewritten file.
$applied = $null
if ($id) { $applied = Wait-New $hostLog ("\* coop map death applied id=" + $id + " ") 60 0 }
Say "SENT $sent"
Say "APPLIED $applied"
if (-not $sent -or -not $applied) { Dump $clientLog "kill"; Dump $hostLog "kill host"; Stop-Games; exit 1 }
$sentAt = $null
$appliedAt = $null
if ($sent -match "at=\([^)]*\)") { $sentAt = $Matches[0] }
if ($applied -match "at=\([^)]*\)") { $appliedAt = $Matches[0] }
Say "POSE sent=$sentAt applied=$appliedAt id=$id"

$from = LineCount $clientLog
Send-Cmd $clientRoot "coop_dbg go l01_escape"
$back = Wait-New $clientLog "\* coop mirror loaded level=l01_escape" 360 $from
Say "BACK $back"
if (-not $back) { Dump $clientLog "return"; Dump $hostLog "return host"; Stop-Games; exit 1 }

$from = LineCount $clientLog
Send-Cmd $clientRoot "coop_dbg go k00_marsh"
$again = Wait-New $clientLog "\* coop travel loaded level=k00_marsh" 360 $from
Say "AGAIN $again"
if (-not $again) { Dump $clientLog "reentry"; Dump $hostLog "reentry host"; Stop-Games; exit 1 }

$from = LineCount $clientLog
Send-Cmd $clientRoot "coop_dbg corpse $id"
$corpse = Wait-New $clientLog "\[COOP-DBG\] corpse id=$id" 20 $from
Say "CORPSE $corpse"
$runtime = Wait-New $clientLog "\[COOP-DBG\] corpse runtime_at=" 5 $from
Say "RUNTIME $runtime"
if ($corpse -match "server_at=\([^)]*\)") { Say ("SERVER_AT " + $Matches[0]) }
function Read-At([string]$text, [string]$key) {
  if ($text -match ($key + '=\(([-\d.]+),([-\d.]+),([-\d.]+)\)')) {
    return @([double]$Matches[1], [double]$Matches[2], [double]$Matches[3])
  }
  return $null
}
$appliedPos = Read-At $applied "at"
$serverPos = Read-At $corpse "server_at"
$dist = 999.0
if ($appliedPos -and $serverPos) {
  $dx = $appliedPos[0] - $serverPos[0]
  $dy = $appliedPos[1] - $serverPos[1]
  $dz = $appliedPos[2] - $serverPos[2]
  $dist = [math]::Sqrt($dx * $dx + $dy * $dy + $dz * $dz)
}
Say ("POSE_DIST " + [math]::Round($dist, 2))
# A ragdoll settles on the ground within a step of the shot. Exact centimeters are not the corpse.
$same = $dist -le 2.0
$dead = $corpse -match "server_alive=0" -and $corpse -match "runtime=1" -and $corpse -match "runtime_alive=0"
if ($same -and $dead) { Say "PASS corpse at the kill point and present as a dead body" }
else { Say "FAIL pose_match=$same dead_body=$dead"; Dump $clientLog "corpse"; exit 1 }
Say "DONE"
