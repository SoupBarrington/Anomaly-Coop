# Night check C. coop_reload: unsaved kill rolls back, a save stays, no save stays in the level.
$ErrorActionPreference = "Continue"
$root = "E:\utor dwnlds\Anomaly"
$hostRoot = Join-Path $root "Game"
$clientRoot = Join-Path $root "Game copy"
$clientFallback = Join-Path $root "Game copy 2"
$hold = Join-Path $root "Backups\2026-12-16-night-saves-hold"
$moved = @()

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
  $lines | Select-String -Pattern "COOP-DBG|! coop|\* coop |FATAL|game_over|for single-mode|cannot make saved|Failed to start" |
    Select-Object -Last 50 | ForEach-Object { Say $_.Line }
}
function Stop-Games { cmd /c "taskkill /F /IM AnomalyDX11AVX.exe >nul 2>&1" }
function Hide-CoopSaves {
  $dir = Join-Path $hostRoot "appdata\savedgames"
  New-Item -ItemType Directory -Force -Path $hold | Out-Null
  Get-ChildItem -LiteralPath $dir -File -Filter "coop*.scop" | ForEach-Object {
    $dest = Join-Path $hold $_.Name
    if (Test-Path -LiteralPath $dest) { throw "hold already has $($_.Name)" }
    Move-Item -LiteralPath $_.FullName -Destination $dest
    $script:moved += $_.Name
    Say ("held " + $_.Name)
  }
  $last = Join-Path $hostRoot "appdata\coop_last.txt"
  if (Test-Path -LiteralPath $last) {
    $dest = Join-Path $hold "coop_last.txt"
    if (Test-Path -LiteralPath $dest) { throw "hold already has coop_last.txt" }
    Move-Item -LiteralPath $last -Destination $dest
    $script:moved += "coop_last.txt"
    Say "held coop_last.txt"
  }
}
function Restore-CoopSaves {
  $testLast = Join-Path $hostRoot "appdata\coop_last.txt"
  if ((Test-Path -LiteralPath $testLast) -and ($script:moved -contains "coop_last.txt")) {
    Move-Item -LiteralPath $testLast -Destination (Join-Path $hold "coop_last.night.txt") -Force
    Say "kept the night coop_last.txt beside the originals"
  }
  foreach ($name in $script:moved) {
    $destDir = if ($name -eq "coop_last.txt") { Join-Path $hostRoot "appdata" } else { Join-Path $hostRoot "appdata\savedgames" }
    $src = Join-Path $hold $name
    $dest = Join-Path $destDir $name
    if (Test-Path -LiteralPath $src) {
      if (Test-Path -LiteralPath $dest) { Say ("left held " + $name + " because the live file is back") }
      else { Move-Item -LiteralPath $src -Destination $dest; Say ("restored " + $name) }
    }
  }
}
function Fail([string]$why) {
  Say ("FAIL " + $why)
  Dump (LogPath $hostRoot) "host"
  Dump (LogPath $clientRoot) "client"
  throw $why
}
function Wait-Count([string]$log, [string]$pat, [int]$sec, [int]$need) {
  $deadline = (Get-Date).AddSeconds($sec)
  while ((Get-Date) -lt $deadline) {
    $hits = @(Read-Log $log | Select-String -Pattern $pat)
    if ($hits.Count -ge $need) { return [string]$hits[-1].Line }
    Start-Sleep -Seconds 2
  }
  return $null
}

$accept = 'run_string local i=1; while true do local n,v=debug.getupvalue(ui_coop_character_create.show,i); if not n then break end; if n=="dialog" and v then local f=v[string.char(79,110,83,116,97,114,116,71,97,109,101)]; if f then f(v) end end; i=i+1 end'

