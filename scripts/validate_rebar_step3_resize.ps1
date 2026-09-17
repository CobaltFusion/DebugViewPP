Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;

public class WinApi3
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
    public static extern bool MoveWindow(IntPtr hWnd, int X, int Y, int nWidth, int nHeight, bool bRepaint);

    [DllImport("user32.dll")]
    public static extern bool SetForegroundWindow(IntPtr hWnd);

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

$proc = Get-Process -Name "Debugviewpp" -ErrorAction SilentlyContinue | Select-Object -First 1
if ($null -eq $proc) { Write-Output "ERROR: Debugviewpp not running"; exit 1 }
$mainHwnd = $proc.MainWindowHandle
Write-Output "Attached to PID=$($proc.Id) hwnd=$mainHwnd"

$origRect = New-Object WinApi3+RECT
[WinApi3]::GetWindowRect($mainHwnd, [ref]$origRect) | Out-Null
$origW = $origRect.Right - $origRect.Left
$origH = $origRect.Bottom - $origRect.Top
Write-Output "Original rect: L=$($origRect.Left) T=$($origRect.Top) W=$origW H=$origH"

# Shrink to 70%
$newW = [int]($origW * 0.7)
$newH = [int]($origH * 0.7)
[WinApi3]::MoveWindow($mainHwnd, $origRect.Left, $origRect.Top, $newW, $newH, $true) | Out-Null
Start-Sleep -Milliseconds 500
Write-Output "Resized to 70%: W=$newW H=$newH"

# Restore to 100%
[WinApi3]::MoveWindow($mainHwnd, $origRect.Left, $origRect.Top, $origW, $origH, $true) | Out-Null
Start-Sleep -Milliseconds 500
Write-Output "Restored to 100%: W=$origW H=$origH"

# Re-locate ReBar/FilterBar and re-measure the same 2 zones
$IDC_QUICKFILTER_CLEAR = 322
$IDC_FIND_CLEAR = 319
$quickFilterClearHwnd = [WinApi3]::FindChildById($mainHwnd, $IDC_QUICKFILTER_CLEAR)
$findClearHwnd = [WinApi3]::FindChildById($mainHwnd, $IDC_FIND_CLEAR)
$filterBarHwnd = [WinApi3]::GetParent($quickFilterClearHwnd)
$findDlgHwnd = [WinApi3]::GetParent($findClearHwnd)
$rebarHwnd = [WinApi3]::GetParent($filterBarHwnd)

$rbRect = New-Object WinApi3+RECT
$fbRect = New-Object WinApi3+RECT
$fdRect = New-Object WinApi3+RECT
[WinApi3]::GetWindowRect($rebarHwnd, [ref]$rbRect) | Out-Null
[WinApi3]::GetWindowRect($filterBarHwnd, [ref]$fbRect) | Out-Null
[WinApi3]::GetWindowRect($findDlgHwnd, [ref]$fdRect) | Out-Null

Write-Output "Post-resize ReBar rect:     L=$($rbRect.Left) T=$($rbRect.Top) R=$($rbRect.Right) B=$($rbRect.Bottom)"
Write-Output "Post-resize FilterBar rect: L=$($fbRect.Left) T=$($fbRect.Top) R=$($fbRect.Right) B=$($fbRect.Bottom)"
Write-Output "Post-resize FindDlg rect:   L=$($fdRect.Left) T=$($fdRect.Top) R=$($fdRect.Right) B=$($fdRect.Bottom)"

[WinApi3]::SetForegroundWindow($mainHwnd) | Out-Null
Start-Sleep -Milliseconds 300
$rbWidth = $rbRect.Right - $rbRect.Left
$rbHeight = $rbRect.Bottom - $rbRect.Top
$bmp = New-Object System.Drawing.Bitmap($rbWidth, $rbHeight)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($rbRect.Left, $rbRect.Top, 0, 0, (New-Object System.Drawing.Size($rbWidth, $rbHeight)))
$g.Dispose()

$outDir = "C:\dev\Intrasec\DebugViewPP\scripts\validation_output"
$bmp.Save((Join-Path $outDir "rebar_dark_step3_postresize.png"), [System.Drawing.Imaging.ImageFormat]::Png)

function Sample-Zone($bmp, $rbRect, $zoneLeft, $zoneTop, $zoneRight, $zoneBottom, $label) {
    $relLeft = [Math]::Max(0, $zoneLeft - $rbRect.Left)
    $relTop = [Math]::Max(0, $zoneTop - $rbRect.Top)
    $relRight = [Math]::Min($bmp.Width, $zoneRight - $rbRect.Left)
    $relBottom = [Math]::Min($bmp.Height, $zoneBottom - $rbRect.Top)
    if ($relRight -le $relLeft -or $relBottom -le $relTop) {
        Write-Output "$label : INVALID ZONE"
        return
    }
    $values = New-Object System.Collections.Generic.List[int]
    for ($y = $relTop; $y -lt $relBottom; $y++) {
        for ($x = $relLeft; $x -lt $relRight; $x++) {
            $c = $bmp.GetPixel($x, $y)
            $values.Add([int](($c.R + $c.G + $c.B) / 3)) | Out-Null
        }
    }
    $sorted = $values | Sort-Object
    Write-Output "$label : n=$($sorted.Count) min=$($sorted[0]) max=$($sorted[$sorted.Count-1]) median=$($sorted[[int]($sorted.Count/2)])"
}

Write-Output ""
Write-Output "=== Post-resize Zone 1: marge au-dessus FilterBar ==="
Sample-Zone $bmp $rbRect $fbRect.Left ($fbRect.Top - 3) $fbRect.Right $fbRect.Top "Marge au-dessus FilterBar (post-resize)"

Write-Output ""
Write-Output "=== Post-resize Zone 2: gouttiere legende Filter ==="
Sample-Zone $bmp $rbRect $fdRect.Right $fbRect.Top $fbRect.Left $fbRect.Bottom "Gouttiere legende Filter (post-resize)"

$bmp.Dispose()
Write-Output ""
Write-Output "Done."
