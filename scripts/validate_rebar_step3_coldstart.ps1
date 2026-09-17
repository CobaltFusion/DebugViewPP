Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Runtime.InteropServices;

public class WinApiC
{
    public delegate bool EnumChildProc(IntPtr hWnd, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern bool EnumChildWindows(IntPtr hwndParent, EnumChildProc lpEnumFunc, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern int GetDlgCtrlID(IntPtr hWnd);

    [DllImport("user32.dll")]
    public static extern IntPtr GetParent(IntPtr hWnd);

    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);

    [DllImport("user32.dll")]
    public static extern bool SetForegroundWindow(IntPtr hWnd);

    [DllImport("user32.dll")]
    public static extern IntPtr SendMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }

    public static IntPtr FindChildById(IntPtr parent, int id)
    {
        IntPtr found = IntPtr.Zero;
        EnumChildProc proc = (hWnd, lParam) =>
        {
            if (GetDlgCtrlID(hWnd) == id) { found = hWnd; return false; }
            return true;
        };
        EnumChildWindows(parent, proc, IntPtr.Zero);
        return found;
    }
}
"@

$exePath = "C:\dev\Intrasec\DebugViewPP\bin\Release\Debugviewpp.exe"

# Close the currently running (Dark) instance cleanly via WM_CLOSE so any persisted
# theme preference is saved the normal way.
$WM_CLOSE = 0x0010
$running = Get-Process -Name "Debugviewpp" -ErrorAction SilentlyContinue | Select-Object -First 1
if ($null -ne $running -and $running.MainWindowHandle -ne [IntPtr]::Zero) {
    [WinApiC]::SendMessage($running.MainWindowHandle, $WM_CLOSE, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    $running.WaitForExit(5000) | Out-Null
}
Get-Process -Name "Debugviewpp" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500

$proc = Start-Process -FilePath $exePath -PassThru
$startTime = Get-Date

# Poll for main window handle as fast as possible
$mainHwnd = [IntPtr]::Zero
while ($mainHwnd -eq [IntPtr]::Zero -and ((Get-Date) - $startTime).TotalMilliseconds -lt 8000) {
    $proc.Refresh()
    $mainHwnd = $proc.MainWindowHandle
    Start-Sleep -Milliseconds 20
}
$tWindow = ((Get-Date) - $startTime).TotalMilliseconds
Write-Output "Main window appeared after ${tWindow} ms, hwnd=$mainHwnd"
if ($mainHwnd -eq [IntPtr]::Zero) { Write-Output "ERROR: no window"; exit 1 }

$IDC_QUICKFILTER_CLEAR = 322
$filterBarHwnd = [IntPtr]::Zero
$rebarHwnd = [IntPtr]::Zero
while ($rebarHwnd -eq [IntPtr]::Zero -and ((Get-Date) - $startTime).TotalMilliseconds -lt 8000) {
    $qf = [WinApiC]::FindChildById($mainHwnd, $IDC_QUICKFILTER_CLEAR)
    if ($qf -ne [IntPtr]::Zero) {
        $filterBarHwnd = [WinApiC]::GetParent($qf)
        $rebarHwnd = [WinApiC]::GetParent($filterBarHwnd)
    }
    Start-Sleep -Milliseconds 20
}
$tRebar = ((Get-Date) - $startTime).TotalMilliseconds
Write-Output "ReBar located after ${tRebar} ms, hwnd=$rebarHwnd"
if ($rebarHwnd -eq [IntPtr]::Zero) { Write-Output "ERROR: no rebar"; exit 1 }

[WinApiC]::SetForegroundWindow($mainHwnd) | Out-Null

# Rapid-fire capture of the ReBar rect for ~2.5s to catch any light flash at startup
$results = @()
$captureStart = Get-Date
$frame = 0
while (((Get-Date) - $captureStart).TotalMilliseconds -lt 2500) {
    $rbRect = New-Object WinApiC+RECT
    $ok = [WinApiC]::GetWindowRect($rebarHwnd, [ref]$rbRect)
    if ($ok) {
        $w = $rbRect.Right - $rbRect.Left
        $h = $rbRect.Bottom - $rbRect.Top
        if ($w -gt 0 -and $h -gt 0) {
            $bmp = New-Object System.Drawing.Bitmap($w, $h)
            $g = [System.Drawing.Graphics]::FromImage($bmp)
            $g.CopyFromScreen($rbRect.Left, $rbRect.Top, 0, 0, (New-Object System.Drawing.Size($w, $h)))
            $g.Dispose()
            # sample a horizontal strip near the top margin of the rebar (y=2..4), every 40px
            $lums = @()
            for ($x = 2; $x -lt $w - 2; $x += 40) {
                $c = $bmp.GetPixel($x, 2)
                $lums += [int](($c.R + $c.G + $c.B) / 3)
            }
            $maxLum = ($lums | Measure-Object -Maximum).Maximum
            $elapsed = [int](((Get-Date) - $captureStart).TotalMilliseconds)
            $results += "frame=$frame t=${elapsed}ms maxLum=$maxLum samples=$($lums -join ',')"
            $bmp.Dispose()
        }
    }
    $frame++
}

Write-Output ""
Write-Output "=== Cold-start rapid capture (ReBar top margin, first 2.5s) ==="
$results | ForEach-Object { Write-Output $_ }

$anyLight = $results | Where-Object { $_ -match "maxLum=(\d+)" -and [int]$Matches[1] -gt 100 }
Write-Output ""
if ($anyLight) {
    Write-Output "RESULT: LIGHT FLASH DETECTED in $($anyLight.Count) frame(s)"
} else {
    Write-Output "RESULT: no light flash detected across $frame frames"
}
Write-Output "Process ID: $($proc.Id) (left running)"
