Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;

public class WinApi4
{
    [DllImport("user32.dll", CharSet = CharSet.Auto)]
    public static extern int GetWindowText(IntPtr hWnd, StringBuilder lpString, int nMaxCount);

    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);

    [DllImport("user32.dll")]
    public static extern bool SetForegroundWindow(IntPtr hWnd);

    [DllImport("user32.dll", SetLastError = true)]
    public static extern IntPtr SendMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
}
"@

$proc = Get-Process -Name "Debugviewpp" -ErrorAction SilentlyContinue | Select-Object -First 1
if ($null -eq $proc) { Write-Output "ERROR: Debugviewpp not running"; exit 1 }
$mainHwnd = $proc.MainWindowHandle
$sb = New-Object System.Text.StringBuilder 512
[WinApi4]::GetWindowText($mainHwnd, $sb, 512) | Out-Null
Write-Output "Main window title: $($sb.ToString())"

$WM_COMMAND = 0x0111
$ID_LOG_GLOBAL = 32785
# Ensure Win32 global capture is ON
[WinApi4]::SendMessage($mainHwnd, $WM_COMMAND, [IntPtr]$ID_LOG_GLOBAL, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 500
$sb2 = New-Object System.Text.StringBuilder 512
[WinApi4]::GetWindowText($mainHwnd, $sb2, 512) | Out-Null
Write-Output "Main window title after toggling capture: $($sb2.ToString())"

# Launch two independent DbgMsgSrc.exe -3 (endless test) processes
$exe = "C:\dev\Intrasec\DebugViewPP\bin\Release\DbgMsgSrc.exe"
$p1 = Start-Process -FilePath $exe -ArgumentList "-3" -PassThru
Start-Sleep -Milliseconds 300
$p2 = Start-Process -FilePath $exe -ArgumentList "-3" -PassThru
Write-Output "Started DbgMsgSrc PID1=$($p1.Id) PID2=$($p2.Id)"

Start-Sleep -Seconds 2

[WinApi4]::SetForegroundWindow($mainHwnd) | Out-Null
Start-Sleep -Milliseconds 300
$rect = New-Object WinApi4+RECT
[WinApi4]::GetWindowRect($mainHwnd, [ref]$rect) | Out-Null
$w = $rect.Right - $rect.Left
$h = $rect.Bottom - $rect.Top
$bmp = New-Object System.Drawing.Bitmap($w, $h)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($rect.Left, $rect.Top, 0, 0, (New-Object System.Drawing.Size($w, $h)))
$g.Dispose()

$outDir = "C:\dev\Intrasec\DebugViewPP\scripts\validation_output"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$bmp.Save((Join-Path $outDir "step4_dark_2processes.png"), [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
Write-Output "Dark screenshot saved: step4_dark_2processes.png"

# Now switch to Light and re-capture
$ID_OPTIONS_THEME_LIGHT = 32865
[WinApi4]::SendMessage($mainHwnd, $WM_COMMAND, [IntPtr]$ID_OPTIONS_THEME_LIGHT, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 800
[WinApi4]::SetForegroundWindow($mainHwnd) | Out-Null
Start-Sleep -Milliseconds 300
[WinApi4]::GetWindowRect($mainHwnd, [ref]$rect) | Out-Null
$w = $rect.Right - $rect.Left
$h = $rect.Bottom - $rect.Top
$bmp2 = New-Object System.Drawing.Bitmap($w, $h)
$g2 = [System.Drawing.Graphics]::FromImage($bmp2)
$g2.CopyFromScreen($rect.Left, $rect.Top, 0, 0, (New-Object System.Drawing.Size($w, $h)))
$g2.Dispose()
$bmp2.Save((Join-Path $outDir "step4_light_2processes.png"), [System.Drawing.Imaging.ImageFormat]::Png)
$bmp2.Dispose()
Write-Output "Light screenshot saved: step4_light_2processes.png"

# Switch back to Dark for continuity of later steps
$ID_OPTIONS_THEME_DARK = 32864
[WinApi4]::SendMessage($mainHwnd, $WM_COMMAND, [IntPtr]$ID_OPTIONS_THEME_DARK, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 500

Write-Output "Done. DbgMsgSrc PIDs left running: $($p1.Id), $($p2.Id) -- stop them after visual inspection."
