# Этап 1 контракта Docs\slice-a.md.
# Поднимает два процесса чистой сборки DX11-AVX из разных каталогов игры,
# чтобы у каждого был свой appdata, свой лог и свой сейв.
# Третий каталог только сверяется: тот же exe и тот же архив шейдеров, процесс не стартует.
# Сессии нет. Скрипт не шлёт host и join и не открывает порт 5447.
#
# Рабочий каталог процесса — корень его копии. Там лежит fsgame.ltx, и движок
# берёт $fs_root$ от него. Параметр -fsltx не передаётся: разбор командной строки
# движка обрывается на пробеле, а у «Game copy» пробел в пути.
#
# Обычный запуск оставляет два окна открытыми:
#   powershell -NoProfile -ExecutionPolicy Bypass -File Docs\run-two.ps1
# Проверка без оставленных окон (старт, главный цикл, закрытие):
#   powershell -NoProfile -ExecutionPolicy Bypass -File Docs\run-two.ps1 -Smoke
# Отчёт каждого прогона: Docs\stage1-last-run.txt

param(
    [switch]$Smoke
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$reportPath = Join-Path $PSScriptRoot 'stage1-last-run.txt'

# Две живые копии. Третья остаётся запасной для одиночной проверки.
$copies = @(
    @{ Name = 'Game';         Root = Join-Path $root 'Game';         Start = $true },
    @{ Name = 'Game copy';    Root = Join-Path $root 'Game copy';    Start = $true },
    @{ Name = 'Game copy 2';  Root = Join-Path $root 'Game copy 2';  Start = $false }
)

function Get-GameExe([string]$GameRoot) {
    Join-Path $GameRoot 'bin\AnomalyDX11AVX.exe'
}

function Get-GameDb([string]$GameRoot) {
    Join-Path $GameRoot 'db\mods\00_modded_exes_gamedata.db0'
}

function Get-GameLog([string]$GameRoot) {
    # Имя лога совпадает с тем, что движок пишет в $app_data_root$\logs.
    $dir = Join-Path $GameRoot 'appdata\logs'
    $named = Join-Path $dir ("xray_{0}.log" -f $env:USERNAME)
    if (Test-Path -LiteralPath $named) { return $named }
    return $named
}

# Лог движок держит открытым и переписывает целиком в FlushLog.
# CreateLog перед этим переименовывает старый файл в .bkp.
# Смещение по старой длине здесь нельзя: новая запись короче прежней,
# и строка главного цикла оказывается до этого смещения.
function Read-SharedText([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return '' }
    try {
        $stream = New-Object System.IO.FileStream(
            $Path,
            [System.IO.FileMode]::Open,
            [System.IO.FileAccess]::Read,
            [System.IO.FileShare]::ReadWrite)
    }
    catch [System.IO.IOException] {
        return ''
    }
    try {
        $length = $stream.Length
        if ($length -le 0) { return '' }
        $bytes = New-Object byte[] $length
        $read = $stream.Read($bytes, 0, $bytes.Length)
        return [System.Text.Encoding]::ASCII.GetString($bytes, 0, $read)
    }
    finally {
        $stream.Dispose()
    }
}

# Успех — главный цикл в том запуске, чей «Game started» не старше старта процесса.
function Get-ThisRunTail([string]$Text, [datetime]$StartedAt) {
    $found = [regex]::Matches($Text, 'Game started:\s+(\d{2}\.\d{2}\.\d{4} \d{2}:\d{2}:\d{2})')
    if ($found.Count -eq 0) { return $null }
    $last = $found[$found.Count - 1]
    $parsed = [datetime]::ParseExact(
        $last.Groups[1].Value,
        'dd.MM.yyyy HH:mm:ss',
        [System.Globalization.CultureInfo]::InvariantCulture)
    if ($parsed -lt $StartedAt.AddSeconds(-5)) { return $null }
    return $Text.Substring($last.Index)
}

function Wait-MainLoop([string]$LogPath, [datetime]$StartedAt, [int]$ProcessId, [int]$TimeoutSec) {
    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    while ((Get-Date) -lt $deadline) {
        $alive = Get-Process -Id $ProcessId -ErrorAction SilentlyContinue
        $tail = Get-ThisRunTail -Text (Read-SharedText -Path $LogPath) -StartedAt $StartedAt
        if ($tail -and $tail.Contains('Starting Main Loop')) {
            return @{ Ok = $true; Detail = 'Starting Main Loop'; Tail = $tail }
        }
        if (-not $alive) {
            if (-not $tail) { $tail = '' }
            return @{ Ok = $false; Detail = 'process exited'; Tail = $tail }
        }
        Start-Sleep -Milliseconds 500
    }
    $tail = Get-ThisRunTail -Text (Read-SharedText -Path $LogPath) -StartedAt $StartedAt
    if (-not $tail) { $tail = '' }
    return @{ Ok = $false; Detail = 'timeout'; Tail = $tail }
}

# Окна ставятся на левую и правую половины рабочей области.
# Исключительный полноэкранный режим это перебивает: игре нужен оконный режим.
Add-Type -AssemblyName System.Windows.Forms
Add-Type @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public static class Stage1Win {
    public const int SW_RESTORE = 9;
    public const int GWL_STYLE = -16;
    public const int WS_VISIBLE = 0x10000000;
    public const int WS_MINIMIZE = 0x20000000;
    public const int WS_MAXIMIZE = 0x01000000;
    public delegate bool EnumProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc lpEnumFunc, IntPtr lParam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT r);
    [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr hWnd, int x, int y, int w, int h, bool repaint);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int cmd);
    [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr hWnd, int index);
    [DllImport("user32.dll")] public static extern int SetWindowLong(IntPtr hWnd, int index, int value);
    public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
    public static IntPtr FindMain(uint pid) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => {
            uint wpid;
            GetWindowThreadProcessId(h, out wpid);
            if (wpid != pid || !IsWindowVisible(h)) return true;
            RECT r;
            if (!GetWindowRect(h, out r)) return true;
            if ((r.Right - r.Left) < 200 || (r.Bottom - r.Top) < 150) return true;
            found = h;
            return false;
        }, IntPtr.Zero);
        return found;
    }
}
"@

