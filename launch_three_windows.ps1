# Launch 3 Anomaly instances at once, then place windows on 2560x1440.
# Window size: 1176x664
# 1) Game            -> center bottom (692, 720)
# 2) Game copy       -> left top      (0, 0)
# 3) Game copy 2     -> right top     (1384, 0)

$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot

Add-Type @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;

public static class WinPlace {
  public const int SW_RESTORE = 9;
  public const uint SWP_NOZORDER = 0x0004;
  public const uint SWP_SHOWWINDOW = 0x0040;
  public const uint SWP_FRAMECHANGED = 0x0020;
  public const int GWL_STYLE = -16;
  public const int WS_VISIBLE = 0x10000000;
  public const int WS_MINIMIZE = 0x20000000;
  public const int WS_MAXIMIZE = 0x01000000;

  public delegate bool EnumProc(IntPtr hWnd, IntPtr lParam);

  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc lpEnumFunc, IntPtr lParam);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hWnd, IntPtr after, int X, int Y, int cx, int cy, uint flags);
  [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr hWnd, int X, int Y, int nWidth, int nHeight, bool bRepaint);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
  [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr hWnd, int nIndex);
  [DllImport("user32.dll")] public static extern int SetWindowLong(IntPtr hWnd, int nIndex, int dwNewLong);

  [StructLayout(LayoutKind.Sequential)]
  public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }

  public static List<IntPtr> FindProcessWindows(uint pid) {
    var found = new List<IntPtr>();
    EnumWindows((h, l) => {
      uint wpid;
      GetWindowThreadProcessId(h, out wpid);
      if (wpid != pid || !IsWindowVisible(h)) return true;
      RECT r;
      if (!GetWindowRect(h, out r)) return true;
      int w = r.Right - r.Left;
      int ht = r.Bottom - r.Top;
      if (w < 200 || ht < 150) return true;
      found.Add(h);
      return true;
    }, IntPtr.Zero);
    return found;
  }
}
"@

$winW = 1176
$winH = 664

$instances = @(
  @{ Path = Join-Path $PSScriptRoot 'Game\bin\AnomalyDX11AVX.exe';       X = 692;  Y = 776; Label = '1 center-bottom' },
  @{ Path = Join-Path $PSScriptRoot 'Game copy\bin\AnomalyDX11AVX.exe';  X = 0;    Y = 0;   Label = '2 left-top' },
  @{ Path = Join-Path $PSScriptRoot 'Game copy 2\bin\AnomalyDX11AVX.exe'; X = 1384; Y = 0;   Label = '3 right-top' }
)

foreach ($inst in $instances) {
  if (-not (Test-Path -LiteralPath $inst.Path)) {
    throw "Not found: $($inst.Path)"
  }
}

function Place-Window([IntPtr]$Hwnd, [int]$X, [int]$Y, [int]$W, [int]$H) {
  [void][WinPlace]::ShowWindow($Hwnd, [WinPlace]::SW_RESTORE)
  $style = [WinPlace]::GetWindowLong($Hwnd, [WinPlace]::GWL_STYLE)
  $style = $style -band (-bnot [WinPlace]::WS_MAXIMIZE) -band (-bnot [WinPlace]::WS_MINIMIZE)
  $style = $style -bor [WinPlace]::WS_VISIBLE
  [void][WinPlace]::SetWindowLong($Hwnd, [WinPlace]::GWL_STYLE, $style)

  $flags = [WinPlace]::SWP_NOZORDER -bor [WinPlace]::SWP_SHOWWINDOW -bor [WinPlace]::SWP_FRAMECHANGED
  [void][WinPlace]::SetWindowPos($Hwnd, [IntPtr]::Zero, $X, $Y, $W, $H, $flags)
  [void][WinPlace]::MoveWindow($Hwnd, $X, $Y, $W, $H, $true)
}

Write-Host "Screen target: 2560x1440 | window: ${winW}x${winH}"
Write-Host "1 center-bottom (692,776) | 2 left-top (0,0) | 3 right-top (1384,0)"
Write-Host ""

# 1) Start all three immediately
$launched = @()
foreach ($inst in $instances) {
  $dir = [System.IO.Path]::GetDirectoryName($inst.Path)
  Write-Host "Starting $($inst.Label)..."
  $proc = Start-Process -FilePath $inst.Path -WorkingDirectory $dir -PassThru
  $launched += @{
    Pid   = $proc.Id
    X     = $inst.X
    Y     = $inst.Y
    Label = $inst.Label
  }
}

Write-Host ""
Write-Host "Waiting for windows, then placing..."

# 2) Poll until every process has a window (or timeout), placing as soon as each appears
$timeoutMs = 90000
$sw = [Diagnostics.Stopwatch]::StartNew()
$seen = @{}

while ($seen.Count -lt $launched.Count -and $sw.ElapsedMilliseconds -lt $timeoutMs) {
  foreach ($item in $launched) {
    if ($seen.ContainsKey($item.Pid)) { continue }

    $p = Get-Process -Id $item.Pid -ErrorAction SilentlyContinue
    if (-not $p) { throw "Process $($item.Pid) ($($item.Label)) exited before a window appeared." }

    $hwnds = [WinPlace]::FindProcessWindows([uint32]$item.Pid)
    if ($hwnds.Count -eq 0) { continue }

    Place-Window -Hwnd ([IntPtr]$hwnds[0]) -X $item.X -Y $item.Y -W $winW -H $winH
    $seen[$item.Pid] = $true
    Write-Host "Placed $($item.Label) at $($item.X),$($item.Y)"
  }
  Start-Sleep -Milliseconds 150
}

if ($seen.Count -lt $launched.Count) {
  throw "Timed out waiting for all windows."
}

# 3) Short re-apply pass — Anomaly often recreates/resizes the window after first show
for ($i = 0; $i -lt 12; $i++) {
  foreach ($item in $launched) {
    $hwnds = [WinPlace]::FindProcessWindows([uint32]$item.Pid)
    if ($hwnds.Count -eq 0) { continue }
    Place-Window -Hwnd ([IntPtr]$hwnds[0]) -X $item.X -Y $item.Y -W $winW -H $winH
  }
  Start-Sleep -Milliseconds 250
}

Write-Host ""
Write-Host "Done. Keep Anomaly in WINDOWED mode (not exclusive fullscreen)."
