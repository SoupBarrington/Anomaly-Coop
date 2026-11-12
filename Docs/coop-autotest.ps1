# Autonomous coop suite. Host: menu -> coop_host (loads coop.scop) -> suite.
# Clients: menu -> coop_join 127.0.0.1 -> suite via -coop_autotest after welcome.
$ErrorActionPreference = "Continue"

$roots = @{
  host    = "E:\utor dwnlds\Anomaly\Game"
  client  = "E:\utor dwnlds\Anomaly\Game copy"
  client2 = "E:\utor dwnlds\Anomaly\Game copy 2"
}

function Stop-Anomaly {
  cmd /c "taskkill /F /IM AnomalyDX11AVX.exe >nul 2>&1"
  Start-Sleep -Seconds 3
}

function Send-Keys([int]$ProcessId) {
  Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class CoopWin2 {
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
  [DllImport("user32.dll")] public static extern void keybd_event(byte bVk, byte bScan, uint dwFlags, UIntPtr dwExtraInfo);
  public const int SW_RESTORE = 9;
  public const uint KEYEVENTF_KEYUP = 0x0002;
}
"@ -ErrorAction SilentlyContinue
  $p = Get-Process -Id $ProcessId -ErrorAction SilentlyContinue
  if (-not $p) { return }
  if ($p.MainWindowHandle -ne [IntPtr]::Zero) {
    [CoopWin2]::ShowWindow($p.MainWindowHandle, 9) | Out-Null
    [CoopWin2]::SetForegroundWindow($p.MainWindowHandle) | Out-Null
  }
  foreach ($vk in 0x20, 0x0D, 0x1B) {
    [CoopWin2]::keybd_event([byte]$vk, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 40
    [CoopWin2]::keybd_event([byte]$vk, 0, 0x0002, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 40
  }
}

function LogPath([string]$root) { Join-Path $root "appdata\logs\xray_barrington.log" }
function Cmd([string]$root, [string]$text) {
  $dir = Join-Path $root "appdata"
  New-Item -ItemType Directory -Path $dir -Force | Out-Null
  Set-Content (Join-Path $dir "coop_cmd.txt") -Value $text -Encoding ASCII
  Write-Output "cmd -> $($root | Split-Path -Leaf): $text"
}

function Wait-Pat([string]$log, [string]$pat, [int]$sec) {
  $deadline = (Get-Date).AddSeconds($sec)
  while ((Get-Date) -lt $deadline) {
    if ((Test-Path $log) -and (Select-String -Path $log -Pattern $pat -Quiet)) { return $true }
    Start-Sleep -Seconds 2
  }
  return $false
}

Write-Output "=== coop autotest $(Get-Date -Format o) ==="
Stop-Anomaly

# Healthy host save: prefer marked "coop - session"; keep legacy coop.scop too
$sg = Join-Path $roots.host "appdata\savedgames"
$src = Join-Path $sg "player - autosave.scop"
if (Test-Path -LiteralPath $src) {
  foreach ($name in @("coop", "coop - session")) {
    Copy-Item -LiteralPath $src -Destination (Join-Path $sg "$name.scop") -Force
    $scoc = Join-Path $sg "player - autosave.scoc"
    if (Test-Path -LiteralPath $scoc) {
      Copy-Item -LiteralPath $scoc -Destination (Join-Path $sg "$name.scoc") -Force
    }
  }
  Write-Output "refreshed coop.scop + 'coop - session.scop' from player - autosave"
}
# Seed places so all three known player files skip character-create on join.
$placeLines = @()
$spawn = "l01_escape 454 34075 -216.0 -20.5 -148.0 0.000 -1.5 -0.000"
foreach ($key in @("host","client","client2")) {
  $pf = Join-Path $roots[$key] "appdata\coop_player.txt"
  if (-not (Test-Path $pf)) { continue }
  $id = ((Get-Content $pf -Raw) -replace "[^0-9a-fA-F]","").Substring(0, [Math]::Min(32, ((Get-Content $pf -Raw) -replace "[^0-9a-fA-F]","").Length))
  if ($id.Length -eq 32) {
    $placeLines += "$id $spawn"
  }
}
if ($placeLines.Count -gt 0) {
  $text = ($placeLines -join "`n") + "`n"
  foreach ($name in @("coop", "coop - session")) {
    Set-Content -LiteralPath (Join-Path $sg "$name.places") -Value $text -Encoding ASCII -NoNewline
    # Strip COOP trailer so sidecar .places wins over stale embedded places.
    $scopPath = Join-Path $sg "$name.scop"
    if (Test-Path -LiteralPath $scopPath) {
      $bytes = [System.IO.File]::ReadAllBytes($scopPath)
      if ($bytes.Length -ge 12) {
        $magic = [BitConverter]::ToUInt32($bytes, $bytes.Length - 8)
        $tail = [BitConverter]::ToUInt32($bytes, $bytes.Length - 4)
        if ($magic -eq 0x504F4F43 -and $tail -ge 12 -and $tail -le $bytes.Length) {
          # 'COOP' little-endian = 0x504F4F43
          $trimmed = New-Object byte[] ($bytes.Length - $tail)
          [Array]::Copy($bytes, 0, $trimmed, 0, $trimmed.Length)
          [System.IO.File]::WriteAllBytes($scopPath, $trimmed)
          Write-Output "stripped COOP trailer from $name.scop ($tail bytes)"
        }
      }
    }
  }
  Write-Output "seeded places for $($placeLines.Count) players"
}
# Host loads whatever coop_last.txt names. A previous travel save left tempsave,
# whose places still said Garbage, so the joiner left Cordon before the suite.
Set-Content -LiteralPath (Join-Path $roots.host "appdata\coop_last.txt") -Value "coop - session" -Encoding ASCII -NoNewline

foreach ($r in $roots.Values) {
  $log = LogPath $r
  if (Test-Path $log) { Move-Item $log "$log.bak_$(Get-Date -Format HHmmss)" -Force }
}

$procs = @{}
$hostBin = Join-Path $roots.host "bin"
Write-Output "start host menu..."
$procs.host = Start-Process -FilePath (Join-Path $hostBin "AnomalyDX11AVX.exe") -WorkingDirectory $hostBin -PassThru -ArgumentList "-noprefetch -coop_autotest"
$hostLog = LogPath $roots.host

if (-not (Wait-Pat $hostLog "Starting Main Loop" 120)) {
  Write-Output "FAIL: host main loop"
  Stop-Anomaly; exit 1
}
Write-Output "host main loop OK"
Start-Sleep -Seconds 5
for ($i=0; $i -lt 5; $i++) { Send-Keys $procs.host.Id; Start-Sleep -Milliseconds 300 }

# coop_host from menu loads coop.scop then listens
Cmd $roots.host "coop_host"
$listenDeadline = (Get-Date).AddSeconds(180)
$listening = $false
while ((Get-Date) -lt $listenDeadline) {
  Send-Keys $procs.host.Id
  if (-not (Get-Process -Id $procs.host.Id -ErrorAction SilentlyContinue)) {
    Write-Output "FAIL: host died during coop_host"
    if (Test-Path $hostLog) { Get-Content $hostLog -Tail 40 }
    Stop-Anomaly; exit 1
  }
  if ((Test-Path $hostLog) -and (Select-String -Path $hostLog -Pattern "listening on port 5447" -Quiet)) {
    $listening = $true
    break
  }
  if ((Test-Path $hostLog) -and (Select-String -Path $hostLog -Pattern "^FATAL ERROR" -Quiet)) {
    Write-Output "FAIL: host FATAL during load"
    Select-String -Path $hostLog -Pattern "FATAL|stack trace|Expression" | Select-Object -Last 15 | ForEach-Object { $_.Line }
    Stop-Anomaly; exit 1
  }
  Start-Sleep -Seconds 2
}
if (-not $listening) {
  Write-Output "FAIL: not listening"
  Select-String -Path $hostLog -Pattern "coop:|FATAL|cmd file" | Select-Object -Last 30 | ForEach-Object { $_.Line }
  Stop-Anomaly; exit 1
}
Write-Output "host listening OK"
for ($i=0; $i -lt 10; $i++) { Send-Keys $procs.host.Id; Start-Sleep -Milliseconds 300 }

# Clients from menu
foreach ($name in @("client","client2")) {
  $root = $roots[$name]
  $bin = Join-Path $root "bin"
  Write-Output "start $name..."
  $mapb = if ($name -eq "client") { " -coop_test_mapb" } else { "" }
  $procs[$name] = Start-Process -FilePath (Join-Path $bin "AnomalyDX11AVX.exe") -WorkingDirectory $bin -PassThru -ArgumentList "-noprefetch -coop_autotest$mapb"
  if (-not (Wait-Pat (LogPath $root) "Starting Main Loop" 90)) {
    Write-Output "WARN: $name main loop slow/missing"
  }
  Start-Sleep -Seconds 4
  for ($i=0; $i -lt 8; $i++) { Send-Keys $procs[$name].Id; Start-Sleep -Milliseconds 300 }
  Cmd $root "coop_join 127.0.0.1"
  $joined = $false
  for ($i=0; $i -lt 60; $i++) {
    Send-Keys $procs[$name].Id
    $clog = LogPath $root
    if (-not (Get-Process -Id $procs[$name].Id -ErrorAction SilentlyContinue)) {
      Write-Output "FAIL: $name died during join"
      if (Test-Path $clog) { Get-Content $clog -Tail 35 }
      break
    }
    if ((Test-Path $clog) -and (Select-String -Path $clog -Pattern "mirror on|authority on|client_in_world|remote actor|welcomed|character create" -Quiet)) {
      $joined = $true
      break
    }
    Start-Sleep -Seconds 2
  }
  Write-Output "$name joined_marker=$joined"
}

Write-Output "waiting for coop_test DONE on all roles (up to 22 min)..."
$deadline = (Get-Date).AddMinutes(22)
$hostDone = $false
$clientDone = $false
$client2Done = $false
while ((Get-Date) -lt $deadline) {
  foreach ($k in $procs.Keys) {
    if ($procs[$k] -and (Get-Process -Id $procs[$k].Id -ErrorAction SilentlyContinue)) {
      Send-Keys $procs[$k].Id
    }
  }
  $hostDone = (Test-Path $hostLog) -and (Select-String -Path $hostLog -Pattern "coop_test: DONE" -Quiet)
  $c1log = LogPath $roots.client
  $c2log = LogPath $roots.client2
  $clientDone = (Test-Path $c1log) -and (Select-String -Path $c1log -Pattern "coop_test: DONE" -Quiet)
  $client2Done = (Test-Path $c2log) -and (Select-String -Path $c2log -Pattern "coop_test: DONE" -Quiet)
  if ($hostDone -and $clientDone -and $client2Done) {
    Write-Output "all suites done"
    break
  }
  if (-not (Get-Process -Id $procs.host.Id -ErrorAction SilentlyContinue)) {
    Write-Output "FAIL: host exited early"
    break
  }
  Start-Sleep -Seconds 4
}
Write-Output "done flags host=$hostDone client=$clientDone client2=$client2Done"
# Give late FlushLog a moment
Start-Sleep -Seconds 2

Write-Output "`n=== RESULTS ==="
$summary = @()
foreach ($name in @("host","client","client2")) {
  $log = LogPath $roots[$name]
  Write-Output "--- $name ---"
  if (-not (Test-Path $log)) { Write-Output "NO LOG"; $summary += "$name NO_LOG"; continue }
  $pass = @(Select-String -Path $log -Pattern "coop_test: PASS").Count
  $fail = @(Select-String -Path $log -Pattern "coop_test: FAIL").Count
  $fatal = Select-String -Path $log -Pattern "^FATAL ERROR|lua_pcall_failed" -Quiet
  Write-Output "PASS=$pass FAIL=$fail FATAL=$fatal"
  Select-String -Path $log -Pattern "coop_test:|listening on|mirror on|authority on|surge |cmd file|! coop:" |
    ForEach-Object { $_.Line } | Select-Object -Last 40 | ForEach-Object { Write-Output $_ }
  $summary += "$name PASS=$pass FAIL=$fail FATAL=$fatal"
}

$summary | Set-Content "E:\utor dwnlds\Anomaly\Docs\coop-autotest-last.txt"
Stop-Anomaly
Write-Output "=== end ==="
$summary
