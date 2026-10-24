#Requires -Version 7
<#
.SYNOPSIS
    Opens each dialog of Debugviewpp.exe in the dark theme and measures the share of light pixels.
.DESCRIPTION
    Starts the application (it must not be running), switches it to the dark theme, opens each dialog with a WM_COMMAND, captures it
    with a screen copy, writes one PNG per dialog and prints "name - % light - OK/FAIL". The registry key of the application is
    exported before and imported after, so the theme setting of the user is restored. Exit code 1 when a dialog is over the threshold.
.PARAMETER Exe
    Path of Debugviewpp.exe.
.PARAMETER OutDir
    Folder for the PNG files (created if needed).
.PARAMETER Threshold
    Maximum share of light pixels (luminance > 180) in percent.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][string]$OutDir,
    [double]$Threshold = 15
)

$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class DarkAudit
{
    public delegate bool EnumProc(IntPtr hwnd, IntPtr lParam);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }

    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr value);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc proc, IntPtr lParam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr hwnd, StringBuilder text, int max);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr hwnd, StringBuilder text, int max);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr hwnd, uint msg, IntPtr wParam, IntPtr lParam);

    // Visible top-level windows of the process (handle, class, title).
    public static List<string[]> Windows(uint processId)
    {
        var result = new List<string[]>();
        EnumWindows((hwnd, l) =>
        {
            uint pid;
            GetWindowThreadProcessId(hwnd, out pid);
            if (pid != processId || !IsWindowVisible(hwnd))
                return true;
            var cls = new StringBuilder(256);
            var title = new StringBuilder(256);
            GetClassName(hwnd, cls, cls.Capacity);
            GetWindowText(hwnd, title, title.Capacity);
            result.Add(new[] { hwnd.ToInt64().ToString(), cls.ToString(), title.ToString() });
            return true;
        }, IntPtr.Zero);
        return result;
    }
}
'@

[void][DarkAudit]::SetProcessDpiAwarenessContext([IntPtr]-4)

$WM_COMMAND = 0x0111
$WM_CLOSE = 0x0010
$themeDark = 32935

# name, WM_COMMAND id of the main window
$dialogs = @(
    @{ Name = 'About';   Id = 0xE140 }
    @{ Name = 'Filter';  Id = 32794 }
    @{ Name = 'Sources'; Id = 32850 }
    @{ Name = 'Run';     Id = 32778 }
    @{ Name = 'History'; Id = 32787 }
    @{ Name = 'Font';    Id = 32842 }
    @{ Name = 'Open';    Id = 0xE101 }
    @{ Name = 'SaveLog'; Id = 32779 }
)

function Get-LightShare([System.Drawing.Bitmap]$Bitmap)
{
    $rect = [System.Drawing.Rectangle]::new(0, 0, $Bitmap.Width, $Bitmap.Height)
    $data = $Bitmap.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::ReadOnly, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    try
    {
        $bytes = [byte[]]::new($data.Stride * $data.Height)
        [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $bytes, 0, $bytes.Length)
    }
    finally
    {
        $Bitmap.UnlockBits($data)
    }
    $light = 0
    for ($i = 0; $i -lt $bytes.Length; $i += 4)
    {
        $luma = 0.0722 * $bytes[$i] + 0.7152 * $bytes[$i + 1] + 0.2126 * $bytes[$i + 2]
        if ($luma -gt 180) { $light++ }
    }
    return 100.0 * $light / ($bytes.Length / 4)
}

$exePath = (Resolve-Path -LiteralPath $Exe).Path
if (Get-Process -Name ([IO.Path]::GetFileNameWithoutExtension($exePath)) -ErrorAction SilentlyContinue)
{
    throw 'The application is already running: close it first (the audit changes its theme setting).'
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$backup = Join-Path ([IO.Path]::GetTempPath()) 'dvpp-audit-backup.reg'
$regKey = 'HKCU\Software\Cobalt Fusion\DebugView++'
reg export $regKey $backup /y 2>$null | Out-Null
$hasBackup = $LASTEXITCODE -eq 0

$failed = 0
$process = Start-Process -FilePath $exePath -WorkingDirectory (Split-Path $exePath) -PassThru
try
{
    $main = [IntPtr]::Zero
    for ($i = 0; $i -lt 50 -and $main -eq [IntPtr]::Zero; $i++)
    {
        Start-Sleep -Milliseconds 200
        $process.Refresh()
        $main = $process.MainWindowHandle
    }
    if ($main -eq [IntPtr]::Zero) { throw 'The main window did not appear.' }

    [void][DarkAudit]::PostMessage($main, $WM_COMMAND, [IntPtr]$themeDark, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 800

    foreach ($dialog in $dialogs)
    {
        $before = @([DarkAudit]::Windows([uint32]$process.Id) | ForEach-Object { $_[0] })
        [void][DarkAudit]::PostMessage($main, $WM_COMMAND, [IntPtr]$dialog.Id, [IntPtr]::Zero)
        $found = $null
        for ($i = 0; $i -lt 30 -and $null -eq $found; $i++)
        {
            Start-Sleep -Milliseconds 200
            $found = [DarkAudit]::Windows([uint32]$process.Id) | Where-Object { $_[0] -notin $before -and $_[1] -eq '#32770' } | Select-Object -First 1
        }
        if ($null -eq $found)
        {
            '{0,-10} - no dialog appeared - FAIL' -f $dialog.Name
            $failed++
            continue
        }
        Start-Sleep -Milliseconds 400 # first paint
        $hwnd = [IntPtr][int64]$found[0]
        $rect = [DarkAudit+RECT]::new()
        [void][DarkAudit]::GetWindowRect($hwnd, [ref]$rect)
        $width = $rect.Right - $rect.Left
        $height = $rect.Bottom - $rect.Top
        # a screen copy of the dialog at the front: PrintWindow misses some children of the system dialogs (the buttons of ChooseFont)
        [void][DarkAudit]::SetForegroundWindow($hwnd)
        # the common item dialogs paint in several steps (the folder is read after the first paint): capture until the share is stable
        $previous = -1.0
        for ($attempt = 0; $attempt -lt 20; $attempt++)
        {
            Start-Sleep -Milliseconds 500
            $bitmap = [System.Drawing.Bitmap]::new($width, $height)
            $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
            $graphics.CopyFromScreen($rect.Left, $rect.Top, 0, 0, $bitmap.Size)
            $graphics.Dispose()
            $share = Get-LightShare $bitmap
            if ([Math]::Abs($share - $previous) -lt 0.1) { break }
            $previous = $share
            $bitmap.Dispose()
        }
        $bitmap.Save((Join-Path $OutDir ($dialog.Name + '.png')), [System.Drawing.Imaging.ImageFormat]::Png)
        $bitmap.Dispose()
        $ok = $share -lt $Threshold
        if (-not $ok) { $failed++ }
        '{0,-10} - {1,5:N1} % light - {2}' -f $dialog.Name, $share, ($ok ? 'OK' : 'FAIL')
        [void][DarkAudit]::PostMessage($hwnd, $WM_CLOSE, [IntPtr]::Zero, [IntPtr]::Zero)
        Start-Sleep -Milliseconds 500
    }
}
finally
{
    if (-not $process.HasExited) { $process.Kill() }
    $process.WaitForExit()
    if ($hasBackup) { reg import $backup 2>$null | Out-Null }
}

exit ($failed -gt 0 ? 1 : 0)
