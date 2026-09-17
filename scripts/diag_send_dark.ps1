Add-Type @"
using System;
using System.Runtime.InteropServices;
public class WinApiD
{
    [DllImport("user32.dll", SetLastError = true)]
    public static extern IntPtr SendMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);
}
"@
$pidTarget = $args[0]
$proc = Get-Process -Id $pidTarget -ErrorAction Stop
$hwnd = $proc.MainWindowHandle
Write-Output "hwnd=$hwnd"
$WM_COMMAND = 0x0111
$ID_OPTIONS_THEME_DARK = 32864
[WinApiD]::SendMessage($hwnd, $WM_COMMAND, [IntPtr]$ID_OPTIONS_THEME_DARK, [IntPtr]::Zero) | Out-Null
Start-Sleep -Milliseconds 1000
Write-Output "Sent dark theme command."
