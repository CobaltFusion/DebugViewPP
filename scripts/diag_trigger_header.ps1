Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;

public class WinApi3
{
    public delegate bool EnumChildProc(IntPtr hWnd, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern bool EnumChildWindows(IntPtr hwndParent, EnumChildProc lpEnumFunc, IntPtr lParam);

    [DllImport("user32.dll", CharSet = CharSet.Auto)]
    public static extern int GetClassName(IntPtr hWnd, StringBuilder lpClassName, int nMaxCount);

    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern IntPtr SendMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern bool SetForegroundWindow(IntPtr hWnd);

    [DllImport("user32.dll")]
    public static extern IntPtr GetForegroundWindow();

    [DllImport("user32.dll")]
    public static extern bool MoveWindow(IntPtr hWnd, int X, int Y, int nWidth, int nHeight, bool bRepaint);

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }

    public static IntPtr FindChildByClass(IntPtr parent, string className)
    {
        IntPtr found = IntPtr.Zero;
        EnumChildProc proc = (hWnd, lParam) =>
        {
            if (ClassNameOf(hWnd) == className) { found = hWnd; return false; }
            return true;
        };
        EnumChildWindows(parent, proc, IntPtr.Zero);
        return found;
    }

    public static string ClassNameOf(IntPtr hWnd)
    {
        StringBuilder sb = new StringBuilder(256);
        GetClassName(hWnd, sb, sb.Capacity);
        return sb.ToString();
    }
}
"@

$pidTarget = $args[0]
$proc = Get-Process -Id $pidTarget -ErrorAction Stop
$mainHwnd = $proc.MainWindowHandle
Write-Output "mainHwnd=$mainHwnd"

# Note: this script only uses MoveWindow (targeted at our own HWND) and SendMessage
# (delivered directly to specific child HWNDs' queues, not via real input injection),
# so it does not require or depend on foreground focus, and cannot affect any other
# window on this shared machine.

$headerHwnd = [WinApi3]::FindChildByClass($mainHwnd, "SysHeader32")
Write-Output "headerHwnd=$headerHwnd"

$hdrRect = New-Object WinApi3+RECT
[WinApi3]::GetWindowRect($headerHwnd, [ref]$hdrRect) | Out-Null
Write-Output "headerRect: L=$($hdrRect.Left) T=$($hdrRect.Top) R=$($hdrRect.Right) B=$($hdrRect.Bottom)"

# 1) Force a resize repaint (WM_ERASEBKGND / WM_PAINT on header) by resizing main window slightly
$mwRect = New-Object WinApi3+RECT
[WinApi3]::GetWindowRect($mainHwnd, [ref]$mwRect) | Out-Null
[WinApi3]::MoveWindow($mainHwnd, $mwRect.Left, $mwRect.Top, ($mwRect.Right-$mwRect.Left)+50, ($mwRect.Bottom-$mwRect.Top), $true) | Out-Null
Start-Sleep -Milliseconds 400
[WinApi3]::MoveWindow($mainHwnd, $mwRect.Left, $mwRect.Top, ($mwRect.Right-$mwRect.Left), ($mwRect.Bottom-$mwRect.Top), $true) | Out-Null
Start-Sleep -Milliseconds 400

# 2) Drag the separator between column 0 (Bookmark, width 20) and column 1 (Line)
#    to trigger HDN_BEGINTRACK with iItem=0 (should be blocked by BlockColumn0).
#    Sent directly to the header HWND's message queue (client coords) -- NOT via
#    SetCursorPos/mouse_event, so the real system cursor / other windows on this
#    shared machine are never touched.
$clientX = 20
$clientY = [int](($hdrRect.Bottom - $hdrRect.Top) / 2)
$WM_LBUTTONDOWN = 0x0201
$WM_MOUSEMOVE = 0x0200
$WM_LBUTTONUP = 0x0202
$MK_LBUTTON = 0x0001

function MakeLParam($x, $y) { return [IntPtr]((($y -band 0xFFFF) -shl 16) -bor ($x -band 0xFFFF)) }

[WinApi3]::SendMessage($headerHwnd, $WM_LBUTTONDOWN, [IntPtr]$MK_LBUTTON, (MakeLParam $clientX $clientY)) | Out-Null
Start-Sleep -Milliseconds 100
[WinApi3]::SendMessage($headerHwnd, $WM_MOUSEMOVE, [IntPtr]$MK_LBUTTON, (MakeLParam ($clientX+30) $clientY)) | Out-Null
Start-Sleep -Milliseconds 100
[WinApi3]::SendMessage($headerHwnd, $WM_LBUTTONUP, [IntPtr]0, (MakeLParam ($clientX+30) $clientY)) | Out-Null
Start-Sleep -Milliseconds 400

Write-Output "Done triggering."
