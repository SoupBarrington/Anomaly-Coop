# Night check A: host on a Cordon save, client joins, both travel by the same gate touch the game uses.
$ErrorActionPreference = "Continue"
$root = "E:\utor dwnlds\Anomaly"
$hostRoot = Join-Path $root "Game"
$clientRoot = Join-Path $root "Game copy"
function LogPath([string]$gameRoot) { Join-Path $gameRoot "appdata\logs\xray_barrington.log" }
function Send-Cmd([string]$gameRoot, [string]$text) {
  $dir = Join-Path $gameRoot "appdata"
  New-Item -ItemType Directory -Force -Path $dir | Out-Null
  Set-Content -LiteralPath (Join-Path $dir "coop_cmd.txt") -Value ($text + "`n") -Encoding ASCII
  Write-Output "cmd $($gameRoot | Split-Path -Leaf): $text"
}
function Wait-Log([string]$log, [string]$pat, [int]$sec) {
  $deadline = (Get-Date).AddSeconds($sec)
  while ((Get-Date) -lt $deadline) {
    if ((Test-Path -LiteralPath $log) -and (Select-String -LiteralPath $log -Pattern $pat -Quiet)) { return $true }
    Start-Sleep -Seconds 2
  }
  return $false
}
cmd /c "taskkill /F /IM AnomalyDX11AVX.exe >nul 2>&1"
Start-Sleep -Seconds 2
$sg = Join-Path $hostRoot "appdata\savedgames"
Copy-Item -LiteralPath (Join-Path $sg "coop - quicksave_6.scop") -Destination (Join-Path $sg "night.scop") -Force
if (Test-Path -LiteralPath (Join-Path $sg "coop - quicksave_6.scoc")) {
  Copy-Item -LiteralPath (Join-Path $sg "coop - quicksave_6.scoc") -Destination (Join-Path $sg "night.scoc") -Force
}
foreach ($g in @($hostRoot, $clientRoot)) {
  $log = LogPath $g
  if (Test-Path -LiteralPath $log) { Move-Item -LiteralPath $log -Destination "$log.nightbak" -Force }
}
Write-Output "start host"
$hostProc = Start-Process -FilePath (Join-Path $hostRoot "bin\AnomalyDX11AVX.exe") -WorkingDirectory (Join-Path $hostRoot "bin") -PassThru
$hostLog = LogPath $hostRoot
if (-not (Wait-Log $hostLog "Starting Main Loop" 180)) { Write-Output "FAIL host main loop"; Get-Content -LiteralPath $hostLog -Tail 30 -ErrorAction SilentlyContinue; exit 1 }
Write-Output "host menu"
Start-Sleep -Seconds 3
Send-Cmd $hostRoot "start server(night/single/alife/load)"
$ready = $false
for ($i = 0; $i -lt 40; $i++) {
  Start-Sleep -Seconds 5
  Send-Cmd $hostRoot "coop_dbg where"
  Start-Sleep -Seconds 2
  if ((Test-Path -LiteralPath $hostLog) -and (Select-String -LiteralPath $hostLog -Pattern "\[COOP-DBG\] where level=.+ at=" -Quiet)) { $ready = $true; break }
  if ((Test-Path -LiteralPath $hostLog) -and (Select-String -LiteralPath $hostLog -Pattern "FATAL ERROR" -Quiet)) { Write-Output "FAIL host fatal"; exit 1 }
}
if (-not $ready) {
  Write-Output "FAIL host never entered a level"
  if (Test-Path -LiteralPath $hostLog) { Select-String -LiteralPath $hostLog -Pattern "COOP-DBG|FATAL|Cannot|start server|level" | Select-Object -Last 30 | ForEach-Object { $_.Line } }
  exit 1
}
Write-Output "host in level"
Send-Cmd $hostRoot "host"
if (-not (Wait-Log $hostLog "listening on port 5447" 30)) { Write-Output "FAIL not listening"; exit 1 }
Write-Output "host listening"
$clientProc = Start-Process -FilePath (Join-Path $clientRoot "bin\AnomalyDX11AVX.exe") -WorkingDirectory (Join-Path $clientRoot "bin") -PassThru
$clientLog = LogPath $clientRoot
if (-not (Wait-Log $clientLog "Starting Main Loop" 180)) { Write-Output "FAIL client main loop"; exit 1 }
Start-Sleep -Seconds 3
Send-Cmd $clientRoot "join 127.0.0.1"
$joined = $false
for ($i = 0; $i -lt 90; $i++) {
  Start-Sleep -Seconds 2
  if (-not (Get-Process -Id $clientProc.Id -ErrorAction SilentlyContinue)) { Write-Output "FAIL client died"; Get-Content -LiteralPath $clientLog -Tail 40; exit 1 }
  if ((Test-Path -LiteralPath $clientLog) -and (Select-String -LiteralPath $clientLog -Pattern "coop welcome|character create|NEED_WORLD|await" -Quiet)) { $joined = $true; break }
}
Write-Output "client marker=$joined"
if (Test-Path -LiteralPath $clientLog) {
  Select-String -LiteralPath $clientLog -Pattern "coop |COOP-DBG|FATAL" | Select-Object -Last 40 | ForEach-Object { $_.Line }
}
Write-Output "HOST_PID=$($hostProc.Id) CLIENT_PID=$($clientProc.Id)"
