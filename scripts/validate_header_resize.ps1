Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;

public class WinApiS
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

    [DllImport("user32.dll")]
    public static extern bool MoveWindow(IntPtr hWnd, int X, int Y, int nWidth, int nHeight, bool bRepaint);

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
$headerHwnd = [WinApiS]::FindChildByClass($mainHwnd, "SysHeader32")
Write-Output "mainHwnd=$mainHwnd headerHwnd=$headerHwnd"

$WM_COMMAND = 0x0111
$ID_OPTIONS_THEME_DARK = 32864
function Send-Theme($id) {
    [WinApiS]::SendMessage($mainHwnd, $WM_COMMAND, [IntPtr]$id, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 500
}

function Ensure-Unobscured($sampleX, $sampleY, $maxTries) {
    for ($i = 0; $i -lt $maxTries; $i++) {
        [WinApiS]::SetForegroundWindow($mainHwnd) | Out-Null
        Start-Sleep -Milliseconds 300
        $fg = [WinApiS]::GetForegroundWindow()
        $pt = New-Object WinApiS+POINT
        $pt.X = $sampleX; $pt.Y = $sampleY
        $atPoint = [WinApiS]::WindowFromPoint($pt)
        $atPointRoot = [WinApiS]::GetAncestor($atPoint, $GA_ROOT)
        if ($fg -eq $mainHwnd -and $atPointRoot -eq $mainHwnd) { return $true }
        Start-Sleep -Milliseconds 500
    }
    return $false
}

function Capture-AndSample($rect, $sampleAbsX, $sampleAbsY, $label, $path) {
    if (-not (Ensure-Unobscured $sampleAbsX $sampleAbsY 10)) {
        Write-Output "$label : COULD NOT CONFIRM UNOBSCURED WINDOW - skipping"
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
    Write-Output "$label : RGB=($($c.R),$($c.G),$($c.B))"
    $bmp.Dispose()
}

$outDir = "C:\dev\Intrasec\DebugViewPP\.superpowers\sdd\2026-09-11-dark-theme-phase2"

Send-Theme $ID_OPTIONS_THEME_DARK

# ---- Column 0 (Bookmark, width 20) resize block test (HDN_BEGINTRACK -> BlockColumn0) ----
Write-Output "=== Test HDN_BEGINTRACK / BlockColumn0 (colonne 0 = Bookmark, doit rester bloquee) ==="

$hdrRect = New-Object WinApiS+RECT
[WinApiS]::GetWindowRect($headerHwnd, [ref]$hdrRect) | Out-Null
$midY = [int](($hdrRect.Top + $hdrRect.Bottom) / 2)
$dragXClient = 20   # separateur entre colonne 0 (Bookmark, 20px) et colonne 1 (Line)
$dragYClient = $midY - $hdrRect.Top

$WM_LBUTTONDOWN = 0x0201
$WM_MOUSEMOVE = 0x0200
$WM_LBUTTONUP = 0x0202
$MK_LBUTTON = 0x0001
function MakeLParam($x, $y) { return [IntPtr]((($y -band 0xFFFF) -shl 16) -bor ($x -band 0xFFFF)) }

[WinApiS]::SendMessage($headerHwnd, $WM_LBUTTONDOWN, [IntPtr]$MK_LBUTTON, (MakeLParam $dragXClient $dragYClient)) | Out-Null
Start-Sleep -Milliseconds 100
[WinApiS]::SendMessage($headerHwnd, $WM_MOUSEMOVE, [IntPtr]$MK_LBUTTON, (MakeLParam ($dragXClient+40) $dragYClient)) | Out-Null
Start-Sleep -Milliseconds 100
[WinApiS]::SendMessage($headerHwnd, $WM_LBUTTONUP, [IntPtr]0, (MakeLParam ($dragXClient+40) $dragYClient)) | Out-Null
Start-Sleep -Milliseconds 400

Capture-AndSample $hdrRect ($hdrRect.Left+15) $midY "Apres tentative drag colonne 0 (doit etre bloque, fond toujours sombre)" (Join-Path $outDir "resize-col0-blocked.png")

# ---- Column 1 (Line) resize test — should succeed normally ----
Write-Output "=== Test redimensionnement colonne 1 (Line, doit fonctionner normalement) ==="
$dragXClient2 = 80  # approx separator between Line and Time columns
[WinApiS]::SendMessage($headerHwnd, $WM_LBUTTONDOWN, [IntPtr]$MK_LBUTTON, (MakeLParam $dragXClient2 $dragYClient)) | Out-Null
Start-Sleep -Milliseconds 100
[WinApiS]::SendMessage($headerHwnd, $WM_MOUSEMOVE, [IntPtr]$MK_LBUTTON, (MakeLParam ($dragXClient2+30) $dragYClient)) | Out-Null
Start-Sleep -Milliseconds 100
[WinApiS]::SendMessage($headerHwnd, $WM_LBUTTONUP, [IntPtr]0, (MakeLParam ($dragXClient2+30) $dragYClient)) | Out-Null
Start-Sleep -Milliseconds 400

Capture-AndSample $hdrRect ($hdrRect.Left+15) $midY "Apres redimensionnement colonne 1 (fond doit rester sombre, pas de zone claire)" (Join-Path $outDir "resize-col1-after.png")

# ---- Window resize test ----
Write-Output "=== Test redimensionnement fenetre principale ==="
$mwRect = New-Object WinApiS+RECT
[WinApiS]::GetWindowRect($mainHwnd, [ref]$mwRect) | Out-Null
[WinApiS]::MoveWindow($mainHwnd, $mwRect.Left, $mwRect.Top, ($mwRect.Right-$mwRect.Left)+250, ($mwRect.Bottom-$mwRect.Top), $true) | Out-Null
Start-Sleep -Milliseconds 500
[WinApiS]::GetWindowRect($headerHwnd, [ref]$hdrRect) | Out-Null
Capture-AndSample $hdrRect ($hdrRect.Right-15) $midY "Extreme droite apres agrandissement fenetre (+250px)" (Join-Path $outDir "resize-window-after.png")

# revert
[WinApiS]::MoveWindow($mainHwnd, $mwRect.Left, $mwRect.Top, ($mwRect.Right-$mwRect.Left), ($mwRect.Bottom-$mwRect.Top), $true) | Out-Null
Start-Sleep -Milliseconds 300

Write-Output "Done. PID=$pidTarget left running."
