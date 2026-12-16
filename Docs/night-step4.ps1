# Night check B. One player dies: the other stays in the level, no game-over, no new save.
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
  $lines | Select-String -Pattern "COOP-DBG|! coop|\* coop |FATAL|game_over|Failed to start" |
    Select-Object -Last 40 | ForEach-Object { Say $_.Line }
}
function Stop-Games { cmd /c "taskkill /F /IM AnomalyDX11AVX.exe >nul 2>&1" }
function Snap-Saves([string]$gameRoot) {
  $dir = Join-Path $gameRoot "appdata\savedgames"
  $map = @{}
  if (-not (Test-Path -LiteralPath $dir)) { return $map }
  Get-ChildItem -LiteralPath $dir -File | ForEach-Object { $map[$_.Name] = "$($_.Length)|$($_.LastWriteTimeUtc.Ticks)" }
  return $map
}
function Diff-Saves($before, $after) {
  $changes = @()
  foreach ($name in $after.Keys) {
    if (-not $before.ContainsKey($name)) { $changes += "new $name" }
    elseif ($before[$name] -ne $after[$name]) { $changes += "changed $name" }
  }
  return $changes
}

Stop-Games
Start-Sleep -Seconds 2
$sg = Join-Path $hostRoot "appdata\savedgames"
if (-not (Test-Path -LiteralPath (Join-Path $sg "night.scop"))) {
  Copy-Item -LiteralPath (Join-Path $sg "coop - quicksave_6.scop") -Destination (Join-Path $sg "night.scop") -Force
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
if (-not (Wait-New $hostLog "\[COOP-DBG\] exec g_always_active" 15 $from)) { Say "FAIL always active"; Stop-Games; exit 1 }
$from = LineCount $hostLog
Send-Cmd $hostRoot "start server(night/single/alife/load)"
if (-not (Wait-New $hostLog "\[COOP-DBG\] exec start server" 20 $from)) { Say "FAIL command file"; Stop-Games; exit 1 }
$where = $null
for ($i = 0; $i -lt 45; $i++) {
  Start-Sleep -Seconds 4
  Send-Cmd $hostRoot "coop_dbg where"
  $where = Wait-New $hostLog "\[COOP-DBG\] where level=\S+ at=" 6 $from
  if ($where) { break }
}
if (-not $where) { Say "FAIL host never entered a level"; Stop-Games; exit 1 }
Say "HOST $where"
$from = LineCount $hostLog
Send-Cmd $hostRoot "g_god 1"
if (-not (Wait-New $hostLog "\[COOP-DBG\] exec g_god" 15 $from)) { Say "FAIL god"; Stop-Games; exit 1 }
$from = LineCount $hostLog
Send-Cmd $hostRoot "host"
if (-not (Wait-New $hostLog "listening on port 5447" 30 $from)) { Say "FAIL not listening"; Stop-Games; exit 1 }
$quietFrom = Get-Date
$lastLines = LineCount $hostLog
$quietDeadline = (Get-Date).AddMinutes(12)
while ((Get-Date) -lt $quietDeadline) {
  Start-Sleep -Seconds 5
  $nowLines = LineCount $hostLog
  if ($nowLines -eq $lastLines) { if (((Get-Date) - $quietFrom).TotalSeconds -ge 20) { break } }
  else { $lastLines = $nowLines; $quietFrom = Get-Date }
}
Say ("host log quiet lines=" + $lastLines)

Say "start client Game copy"
$procs += Start-Process -FilePath (Join-Path $clientRoot "bin\AnomalyDX11AVX.exe") -WorkingDirectory (Join-Path $clientRoot "bin") -PassThru
$clientLog = LogPath $clientRoot
if (-not (Wait-New $clientLog "Starting Main Loop" 180 0)) { Dump $clientLog "client boot"; Stop-Games; exit 1 }
Start-Sleep -Seconds 2
$from = LineCount $clientLog
Send-Cmd $clientRoot "g_always_active 1"
if (-not (Wait-New $clientLog "\[COOP-DBG\] exec g_always_active" 15 $from)) { Say "FAIL client active"; Stop-Games; exit 1 }
Send-Cmd $clientRoot "join 127.0.0.1"
$hostFrom = LineCount $hostLog
$welcome = Wait-New $hostLog "coop welcome player=" 600 $hostFrom
if (-not $welcome) { Say "FAIL client join"; Dump $hostLog "join"; Stop-Games; exit 1 }
Say $welcome
$from = LineCount $clientLog
Send-Cmd $clientRoot "coop_dbg where"
$clientWhere = Wait-New $clientLog "\[COOP-DBG\] where level=\S+ at=" 180 $from
if (-not $clientWhere) { Say "FAIL client where"; Stop-Games; exit 1 }
Say "CLIENT $clientWhere"

$beforeHost = Snap-Saves $hostRoot
$beforeClient = Snap-Saves $clientRoot
$from = LineCount $clientLog
$hostFrom = LineCount $hostLog
Send-Cmd $clientRoot "g_god 0"
if (-not (Wait-New $clientLog "\[COOP-DBG\] exec g_god" 15 $from)) { Say "FAIL god off"; Stop-Games; exit 1 }
$from = LineCount $clientLog
Send-Cmd $clientRoot "coop_dbg die"
$local = Wait-New $clientLog "\* coop local player died" 20 $from
# FlushLog rewrites the host file, so a line index taken before the death can sit past the new file.
$remote = Wait-New $hostLog "\* coop player died" 20 0
Say "LOCAL $local"
Say "REMOTE $remote"
Start-Sleep -Seconds 3
$from = LineCount $hostLog
Send-Cmd $hostRoot "coop_dbg where"
$survivor = Wait-New $hostLog "\[COOP-DBG\] where level=\S+ at=.* alive=1" 20 $from
Say "SURVIVOR $survivor"
$from = LineCount $clientLog
Send-Cmd $clientRoot "coop_dbg where"
$deadWhere = Wait-New $clientLog "\[COOP-DBG\] where level=\S+" 20 $from
Say "DEAD $deadWhere"
$gameOver = (Wait-New $clientLog "game_over" 3 0)
if ($gameOver) { Say "GAME_OVER $gameOver" }
$hostChanges = @(Diff-Saves $beforeHost (Snap-Saves $hostRoot))
$clientChanges = @(Diff-Saves $beforeClient (Snap-Saves $clientRoot))
Say ("HOST_SAVES " + ($(if ($hostChanges.Count) { $hostChanges -join ", " } else { "none" })))
Say ("CLIENT_SAVES " + ($(if ($clientChanges.Count) { $clientChanges -join ", " } else { "none" })))
$deadLevel = $deadWhere -match "alive=0" -and $deadWhere -match "level=\S+"
$ok = $local -and $remote -and $survivor -and $deadLevel -and -not $gameOver -and $hostChanges.Count -eq 0 -and $clientChanges.Count -eq 0
Stop-Games
if ($ok) { Say "PASS death continues, no game over, no new save"; exit 0 }
Say "FAIL death local=$([bool]$local) remote=$([bool]$remote) survivor=$([bool]$survivor) deadLevel=$deadLevel gameOver=$([bool]$gameOver) hostSaves=$($hostChanges.Count) clientSaves=$($clientChanges.Count)"
Dump $clientLog "death client"
Dump $hostLog "death host"
Stop-Games
exit 1
