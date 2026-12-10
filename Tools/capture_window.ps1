# Zrzut okna programu (np. Standalone PadMirror) do PNG - do podglądu wyglądu bez DAW-a.
#   .\Tools\capture_window.ps1 -Exe "build\PadMirror_artefacts\Release\Standalone\TKSounds PadMirror.exe" -Out shot.png
param([Parameter(Mandatory)][string]$Exe, [Parameter(Mandatory)][string]$Out, [int]$WaitMs = 3500, [int]$ClickX = -1, [int]$ClickY = -1, [string]$Keys = "")

Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class WinCap {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, UIntPtr e);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
}
'@
[WinCap]::SetProcessDPIAware() | Out-Null

$proc = Start-Process -FilePath $Exe -PassThru
try {
    Start-Sleep -Milliseconds $WaitMs
    $proc.Refresh()
    $h = $proc.MainWindowHandle
    if ($h -eq [IntPtr]::Zero) { throw 'brak okna' }
    $r = New-Object WinCap+RECT
    [WinCap]::GetWindowRect($h, [ref]$r) | Out-Null
    if ($ClickX -ge 0) {   # opcjonalne kliknięcie (np. otwarcie instrukcji) - współrzędne względem okna
        [WinCap]::SetForegroundWindow($h) | Out-Null; Start-Sleep -Milliseconds 300
        [WinCap]::SetCursorPos($r.Left + $ClickX, $r.Top + $ClickY) | Out-Null
        [WinCap]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero); [WinCap]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 700
        if ($Keys) { Add-Type -AssemblyName System.Windows.Forms; [System.Windows.Forms.SendKeys]::SendWait($Keys); Start-Sleep -Milliseconds 1500 }
    }
    $w = $r.Right - $r.Left; $hgt = $r.Bottom - $r.Top
    $bmp = New-Object System.Drawing.Bitmap $w, $hgt
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    [WinCap]::PrintWindow($h, $hdc, 2) | Out-Null
    $g.ReleaseHdc($hdc); $g.Dispose()
    $bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
    Write-Host "zapisano $Out ($w x $hgt)"
}
finally {
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
}
