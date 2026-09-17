Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;

public class WinApiR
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
    public static extern IntPtr WindowFromPoint(POINT pt);

    [DllImport("user32.dll")]
    public static extern IntPtr GetAncestor(IntPtr hWnd, uint gaFlags);

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }

    [StructLayout(LayoutKind.Sequential)]
    public struct POINT { public int X; public int Y; }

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

$GA_ROOT = 2
$pidTarget = $args[0]
$proc = Get-Process -Id $pidTarget -ErrorAction Stop
$mainHwnd = $proc.MainWindowHandle
Write-Output "mainHwnd=$mainHwnd"

$headerHwnd = [WinApiR]::FindChildByClass($mainHwnd, "SysHeader32")
Write-Output "headerHwnd=$headerHwnd"

$WM_COMMAND = 0x0111
$ID_OPTIONS_THEME_DARK = 32864
$ID_OPTIONS_THEME_LIGHT = 32865

function Send-Theme($id) {
    [WinApiR]::SendMessage($mainHwnd, $WM_COMMAND, [IntPtr]$id, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 500
}

function Ensure-Unobscured($sampleX, $sampleY, $maxTries) {
    for ($i = 0; $i -lt $maxTries; $i++) {
        [WinApiR]::SetForegroundWindow($mainHwnd) | Out-Null
        Start-Sleep -Milliseconds 300
        $fg = [WinApiR]::GetForegroundWindow()
        $pt = New-Object WinApiR+POINT
        $pt.X = $sampleX; $pt.Y = $sampleY
        $atPoint = [WinApiR]::WindowFromPoint($pt)
        $atPointRoot = [WinApiR]::GetAncestor($atPoint, $GA_ROOT)
        if ($fg -eq $mainHwnd -and $atPointRoot -eq $mainHwnd) {
            return $true
        }
        Write-Output "  retry $i : fg=$fg atPoint=$atPoint atPointRoot=$atPointRoot (want $mainHwnd)"
        Start-Sleep -Milliseconds 500
    }
    return $false
}

function Capture-AndSample($rect, $sampleAbsX, $sampleAbsY, $label, $path) {
    if (-not (Ensure-Unobscured $sampleAbsX $sampleAbsY 10)) {
        Write-Output "$label : COULD NOT CONFIRM UNOBSCURED WINDOW - skipping capture"
        return
    }
    $w = $rect.Right - $rect.Left
    $h = $rect.Bottom - $rect.Top
    $bmp = New-Object System.Drawing.Bitmap($w, $h)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($rect.Left, $rect.Top, 0, 0, (New-Object System.Drawing.Size($w, $h)))
    $g.Dispose()
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $relX = $sampleAbsX - $rect.Left
    $relY = $sampleAbsY - $rect.Top
    $c = $bmp.GetPixel($relX, $relY)
    Write-Output "$label : CONFIRMED unobscured. Pixel abs($sampleAbsX,$sampleAbsY) RGB=($($c.R),$($c.G),$($c.B))"
    $bmp.Dispose()
}

$outDir = "C:\dev\Intrasec\DebugViewPP\.superpowers\sdd\2026-09-11-dark-theme-phase2"

$hdrRect = New-Object WinApiR+RECT
[WinApiR]::GetWindowRect($headerHwnd, [ref]$hdrRect) | Out-Null
$midY = [int](($hdrRect.Top + $hdrRect.Bottom) / 2)
$sampleX = $hdrRect.Left + 15

Send-Theme $ID_OPTIONS_THEME_LIGHT
Capture-AndSample $hdrRect $sampleX $midY "LIGHT baseline" (Join-Path $outDir "robust-light.png")

Send-Theme $ID_OPTIONS_THEME_DARK
Capture-AndSample $hdrRect $sampleX $midY "DARK" (Join-Path $outDir "robust-dark.png")

Send-Theme $ID_OPTIONS_THEME_LIGHT
Capture-AndSample $hdrRect $sampleX $midY "LIGHT (retour)" (Join-Path $outDir "robust-light-after.png")

Write-Output "Done. PID=$pidTarget left running."
