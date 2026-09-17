Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Runtime.InteropServices;

public class WinApi5
{
    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);
    [DllImport("user32.dll")]
    public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")]
    public static extern bool SetCursorPos(int X, int Y);
    [DllImport("user32.dll")]
    public static extern void mouse_event(uint dwFlags, uint dx, uint dy, uint dwData, IntPtr dwExtraInfo);
    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
}
"@

$proc = Get-Process -Name "Debugviewpp" -ErrorAction SilentlyContinue | Select-Object -First 1
$mainHwnd = $proc.MainWindowHandle
[WinApi5]::SetForegroundWindow($mainHwnd) | Out-Null
Start-Sleep -Milliseconds 300
$rect = New-Object WinApi5+RECT
[WinApi5]::GetWindowRect($mainHwnd, [ref]$rect) | Out-Null

# Click "View*" tab (approx at x=39,y=177 relative to window, based on prior screenshot)
$clickX = $rect.Left + 39
$clickY = $rect.Top + 177
[WinApi5]::SetCursorPos($clickX, $clickY) | Out-Null
Start-Sleep -Milliseconds 100
[WinApi5]::mouse_event(0x0002, 0, 0, 0, [IntPtr]::Zero) | Out-Null # LEFTDOWN
Start-Sleep -Milliseconds 50
[WinApi5]::mouse_event(0x0004, 0, 0, 0, [IntPtr]::Zero) | Out-Null # LEFTUP
Start-Sleep -Milliseconds 500

$w = $rect.Right - $rect.Left
$h = $rect.Bottom - $rect.Top
$bmp = New-Object System.Drawing.Bitmap($w, $h)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($rect.Left, $rect.Top, 0, 0, (New-Object System.Drawing.Size($w, $h)))
$g.Dispose()
$outDir = "C:\dev\Intrasec\DebugViewPP\scripts\validation_output"
$bmp.Save((Join-Path $outDir "step4_view1_tab.png"), [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
Write-Output "Clicked View* tab, screenshot saved: step4_view1_tab.png"
