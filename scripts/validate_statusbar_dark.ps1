Add-Type -AssemblyName System.Windows.Forms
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

    [DllImport("user32.dll", CharSet = CharSet.Auto)]
    public static extern int GetClassName(IntPtr hWnd, StringBuilder lpClassName, int nMaxCount);

    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern IntPtr SendMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern IntPtr SendMessage(IntPtr hWnd, uint Msg, int wParam, ref RECT lParam);

    [DllImport("user32.dll")]
    public static extern bool SetForegroundWindow(IntPtr hWnd);

    [DllImport("user32.dll")]
    public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);

    [DllImport("user32.dll")]
    public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT
    {
        public int Left;
        public int Top;
        public int Right;
        public int Bottom;
    }

    public static List<IntPtr> FindChildrenByClass(IntPtr parent, string className)
    {
        var result = new List<IntPtr>();
        EnumChildProc proc = (hWnd, lParam) =>
        {
            StringBuilder sb = new StringBuilder(256);
            GetClassName(hWnd, sb, sb.Capacity);
            if (sb.ToString() == className)
                result.Add(hWnd);
            return true;
        };
        EnumChildWindows(parent, proc, IntPtr.Zero);
        return result;
    }
}
"@

$exePath = "C:\dev\Intrasec\DebugViewPP\bin\Release\Debugviewpp.exe"

# Kill any existing instance
Get-Process -Name "Debugviewpp" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500

$proc = Start-Process -FilePath $exePath -PassThru
Start-Sleep -Seconds 2

# Find main window handle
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

Write-Output "Main window handle: $mainHwnd"

# WM_COMMAND = 0x0111, ID_OPTIONS_THEME_DARK = 32864
$WM_COMMAND = 0x0111
$ID_OPTIONS_THEME_DARK = 32864
$ID_OPTIONS_THEME_LIGHT = 32865

function Send-ThemeCommand($hwnd, $id) {
    [WinApi]::SendMessage($hwnd, $WM_COMMAND, [IntPtr]$id, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 800
}

function Capture-Window($hwnd, $outPath) {
    $rect = New-Object WinApi+RECT
    $ok = [WinApi]::GetWindowRect($hwnd, [ref]$rect)
    $width = $rect.Right - $rect.Left
    $height = $rect.Bottom - $rect.Top
    if (-not $ok -or $width -le 0 -or $height -le 0) {
        Write-Output "  Capture-Window FAILED: GetWindowRect ok=$ok rect=L$($rect.Left),T$($rect.Top),R$($rect.Right),B$($rect.Bottom)"
        return $null
    }
    $bmp = New-Object System.Drawing.Bitmap($width, $height)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    [WinApi]::PrintWindow($hwnd, $hdc, 2) | Out-Null  # PW_RENDERFULLCONTENT = 2
    $g.ReleaseHdc($hdc)
    $g.Dispose()
    $bmp.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)
    return $bmp
}

function Capture-WindowBitBlt($hwnd, $outPath) {
    [WinApi]::SetForegroundWindow($hwnd) | Out-Null
    Start-Sleep -Milliseconds 300
    $rect = New-Object WinApi+RECT
    $ok = [WinApi]::GetWindowRect($hwnd, [ref]$rect)
    $width = $rect.Right - $rect.Left
    $height = $rect.Bottom - $rect.Top
    if (-not $ok -or $width -le 0 -or $height -le 0) {
        Write-Output "  Capture-WindowBitBlt FAILED: GetWindowRect ok=$ok rect=L$($rect.Left),T$($rect.Top),R$($rect.Right),B$($rect.Bottom)"
        return $null
    }
    $bmp = New-Object System.Drawing.Bitmap($width, $height)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($rect.Left, $rect.Top, 0, 0, (New-Object System.Drawing.Size($width, $height)))
    $g.Dispose()
    $bmp.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)
    return $bmp
}

# Force DARK theme
Send-ThemeCommand $mainHwnd $ID_OPTIONS_THEME_DARK

