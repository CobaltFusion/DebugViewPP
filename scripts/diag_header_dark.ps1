Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;

public class WinApi2
{
    [DllImport("user32.dll")]
    public static extern IntPtr FindWindow(string lpClassName, string lpWindowName);

    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern IntPtr SendMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern IntPtr GetForegroundWindow();

    [DllImport("user32.dll")]
    public static extern bool SetForegroundWindow(IntPtr hWnd);

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
}
"@

$pidTarget = $args[0]
$proc = Get-Process -Id $pidTarget -ErrorAction Stop
$hwnd = $proc.MainWindowHandle
Write-Output "hwnd=$hwnd"

$WM_COMMAND = 0x0111
$ID_OPTIONS_THEME_DARK = 32864

[WinApi2]::SetForegroundWindow($hwnd) | Out-Null
Start-Sleep -Milliseconds 300
[WinApi2]::SendMessage($hwnd, $WM_COMMAND, [IntPtr]$ID_OPTIONS_THEME_DARK, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 800

$rect = New-Object WinApi2+RECT
[WinApi2]::GetWindowRect($hwnd, [ref]$rect) | Out-Null
$w = $rect.Right - $rect.Left
$h = $rect.Bottom - $rect.Top
$bmp = New-Object System.Drawing.Bitmap($w, $h)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($rect.Left, $rect.Top, 0, 0, (New-Object System.Drawing.Size($w, $h)))
$g.Dispose()
$outPath = "C:\dev\Intrasec\DebugViewPP\.superpowers\sdd\2026-09-11-dark-theme-phase2\diag-fullwindow-dark.png"
$bmp.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)
Write-Output "Saved $outPath size=$w x $h"

# Sample a pixel well below the header, in the body of the log view (should be dark per Task 6)
$c1 = $bmp.GetPixel(200, 300)
Write-Output "Body pixel (200,300) rel to window: RGB=($($c1.R),$($c1.G),$($c1.B))"

# Sample near top (menu / toolbar area)
$c2 = $bmp.GetPixel(200, 40)
Write-Output "Toolbar-ish pixel (200,40): RGB=($($c2.R),$($c2.G),$($c2.B))"

$bmp.Dispose()