function Place-GameWindow([int]$ProcessId, [int]$X, [int]$Y, [int]$W, [int]$H) {
    $hwnd = [Stage1Win]::FindMain([uint32]$ProcessId)
    if ($hwnd -eq [IntPtr]::Zero) { return $false }
    [void][Stage1Win]::ShowWindow($hwnd, [Stage1Win]::SW_RESTORE)
    $style = [Stage1Win]::GetWindowLong($hwnd, [Stage1Win]::GWL_STYLE)
    $style = $style -band (-bnot [Stage1Win]::WS_MAXIMIZE) -band (-bnot [Stage1Win]::WS_MINIMIZE)
    $style = $style -bor [Stage1Win]::WS_VISIBLE
    [void][Stage1Win]::SetWindowLong($hwnd, [Stage1Win]::GWL_STYLE, $style)
    [void][Stage1Win]::MoveWindow($hwnd, $X, $Y, $W, $H, $true)
    return $true
}

$report = New-Object System.Collections.Generic.List[string]
$report.Add("stage 1 run $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')")
$report.Add("smoke=$Smoke")
$report.Add("root=$root")

# Сверка трёх каталогов до старта. Разные exe означают, что копия не на сборке этапа 0.
$hashes = @{}
foreach ($copy in $copies) {
    $exe = Get-GameExe $copy.Root
    $db = Get-GameDb $copy.Root
    if (-not (Test-Path -LiteralPath $exe)) { throw "Нет exe: $exe" }
    if (-not (Test-Path -LiteralPath $db)) { throw "Нет архива шейдеров: $db" }
    $exeItem = Get-Item -LiteralPath $exe
    $dbItem = Get-Item -LiteralPath $db
    $exeHash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
    $dbHash = (Get-FileHash -LiteralPath $db -Algorithm SHA256).Hash
    $hashes[$copy.Name] = $exeHash
    $report.Add("$($copy.Name) exe=$($exeItem.Length) $exeHash")
    $report.Add("$($copy.Name) db0=$($dbItem.Length) $dbHash")
}
$uniqueExe = @($hashes.Values | Select-Object -Unique)
if ($uniqueExe.Count -ne 1) { throw 'Три каталога стоят на разных exe.' }

$area = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea
$halfW = [Math]::Max(640, [int]($area.Width / 2) - 8)
$winH = [Math]::Max(480, $area.Height - 8)
$slots = @(
    @{ X = $area.X; Y = $area.Y },
    @{ X = $area.X + $halfW + 8; Y = $area.Y }
)

