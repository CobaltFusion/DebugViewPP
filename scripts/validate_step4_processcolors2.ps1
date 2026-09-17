Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;

public class WinApi4b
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

# Kill any leftover DbgMsgSrc from the previous attempt
Get-Process -Name "DbgMsgSrc" -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 300

$exe = "C:\dev\Intrasec\DebugViewPP\bin\Release\DbgMsgSrc.exe"
$p1 = Start-Process -FilePath $exe -ArgumentList "-3" -PassThru -WindowStyle Hidden
Start-Sleep -Milliseconds 300
$p2 = Start-Process -FilePath $exe -ArgumentList "-3" -PassThru -WindowStyle Hidden
Write-Output "Started DbgMsgSrc PID1=$($p1.Id) PID2=$($p2.Id) (hidden windows)"

Start-Sleep -Seconds 2

[WinApi4b]::SetForegroundWindow($mainHwnd) | Out-Null
Start-Sleep -Milliseconds 400
$rect = New-Object WinApi4b+RECT
[WinApi4b]::GetWindowRect($mainHwnd, [ref]$rect) | Out-Null
$w = $rect.Right - $rect.Left
$h = $rect.Bottom - $rect.Top
$bmp = New-Object System.Drawing.Bitmap($w, $h)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($rect.Left, $rect.Top, 0, 0, (New-Object System.Drawing.Size($w, $h)))
$g.Dispose()

$outDir = "C:\dev\Intrasec\DebugViewPP\scripts\validation_output"
$bmp.Save((Join-Path $outDir "step4_dark_2processes_v2.png"), [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
Write-Output "Dark screenshot saved: step4_dark_2processes_v2.png"

$WM_COMMAND = 0x0111
$ID_OPTIONS_THEME_LIGHT = 32865
$ID_OPTIONS_THEME_DARK = 32864

[WinApi4b]::SendMessage($mainHwnd, $WM_COMMAND, [IntPtr]$ID_OPTIONS_THEME_LIGHT, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 800
[WinApi4b]::SetForegroundWindow($mainHwnd) | Out-Null
Start-Sleep -Milliseconds 400
[WinApi4b]::GetWindowRect($mainHwnd, [ref]$rect) | Out-Null
$w = $rect.Right - $rect.Left
$h = $rect.Bottom - $rect.Top
$bmp2 = New-Object System.Drawing.Bitmap($w, $h)
$g2 = [System.Drawing.Graphics]::FromImage($bmp2)
$g2.CopyFromScreen($rect.Left, $rect.Top, 0, 0, (New-Object System.Drawing.Size($w, $h)))
$g2.Dispose()
$bmp2.Save((Join-Path $outDir "step4_light_2processes_v2.png"), [System.Drawing.Imaging.ImageFormat]::Png)
$bmp2.Dispose()
Write-Output "Light screenshot saved: step4_light_2processes_v2.png"

[WinApi4b]::SendMessage($mainHwnd, $WM_COMMAND, [IntPtr]$ID_OPTIONS_THEME_DARK, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 500

Write-Output "Done. DbgMsgSrc PIDs left running: $($p1.Id), $($p2.Id)"
