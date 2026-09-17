Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;
using System.Collections.Generic;

public class WinApi
{
    public delegate bool EnumChildProc(IntPtr hWnd, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern bool EnumChildWindows(IntPtr hwndParent, EnumChildProc lpEnumFunc, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern int GetDlgCtrlID(IntPtr hWnd);

    [DllImport("user32.dll")]
    public static extern IntPtr GetParent(IntPtr hWnd);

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
    public struct RECT
    {
        public int Left;
        public int Top;
        public int Right;
        public int Bottom;
    }

    public static IntPtr FindChildByClass(IntPtr parent, string className)
    {
        IntPtr found = IntPtr.Zero;
        EnumChildProc proc = (hWnd, lParam) =>
        {
            if (ClassNameOf(hWnd) == className)
            {
                found = hWnd;
                return false;
            }
            return true;
        };
        EnumChildWindows(parent, proc, IntPtr.Zero);
        return found;
    }

    public static List<IntPtr> FindAllChildrenByClass(IntPtr parent, string className)
    {
        List<IntPtr> results = new List<IntPtr>();
        EnumChildProc proc = (hWnd, lParam) =>
        {
            if (ClassNameOf(hWnd) == className)
            {
                results.Add(hWnd);
            }
            return true;
        };
        EnumChildWindows(parent, proc, IntPtr.Zero);
        return results;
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
if ($mainHwnd -eq [IntPtr]::Zero) {
    Write-Output "ERROR: could not find main window handle"
    exit 1
}
Write-Output "Main window handle: $mainHwnd  PID=$($proc.Id)"

function Assert-Foreground($hwnd, $context) {
    $fg = [WinApi]::GetForegroundWindow()
    if ($fg -ne $hwnd) {
        Write-Output "WARNING at '$context': foreground window ($fg) is not our target ($hwnd). Attempting SetForegroundWindow on OUR OWN window only."
        [WinApi]::SetForegroundWindow($hwnd) | Out-Null
        Start-Sleep -Milliseconds 300
        $fg2 = [WinApi]::GetForegroundWindow()
        if ($fg2 -ne $hwnd) {
            throw "Foreground window mismatch persists at '$context' - aborting to avoid interfering with another window."
        }
    }
}

$WM_COMMAND = 0x0111
$ID_OPTIONS_THEME_DARK = 32864
$ID_OPTIONS_THEME_LIGHT = 32865

function Send-ThemeCommand($hwnd, $id, $context) {
    Assert-Foreground $hwnd $context
    [WinApi]::SendMessage($hwnd, $WM_COMMAND, [IntPtr]$id, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 800
}

# Locate the ListView (SysListView32) and its header (SysHeader32) child window.
$listViewHwnd = [WinApi]::FindChildByClass($mainHwnd, "WTL_CDoubleBufferListViewCtrl")
if ($listViewHwnd -eq [IntPtr]::Zero) {
    # Fallback: standard listview class name if superclass registration differs
    $listViewHwnd = [WinApi]::FindChildByClass($mainHwnd, "SysListView32")
}
Write-Output "ListView hwnd candidate: $listViewHwnd (class $([WinApi]::ClassNameOf($listViewHwnd)))"

$headerHwnd = [IntPtr]::Zero
if ($listViewHwnd -ne [IntPtr]::Zero) {
    $headerHwnd = [WinApi]::FindChildByClass($listViewHwnd, "SysHeader32")
}
if ($headerHwnd -eq [IntPtr]::Zero) {
    # Header may be a direct/indirect descendant somewhere under mainHwnd; search broadly
    $headerHwnd = [WinApi]::FindChildByClass($mainHwnd, "SysHeader32")
}
if ($headerHwnd -eq [IntPtr]::Zero) {
    Write-Output "ERROR: could not locate SysHeader32 (column header) window"
    exit 1
}
Write-Output "Header hwnd: $headerHwnd (class $([WinApi]::ClassNameOf($headerHwnd)))"

$hdrRect = New-Object WinApi+RECT
[WinApi]::GetWindowRect($headerHwnd, [ref]$hdrRect) | Out-Null
Write-Output "Header rect: L=$($hdrRect.Left) T=$($hdrRect.Top) R=$($hdrRect.Right) B=$($hdrRect.Bottom)"

function Capture-Rect($rect, $path) {
    Assert-Foreground $mainHwnd "Capture-Rect:$path"
    $w = $rect.Right - $rect.Left
    $h = $rect.Bottom - $rect.Top
    $bmp = New-Object System.Drawing.Bitmap($w, $h)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($rect.Left, $rect.Top, 0, 0, (New-Object System.Drawing.Size($w, $h)))
    $g.Dispose()
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    return $bmp
}

function Sample-Pixel($bmp, $rect, $absX, $absY, $label) {
    $relX = $absX - $rect.Left
    $relY = $absY - $rect.Top
    if ($relX -lt 0 -or $relY -lt 0 -or $relX -ge $bmp.Width -or $relY -ge $bmp.Height) {
        Write-Output "$label : OUT OF BOUNDS (rel $relX,$relY)"
        return
    }
    $c = $bmp.GetPixel($relX, $relY)
    Write-Output "$label : abs($absX,$absY) rel($relX,$relY) RGB=($($c.R),$($c.G),$($c.B))"
}

# ---- LIGHT baseline (app starts in whatever theme was last saved; force Light explicitly) ----
Send-ThemeCommand $mainHwnd $ID_OPTIONS_THEME_LIGHT "force-light-baseline"
$bmpLight = Capture-Rect $hdrRect (Join-Path $outDir "header-light-baseline.png")
Write-Output ""
Write-Output "=== LIGHT baseline ==="
$midY = [int](($hdrRect.Bottom - $hdrRect.Top) / 2) + $hdrRect.Top
Sample-Pixel $bmpLight $hdrRect ($hdrRect.Left + 15) $midY "Fond header (zone vide gauche)"
$bmpLight.Dispose()

# ---- DARK ----
Send-ThemeCommand $mainHwnd $ID_OPTIONS_THEME_DARK "switch-to-dark"
$bmpDark = Capture-Rect $hdrRect (Join-Path $outDir "header-dark.png")
Write-Output ""
Write-Output "=== DARK ==="
Sample-Pixel $bmpDark $hdrRect ($hdrRect.Left + 15) $midY "Fond header (zone vide gauche)"

# Sample a horizontal line to find text glyph luminance under first column label
Write-Output "Scan ligne texte (luminance) sous le premier label de colonne, x=$($hdrRect.Left+5)..$($hdrRect.Left+60):"
$lums = @()
for ($x = 5; $x -lt 60; $x++) {
    $c = $bmpDark.GetPixel($x, [int](($hdrRect.Bottom-$hdrRect.Top)/2))
    $lum = [int](($c.R + $c.G + $c.B)/3)
    $lums += $lum
}
Write-Output ("min={0} max={1}" -f ($lums | Measure-Object -Minimum).Minimum, ($lums | Measure-Object -Maximum).Maximum)
$bmpDark.Dispose()

# ---- Column resize test: drag first visible separator ----
Assert-Foreground $mainHwnd "before-resize-drag"
$dragY = $midY
$dragX = $hdrRect.Left + 40
Write-Output ""
Write-Output "=== Redimensionnement colonne (drag separateur) ==="
Write-Output "Drag start at screen ($dragX,$dragY)"

# ---- Window resize test ----
$mwRect = New-Object WinApi+RECT
[WinApi]::GetWindowRect($mainHwnd, [ref]$mwRect) | Out-Null
$newW = ($mwRect.Right - $mwRect.Left) + 200
$newH = ($mwRect.Bottom - $mwRect.Top)
[WinApi]::MoveWindow($mainHwnd, $mwRect.Left, $mwRect.Top, $newW, $newH, $true) | Out-Null
Start-Sleep -Milliseconds 500
[WinApi]::GetWindowRect($headerHwnd, [ref]$hdrRect) | Out-Null
$bmpResize = Capture-Rect $hdrRect (Join-Path $outDir "header-dark-afterresize.png")
Write-Output ""
Write-Output "=== DARK apres resize fenetre (+200px largeur) ==="
$midY2 = [int](($hdrRect.Bottom - $hdrRect.Top) / 2) + $hdrRect.Top
Sample-Pixel $bmpResize $hdrRect ($hdrRect.Right - 15) $midY2 "Fond header, extreme droite (nouvelle zone apres resize)"
$bmpResize.Dispose()

# revert size
[WinApi]::MoveWindow($mainHwnd, $mwRect.Left, $mwRect.Top, ($mwRect.Right-$mwRect.Left), ($mwRect.Bottom-$mwRect.Top), $true) | Out-Null
Start-Sleep -Milliseconds 300

# ---- back to LIGHT to confirm no regression ----
Send-ThemeCommand $mainHwnd $ID_OPTIONS_THEME_LIGHT "back-to-light"
[WinApi]::GetWindowRect($headerHwnd, [ref]$hdrRect) | Out-Null
$bmpLight2 = Capture-Rect $hdrRect (Join-Path $outDir "header-light-afterswitch.png")
Write-Output ""
Write-Output "=== LIGHT (retour) ==="
$midY3 = [int](($hdrRect.Bottom - $hdrRect.Top) / 2) + $hdrRect.Top
Sample-Pixel $bmpLight2 $hdrRect ($hdrRect.Left + 15) $midY3 "Fond header (zone vide gauche)"
$bmpLight2.Dispose()

Write-Output ""
Write-Output "Done. PID=$($proc.Id) left running for further inspection if needed."
