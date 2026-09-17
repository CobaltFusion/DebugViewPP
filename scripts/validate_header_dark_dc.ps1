Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;

public class WinApi4
{
    public delegate bool EnumChildProc(IntPtr hWnd, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern bool EnumChildWindows(IntPtr hwndParent, EnumChildProc lpEnumFunc, IntPtr lParam);

    [DllImport("user32.dll", CharSet = CharSet.Auto)]
    public static extern int GetClassName(IntPtr hWnd, StringBuilder lpClassName, int nMaxCount);

    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);

    [DllImport("user32.dll")]
    public static extern bool GetClientRect(IntPtr hWnd, out RECT lpRect);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern IntPtr SendMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern IntPtr GetDC(IntPtr hWnd);

    [DllImport("user32.dll")]
    public static extern int ReleaseDC(IntPtr hWnd, IntPtr hDC);

    [DllImport("gdi32.dll")]
    public static extern bool BitBlt(IntPtr hdcDest, int xDest, int yDest, int wDest, int hDest, IntPtr hdcSrc, int xSrc, int ySrc, uint rop);

    [DllImport("user32.dll")]
    public static extern bool PrintWindow(IntPtr hwnd, IntPtr hdcBlt, uint nFlags);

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

$exePath = "C:\dev\Intrasec\DebugViewPP\bin\Release\Debugviewpp.exe"
$outDir = "C:\dev\Intrasec\DebugViewPP\.superpowers\sdd\2026-09-11-dark-theme-phase2"

Get-Process -Name "Debugviewpp*" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500

$proc = Start-Process -FilePath $exePath -PassThru
Start-Sleep -Seconds 2
$mainHwnd = $proc.MainWindowHandle
$tries = 0
while ($mainHwnd -eq [IntPtr]::Zero -and $tries -lt 20) {
    Start-Sleep -Milliseconds 500
    $proc.Refresh()
    $mainHwnd = $proc.MainWindowHandle
    $tries++
}
if ($mainHwnd -eq [IntPtr]::Zero) { Write-Output "ERROR: no main window"; exit 1 }
Write-Output "mainHwnd=$mainHwnd pid=$($proc.Id)"

$WM_COMMAND = 0x0111
$ID_OPTIONS_THEME_DARK = 32864
$ID_OPTIONS_THEME_LIGHT = 32865

function Send-Theme($id) {
    [WinApi4]::SendMessage($mainHwnd, $WM_COMMAND, [IntPtr]$id, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 800
}

$headerHwnd = [WinApi4]::FindChildByClass($mainHwnd, "SysHeader32")
Write-Output "headerHwnd=$headerHwnd"

function Capture-ViaOwnDC($hwnd, $path) {
    $rc = New-Object WinApi4+RECT
    [WinApi4]::GetClientRect($hwnd, [ref]$rc) | Out-Null
    $w = $rc.Right - $rc.Left
    $h = $rc.Bottom - $rc.Top
    if ($w -le 0 -or $h -le 0) { Write-Output "Invalid client rect for capture"; return $null }

    $hdcSrc = [WinApi4]::GetDC($hwnd)
    $bmp = New-Object System.Drawing.Bitmap($w, $h)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdcDest = $g.GetHdc()
    [WinApi4]::BitBlt($hdcDest, 0, 0, $w, $h, $hdcSrc, 0, 0, 0x00CC0020) | Out-Null # SRCCOPY
    $g.ReleaseHdc($hdcDest)
    $g.Dispose()
    [WinApi4]::ReleaseDC($hwnd, $hdcSrc) | Out-Null
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    return $bmp
}

function Sample($bmp, $x, $y, $label) {
    if ($null -eq $bmp) { return }
    $c = $bmp.GetPixel($x, $y)
    Write-Output "$label : ($x,$y) RGB=($($c.R),$($c.G),$($c.B))"
}

Send-Theme $ID_OPTIONS_THEME_LIGHT
$bmpLight = Capture-ViaOwnDC $headerHwnd (Join-Path $outDir "header-dc-light.png")
Write-Output "=== LIGHT (via own-DC BitBlt) ==="
Sample $bmpLight 15 10 "Fond header"

Send-Theme $ID_OPTIONS_THEME_DARK
$bmpDark = Capture-ViaOwnDC $headerHwnd (Join-Path $outDir "header-dc-dark.png")
Write-Output "=== DARK (via own-DC BitBlt) ==="
Sample $bmpDark 15 10 "Fond header (zone vide gauche)"
Sample $bmpDark 80 10 "Fond header (sous colonne Time)"

Send-Theme $ID_OPTIONS_THEME_LIGHT
$bmpLight2 = Capture-ViaOwnDC $headerHwnd (Join-Path $outDir "header-dc-light-after.png")
Write-Output "=== LIGHT (retour, via own-DC BitBlt) ==="
Sample $bmpLight2 15 10 "Fond header"

Write-Output "PID=$($proc.Id) left running."
