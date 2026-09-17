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

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT
    {
        public int Left;
        public int Top;
        public int Right;
        public int Bottom;
    }

    public static IntPtr FindChildById(IntPtr parent, int id)
    {
        IntPtr found = IntPtr.Zero;
        EnumChildProc proc = (hWnd, lParam) =>
        {
            if (GetDlgCtrlID(hWnd) == id)
            {
                found = hWnd;
                return false;
            }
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

Get-Process -Name "Debugviewpp" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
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
if ($mainHwnd -eq [IntPtr]::Zero) {
    Write-Output "ERROR: could not find main window handle"
    exit 1
}
Write-Output "Main window handle: $mainHwnd  PID=$($proc.Id)"

$WM_COMMAND = 0x0111
$ID_OPTIONS_THEME_DARK = 32864
$ID_OPTIONS_THEME_LIGHT = 32865

function Send-ThemeCommand($hwnd, $id) {
    [WinApi]::SendMessage($hwnd, $WM_COMMAND, [IntPtr]$id, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Milliseconds 800
}

Send-ThemeCommand $mainHwnd $ID_OPTIONS_THEME_DARK

$IDC_QUICKFILTER_CLEAR = 322
$IDC_FIND_CLEAR = 319

$quickFilterClearHwnd = [WinApi]::FindChildById($mainHwnd, $IDC_QUICKFILTER_CLEAR)
$findClearHwnd = [WinApi]::FindChildById($mainHwnd, $IDC_FIND_CLEAR)

if ($quickFilterClearHwnd -eq [IntPtr]::Zero -or $findClearHwnd -eq [IntPtr]::Zero) {
    Write-Output "ERROR: could not locate FilterBar/FindDlg controls (quickFilterClear=$quickFilterClearHwnd findClear=$findClearHwnd)"
    exit 1
}

$filterBarHwnd = [WinApi]::GetParent($quickFilterClearHwnd)
$findDlgHwnd = [WinApi]::GetParent($findClearHwnd)
$rebarHwnd = [WinApi]::GetParent($filterBarHwnd)
$rebarHwnd2 = [WinApi]::GetParent($findDlgHwnd)

Write-Output "FilterBar hwnd: $filterBarHwnd (class $([WinApi]::ClassNameOf($filterBarHwnd)))"
Write-Output "FindDlg hwnd:   $findDlgHwnd (class $([WinApi]::ClassNameOf($findDlgHwnd)))"
Write-Output "ReBar hwnd (via FilterBar): $rebarHwnd (class $([WinApi]::ClassNameOf($rebarHwnd)))"
Write-Output "ReBar hwnd (via FindDlg):   $rebarHwnd2 (class $([WinApi]::ClassNameOf($rebarHwnd2)))"

if ($rebarHwnd -ne $rebarHwnd2) {
    Write-Output "WARNING: ReBar hwnd mismatch between FilterBar and FindDlg parent chains"
}

$rbRect = New-Object WinApi+RECT
$fbRect = New-Object WinApi+RECT
$fdRect = New-Object WinApi+RECT
[WinApi]::GetWindowRect($rebarHwnd, [ref]$rbRect) | Out-Null
[WinApi]::GetWindowRect($filterBarHwnd, [ref]$fbRect) | Out-Null
[WinApi]::GetWindowRect($findDlgHwnd, [ref]$fdRect) | Out-Null

Write-Output "ReBar rect:     L=$($rbRect.Left) T=$($rbRect.Top) R=$($rbRect.Right) B=$($rbRect.Bottom)"
Write-Output "FilterBar rect: L=$($fbRect.Left) T=$($fbRect.Top) R=$($fbRect.Right) B=$($fbRect.Bottom)"
Write-Output "FindDlg rect:   L=$($fdRect.Left) T=$($fdRect.Top) R=$($fdRect.Right) B=$($fdRect.Bottom)"

# Real on-screen capture of the full ReBar rect
[WinApi]::SetForegroundWindow($mainHwnd) | Out-Null
Start-Sleep -Milliseconds 300
$rbWidth = $rbRect.Right - $rbRect.Left
$rbHeight = $rbRect.Bottom - $rbRect.Top
$bmp = New-Object System.Drawing.Bitmap($rbWidth, $rbHeight)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($rbRect.Left, $rbRect.Top, 0, 0, (New-Object System.Drawing.Size($rbWidth, $rbHeight)))
$g.Dispose()

$outDir = "C:\dev\Intrasec\DebugViewPP\scripts\validation_output"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$bmp.Save((Join-Path $outDir "rebar_dark_step2.png"), [System.Drawing.Imaging.ImageFormat]::Png)

function Sample-Zone($bmp, $rbRect, $zoneLeft, $zoneTop, $zoneRight, $zoneBottom, $label) {
    $relLeft = $zoneLeft - $rbRect.Left
    $relTop = $zoneTop - $rbRect.Top
    $relRight = $zoneRight - $rbRect.Left
    $relBottom = $zoneBottom - $rbRect.Top
    if ($relLeft -lt 0) { $relLeft = 0 }
    if ($relTop -lt 0) { $relTop = 0 }
    if ($relRight -gt $bmp.Width) { $relRight = $bmp.Width }
    if ($relBottom -gt $bmp.Height) { $relBottom = $bmp.Height }
    if ($relRight -le $relLeft -or $relBottom -le $relTop) {
        Write-Output "$label : INVALID ZONE (rel L=$relLeft T=$relTop R=$relRight B=$relBottom)"
        return
    }
    $values = New-Object System.Collections.Generic.List[int]
    for ($y = $relTop; $y -lt $relBottom; $y++) {
        for ($x = $relLeft; $x -lt $relRight; $x++) {
            $c = $bmp.GetPixel($x, $y)
            $lum = [int](($c.R + $c.G + $c.B) / 3)
            $values.Add($lum) | Out-Null
        }
    }
    $sorted = $values | Sort-Object
    $median = $sorted[[int]($sorted.Count / 2)]
    $min = $sorted[0]
    $max = $sorted[$sorted.Count - 1]
    Write-Output "$label : zone(rel) L=$relLeft T=$relTop R=$relRight B=$relBottom  n=$($sorted.Count)  min=$min max=$max median=$median"
}

Write-Output ""
Write-Output "=== Zone 1: marge ReBar au-dessus de la ligne FilterBar ==="
Sample-Zone $bmp $rbRect $fbRect.Left ($fbRect.Top - 3) $fbRect.Right $fbRect.Top "Marge au-dessus FilterBar"

Write-Output ""
Write-Output "=== Zone 2: gouttiere legende 'Filter:' (entre FindDlg et FilterBar) ==="
Sample-Zone $bmp $rbRect $fdRect.Right $fbRect.Top $fbRect.Left $fbRect.Bottom "Gouttiere legende Filter"

$bmp.Dispose()

Write-Output ""
Write-Output "Done. Image saved in $outDir\rebar_dark_step2.png"
Write-Output "Process ID: $($proc.Id) (left running)"