# Find status bar
$statusBars = [WinApi]::FindChildrenByClass($mainHwnd, "WTL_MultiPaneStatusBar")
if ($statusBars.Count -eq 0) {
    Write-Output "ERROR: no status bar found"
    exit 1
}
$statusBarHwnd = $statusBars[0]
Write-Output "Status bar handle: $statusBarHwnd"

$sbRect = New-Object WinApi+RECT
[WinApi]::GetWindowRect($statusBarHwnd, [ref]$sbRect) | Out-Null
Write-Output "Status bar rect: Left=$($sbRect.Left) Top=$($sbRect.Top) Right=$($sbRect.Right) Bottom=$($sbRect.Bottom)"

# NOTE: SB_GETRECT cannot be used cross-process here — it writes the RECT into a
# pointer that must be valid in the TARGET process's address space, not the caller's
# (SendMessage does not marshal out-pointers across process boundaries without shared
# memory / WM_COPYDATA). Verified empirically: all 5 panes returned (0,0,0,0).
# Falling back to the documented alternative: divide the status bar width evenly,
# since its 5 panes are laid out left-to-right.
$sbWidthTotal = $sbRect.Right - $sbRect.Left
$sbHeightTotal = $sbRect.Bottom - $sbRect.Top
$paneCount = 5
$paneRects = @()
for ($i = 0; $i -lt $paneCount; $i++) {
    $r = New-Object WinApi+RECT
    $r.Left = [int]($sbWidthTotal * $i / $paneCount)
    $r.Right = [int]($sbWidthTotal * ($i + 1) / $paneCount)
    $r.Top = 0
    $r.Bottom = $sbHeightTotal
    $paneRects += $r
    Write-Output "Pane $i rect (approx, equal-division, client-relative): Left=$($r.Left) Top=$($r.Top) Right=$($r.Right) Bottom=$($r.Bottom)"
}

$outDir = "C:\dev\Intrasec\DebugViewPP\scripts\validation_output"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

# Capture DARK via PrintWindow (full main window)
$bmpDarkPW = Capture-Window $mainHwnd (Join-Path $outDir "dark_printwindow.png")
# Capture DARK via BitBlt (full screen region of window)
$bmpDarkBB = Capture-WindowBitBlt $mainHwnd (Join-Path $outDir "dark_bitblt.png")

Write-Output "DARK captures saved."

# Toggle to LIGHT and verify no regression
Send-ThemeCommand $mainHwnd $ID_OPTIONS_THEME_LIGHT
$bmpLightPW = Capture-Window $mainHwnd (Join-Path $outDir "light_printwindow.png")
$bmpLightBB = Capture-WindowBitBlt $mainHwnd (Join-Path $outDir "light_bitblt.png")
Write-Output "LIGHT captures saved."

# Toggle back to DARK for final state
Send-ThemeCommand $mainHwnd $ID_OPTIONS_THEME_DARK
$bmpDark2PW = Capture-Window $mainHwnd (Join-Path $outDir "dark2_printwindow.png")
Write-Output "DARK (2nd) capture saved."

# ---- Pixel sampling function ----
function Sample-Pixel($bmp, $x, $y) {
    if ($null -eq $bmp) { return "NULL_BITMAP" }
    if ($x -lt 0 -or $y -lt 0 -or $x -ge $bmp.Width -or $y -ge $bmp.Height) {
        return "OUT_OF_BOUNDS"
    }
    $c = $bmp.GetPixel($x, $y)
    return "R=$($c.R) G=$($c.G) B=$($c.B)"
}

# Window-relative offset of status bar top-left
$offsetX = $sbRect.Left - $sbRect.Left  # will recompute using main window origin below
$mainRect = New-Object WinApi+RECT
[WinApi]::GetWindowRect($mainHwnd, [ref]$mainRect) | Out-Null

$sbRelX = $sbRect.Left - $mainRect.Left
$sbRelY = $sbRect.Top - $mainRect.Top
$sbWidth = $sbRect.Right - $sbRect.Left
$sbHeight = $sbRect.Bottom - $sbRect.Top