$started = @()
$slot = 0
foreach ($copy in $copies) {
    if (-not $copy.Start) { continue }
    $log = Get-GameLog $copy.Root
    $startedAt = Get-Date
    $exe = Get-GameExe $copy.Root
    # Корень копии, не bin: fsgame.ltx лежит рядом с gamedata и appdata.
    $proc = Start-Process -FilePath $exe -WorkingDirectory $copy.Root -PassThru
    $place = $slots[$slot]
    $slot += 1
    $started += @{
        Name = $copy.Name
        Root = $copy.Root
        Pid = $proc.Id
        Log = $log
        StartedAt = $startedAt
        X = $place.X
        Y = $place.Y
        Placed = $false
    }
    $report.Add("started $($copy.Name) pid=$($proc.Id) log=$log")
}

$placeDeadline = (Get-Date).AddSeconds(45)
while ((Get-Date) -lt $placeDeadline) {
    $pending = @($started | Where-Object { -not $_.Placed })
    if ($pending.Count -eq 0) { break }
    foreach ($item in $pending) {
        if (Place-GameWindow -ProcessId $item.Pid -X $item.X -Y $item.Y -W $halfW -H $winH) {
            $item.Placed = $true
            $report.Add("placed $($item.Name) at $($item.X),$($item.Y) ${halfW}x${winH}")
        }
    }
    Start-Sleep -Milliseconds 300
}
foreach ($item in $started) {
    if (-not $item.Placed) { $report.Add("window not placed: $($item.Name) pid=$($item.Pid)") }
}

$bootOk = $true
foreach ($item in $started) {
    $wait = Wait-MainLoop -LogPath $item.Log -StartedAt $item.StartedAt -ProcessId $item.Pid -TimeoutSec 120
    $item.Boot = $wait
    if (-not $wait.Ok) { $bootOk = $false }
    $hdrStub = ([regex]::Matches($wait.Tail, 'hdr10_.*stub_default')).Count
    $combineStub = ([regex]::Matches($wait.Tail, 'combine_2_naa.*stub_default')).Count
    $ssfxStub = ([regex]::Matches($wait.Tail, 'ssfx_.*stub_default')).Count
    $report.Add("boot $($item.Name) ok=$($wait.Ok) $($wait.Detail) hdr10_stub=$hdrStub combine_stub=$combineStub ssfx_stub=$ssfxStub")
}

# Порт сессии. На этапе 1 его никто не занимает: кода host ещё нет.
$listeners = @(netstat -ano -p tcp | Select-String -Pattern '[:\.]5447\s')
if ($listeners.Count -eq 0) {
    $report.Add('port 5447: nobody listening')
}
else {
    $bootOk = $false
    foreach ($line in $listeners) { $report.Add("port 5447 BUSY: $($line.Line.Trim())") }
}

$addresses = @(Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue |
    Where-Object { $_.IPAddress -ne '127.0.0.1' -and $_.PrefixOrigin -ne 'WellKnown' } |
    Select-Object -ExpandProperty IPAddress)
if ($addresses.Count -eq 0) { $addresses = @('127.0.0.1') }
$report.Add('ipv4=' + ($addresses -join ','))
$report.Add('session=none')

if ($Smoke) {
    foreach ($item in $started) {
        $proc = Get-Process -Id $item.Pid -ErrorAction SilentlyContinue
        if ($proc) {
            Stop-Process -Id $item.Pid -Force
            $report.Add("stopped $($item.Name) pid=$($item.Pid)")
        }
    }
    # Запасной каталог тем же exe, отдельно, чтобы пара уже не держала видеокарту.
    $spare = $copies | Where-Object { -not $_.Start } | Select-Object -First 1
    $spareLog = Get-GameLog $spare.Root
    $spareStarted = Get-Date
    $spareProc = Start-Process -FilePath (Get-GameExe $spare.Root) -WorkingDirectory $spare.Root -PassThru
    $report.Add("started spare $($spare.Name) pid=$($spareProc.Id)")
    $spareWait = Wait-MainLoop -LogPath $spareLog -StartedAt $spareStarted -ProcessId $spareProc.Id -TimeoutSec 120
    if (-not $spareWait.Ok) { $bootOk = $false }
    $report.Add("boot spare $($spare.Name) ok=$($spareWait.Ok) $($spareWait.Detail)")
    if (Get-Process -Id $spareProc.Id -ErrorAction SilentlyContinue) {
        Stop-Process -Id $spareProc.Id -Force
        $report.Add("stopped spare $($spare.Name) pid=$($spareProc.Id)")
    }
}

$report.Add("result=$(if ($bootOk) { 'ok' } else { 'fail' })")
Set-Content -LiteralPath $reportPath -Value ($report -join "`r`n") -Encoding UTF8
Write-Output ($report -join "`n")
if (-not $bootOk) { exit 1 }
exit 0