$script:ok = $false
try {
  Stop-Games
  Start-Sleep -Seconds 2
  Hide-CoopSaves
  $sg = Join-Path $hostRoot "appdata\savedgames"
  if (-not (Test-Path -LiteralPath (Join-Path $sg "night.scop"))) { Fail "night.scop missing" }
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
  Start-Process -FilePath (Join-Path $hostRoot "bin\AnomalyDX11AVX.exe") -WorkingDirectory (Join-Path $hostRoot "bin") | Out-Null
  $hostLog = LogPath $hostRoot
  if (-not (Wait-New $hostLog "Starting Main Loop" 180 0)) { Fail "host boot" }
  Start-Sleep -Seconds 2
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "g_always_active 1"
  if (-not (Wait-New $hostLog "\[COOP-DBG\] exec g_always_active" 15 $from)) { Fail "always active" }
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "start server(night/single/alife/load)"
  if (-not (Wait-New $hostLog "\[COOP-DBG\] exec start server" 20 $from)) { Fail "command file" }
  $where = $null
  for ($i = 0; $i -lt 45; $i++) {
    Start-Sleep -Seconds 4
    Send-Cmd $hostRoot "coop_dbg where"
    $where = Wait-New $hostLog "\[COOP-DBG\] where level=\S+ at=" 6 $from
    if ($where) { break }
  }
  if (-not $where) { Fail "host never entered a level" }
  Say "HOST $where"
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "g_god 1"
  if (-not (Wait-New $hostLog "\[COOP-DBG\] exec g_god" 15 $from)) { Fail "god" }
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "host"
  if (-not (Wait-New $hostLog "listening on port 5447" 30 $from)) { Fail "not listening" }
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
  Start-Process -FilePath (Join-Path $clientRoot "bin\AnomalyDX11AVX.exe") -WorkingDirectory (Join-Path $clientRoot "bin") | Out-Null
  $clientLog = LogPath $clientRoot
  if (-not (Wait-New $clientLog "Starting Main Loop" 180 0)) { Fail "client boot" }
  Start-Sleep -Seconds 2
  $from = LineCount $clientLog
  Send-Cmd $clientRoot "g_always_active 1"
  if (-not (Wait-New $clientLog "\[COOP-DBG\] exec g_always_active" 15 $from)) { Fail "client active" }
  Send-Cmd $clientRoot "join 127.0.0.1"
  $hostFrom = LineCount $hostLog
  $deadline = (Get-Date).AddSeconds(600)
  $welcome = $null
  $accepted = $false
  while ((Get-Date) -lt $deadline) {
    Start-Sleep -Seconds 2
    if (-not $accepted) {
      $offer = @(Read-Log $clientLog) | Select-String -Pattern "waiting for character offer" | Select-Object -Last 1
      if ($offer) {
        Start-Sleep -Seconds 2
        Send-Cmd $clientRoot $accept
        $accepted = $true
      }
    }
    $lines = @(Read-Log $hostLog)
    if ($lines.Count -gt $hostFrom) {
      $hit = $lines[$hostFrom..($lines.Count - 1)] | Select-String -Pattern "coop welcome player=" | Select-Object -Last 1
      if ($hit) { $welcome = [string]$hit.Line; break }
    }
  }
  if (-not $welcome) { Fail "client join" }
  Say $welcome
  $from = LineCount $clientLog
  Send-Cmd $clientRoot "coop_dbg where"
  $clientWhere = Wait-New $clientLog "\[COOP-DBG\] where level=\S+ at=" 180 $from
  if (-not $clientWhere) { Fail "client where" }
  Say "CLIENT $clientWhere"

  Say "scenario c: no coop save"
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "coop_reload"
  $none = Wait-New $hostLog "! coop reload: no coop save" 20 $from
  if (-not $none) { Fail "scenario c missing the no-save line" }
  Say $none
  Start-Sleep -Seconds 3
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "coop_dbg where"
  $hostStay = Wait-New $hostLog "\[COOP-DBG\] where level=\S+ at=.* alive=1" 20 $from
  $from = LineCount $clientLog
  Send-Cmd $clientRoot "coop_dbg where"
  $clientStay = Wait-New $clientLog "\[COOP-DBG\] where level=\S+ at=.* alive=1" 20 $from
  Say "C_HOST $hostStay"
  Say "C_CLIENT $clientStay"
  $menu = @(Read-Log $hostLog) + @(Read-Log $clientLog) | Select-String -Pattern "level unloaded, session closed|session close" | Select-Object -Last 1
  if ($menu) { Say $menu.Line; Fail "scenario c closed the session" }
  if (-not $hostStay -or -not $clientStay) { Fail "scenario c left a player" }
  Say "PASS c both stayed in the level"

  [System.IO.File]::WriteAllText((Join-Path $hostRoot "appdata\coop_last.txt"), "night", [System.Text.Encoding]::ASCII)
  Say "scenario a: kill, do not save, die, reload night"
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "coop_dbg kill"
  $kill = Wait-New $hostLog "\[COOP-DBG\] kill id=\d+" 20 $from
  if (-not $kill) { Fail "scenario a kill" }
  Say $kill
  $id = [regex]::Match($kill, "id=(\d+)").Groups[1].Value
  $from = LineCount $clientLog
  Send-Cmd $clientRoot "g_god 0"
  if (-not (Wait-New $clientLog "\[COOP-DBG\] exec g_god" 15 $from)) { Fail "god off" }
  $from = LineCount $clientLog
  Send-Cmd $clientRoot "coop_dbg die"
  $local = Wait-Count $clientLog "coop local player died" 20 1
  $remote = Wait-Count $hostLog "coop player died" 20 1
  if (-not $local -or -not $remote) { Fail "scenario a death local=$([bool]$local) remote=$([bool]$remote)" }
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "coop_reload"
  $loaded = Wait-Count $hostLog "\* coop reload loaded level=" 180 1
  if (-not $loaded) { Fail "scenario a host reload" }
  Say $loaded
  $mirror = Wait-Count $clientLog "\* coop mirror loaded level=" 600 1
  if (-not $mirror) { Fail "scenario a client mirror" }
  Say $mirror
  Send-Cmd $hostRoot "coop_dbg corpse $id"
  $alive = Wait-Count $hostLog "\[COOP-DBG\] corpse id=$id .*server_alive=1" 30 1
  Say "A_CORPSE $alive"
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "coop_dbg where"
  $hostBack = Wait-New $hostLog "\[COOP-DBG\] where level=\S+ at=.* alive=1" 30 $from
  $from = LineCount $clientLog
  Send-Cmd $clientRoot "coop_dbg where"
  $clientBack = Wait-New $clientLog "\[COOP-DBG\] where level=\S+ at=.* alive=1" 40 $from
  Say "A_HOST $hostBack"
  Say "A_CLIENT $clientBack"
  if (-not $alive -or -not $hostBack -or -not $clientBack) { Fail "scenario a rollback" }
  Say "PASS a unsaved kill is alive after reload"

  Say "scenario b: kill, save, die, reload"
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "g_god 1"
  if (-not (Wait-New $hostLog "\[COOP-DBG\] exec g_god" 15 $from)) { Fail "god after reload" }
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "coop_dbg kill"
  $killB = Wait-New $hostLog "\[COOP-DBG\] kill id=\d+" 20 $from
  if (-not $killB) { Fail "scenario b kill" }
  Say $killB
  $idB = [regex]::Match($killB, "id=(\d+)").Groups[1].Value
  Start-Sleep -Seconds 2
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "save nightb"
  $noted = Wait-New $hostLog "\* coop save noted nightb" 30 $from
  if (-not $noted) { Fail "scenario b save note" }
  Say $noted
  $nightb = Join-Path $sg "nightb.scop"
  $seen = $false
  for ($i = 0; $i -lt 20; $i++) {
    if (Test-Path -LiteralPath $nightb) { $seen = $true; break }
    Start-Sleep -Seconds 1
  }
  if (-not $seen) { Fail "scenario b nightb.scop missing" }
  $from = LineCount $clientLog
  Send-Cmd $clientRoot "coop_dbg die"
  $localB = Wait-Count $clientLog "coop local player died" 20 2
  $remoteB = Wait-Count $hostLog "coop player died" 20 2
  if (-not $localB -or -not $remoteB) { Fail "scenario b death" }
  $from = LineCount $hostLog
  Send-Cmd $hostRoot "coop_reload"
  $loadedB = Wait-Count $hostLog "\* coop reload loaded level=" 180 2
  if (-not $loadedB) { Fail "scenario b host reload" }
  Say $loadedB
  $mirrorB = Wait-Count $clientLog "\* coop mirror loaded level=" 600 2
  if (-not $mirrorB) { Fail "scenario b client mirror" }
  Say $mirrorB
  Send-Cmd $hostRoot "coop_dbg corpse $idB"
  $dead = Wait-Count $hostLog "\[COOP-DBG\] corpse id=$idB .*server_alive=0" 30 1
  Say "B_CORPSE $dead"
  if (-not $dead) { Fail "scenario b corpse still alive" }
  Say "PASS b saved kill stays dead"
  Say "PASS c no save stays in the level"
  Say "PASS a unsaved kill rolled back"
  $script:ok = $true
} catch {
  Say ("STOP " + $_.Exception.Message)
} finally {
  Stop-Games
  Restore-CoopSaves
}
if ($script:ok) { exit 0 }
exit 1