Write-Output ""
Write-Output "=== DARK (PrintWindow) background samples across width ==="
Write-Output "StatusBar relative to main window: X=$sbRelX Y=$sbRelY W=$sbWidth H=$sbHeight"
$bgY = $sbRelY + [int]($sbHeight / 2)
for ($frac = 0.05; $frac -le 0.95; $frac += 0.15) {
    $x = $sbRelX + [int]($sbWidth * $frac)
    Write-Output "  bg @ frac=$frac (x=$x,y=$bgY): $(Sample-Pixel $bmpDarkPW $x $bgY)"
}

Write-Output ""
Write-Output "=== DARK (PrintWindow) per-pane text-area sampling ==="
for ($i = 0; $i -lt 5; $i++) {
    $r = $paneRects[$i]
    $paneRelLeft = $sbRelX + $r.Left
    $paneRelTop = $sbRelY + $r.Top
    $paneRelRight = $sbRelX + $r.Right
    $paneRelBottom = $sbRelY + $r.Bottom
    $centerY = [int](($paneRelTop + $paneRelBottom) / 2)
    Write-Output "-- Pane $i (rel rect L=$paneRelLeft T=$paneRelTop R=$paneRelRight B=$paneRelBottom) --"
    # sample multiple x positions across the pane width to catch text glyphs
    $paneWidth = $paneRelRight - $paneRelLeft
    $samples = @()
    for ($fx = 0.1; $fx -le 0.9; $fx += 0.1) {
        $x = $paneRelLeft + [int]($paneWidth * $fx)
        $px = Sample-Pixel $bmpDarkPW $x $centerY
        $samples += $px
    }
    Write-Output "   samples: $($samples -join ' | ')"
}

Write-Output ""
Write-Output "=== DARK (BitBlt) cross-check: background + pane0 text ==="
for ($frac = 0.05; $frac -le 0.95; $frac += 0.15) {
    $x = $sbRelX + [int]($sbWidth * $frac)
    Write-Output "  bg @ frac=$frac (x=$x,y=$bgY): $(Sample-Pixel $bmpDarkBB $x $bgY)"
}
$r0 = $paneRects[0]
$p0Left = $sbRelX + $r0.Left
$p0Right = $sbRelX + $r0.Right
$p0CenterY = [int]($sbRelY + ($r0.Top + $r0.Bottom) / 2)
$p0Width = $p0Right - $p0Left
$p0samples = @()
for ($fx = 0.1; $fx -le 0.9; $fx += 0.1) {
    $x = $p0Left + [int]($p0Width * $fx)
    $p0samples += (Sample-Pixel $bmpDarkBB $x $p0CenterY)
}
Write-Output "  pane0 text samples (BitBlt): $($p0samples -join ' | ')"

Write-Output ""
Write-Output "=== LIGHT (PrintWindow) background samples (regression check) ==="
for ($frac = 0.05; $frac -le 0.95; $frac += 0.15) {
    $x = $sbRelX + [int]($sbWidth * $frac)
    Write-Output "  bg @ frac=$frac (x=$x,y=$bgY): $(Sample-Pixel $bmpLightPW $x $bgY)"
}

Write-Output ""
Write-Output "=== DARK (2nd toggle, PrintWindow) background samples ==="
for ($frac = 0.05; $frac -le 0.95; $frac += 0.15) {
    $x = $sbRelX + [int]($sbWidth * $frac)
    Write-Output "  bg @ frac=$frac (x=$x,y=$bgY): $(Sample-Pixel $bmpDark2PW $x $bgY)"
}

foreach ($b in @($bmpDarkPW, $bmpDarkBB, $bmpLightPW, $bmpLightBB, $bmpDark2PW)) {
    if ($null -ne $b) { $b.Dispose() }
}

Write-Output ""
Write-Output "Done. Images saved in $outDir"
Write-Output "Process ID: $($proc.Id)"
