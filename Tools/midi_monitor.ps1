# Podgląd MIDI z urządzenia (winmm) - zapisuje każdy komunikat z czasem do pliku.
#   .\Tools\midi_monitor.ps1 -Seconds 180 -Out midi_log.txt [-Match "EP-133"]
# Gdy port jest zajęty przez inny program (DAW), zapisuje błąd otwarcia.
param([int]$Seconds = 120, [Parameter(Mandatory)][string]$Out, [string]$Match = "EP-133")

Add-Type @'
using System;
using System.Text;
using System.Collections.Concurrent;
using System.Runtime.InteropServices;
public static class MidiMon {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct MIDIINCAPS { public ushort wMid, wPid; public uint vDriverVersion;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string szPname; public uint dwSupport; }
    public delegate void MidiInProc(IntPtr h, uint msg, IntPtr inst, IntPtr p1, IntPtr p2);
    [DllImport("winmm.dll")] public static extern uint midiInGetNumDevs();
    [DllImport("winmm.dll", CharSet = CharSet.Unicode)] public static extern uint midiInGetDevCaps(UIntPtr id, out MIDIINCAPS caps, uint size);
    [DllImport("winmm.dll")] public static extern uint midiInOpen(out IntPtr h, uint id, MidiInProc cb, IntPtr inst, uint flags);
    [DllImport("winmm.dll")] public static extern uint midiInStart(IntPtr h);
    [DllImport("winmm.dll")] public static extern uint midiInStop(IntPtr h);
    [DllImport("winmm.dll")] public static extern uint midiInClose(IntPtr h);
    public static ConcurrentQueue<string> Log = new ConcurrentQueue<string>();
    static MidiInProc keep;
    static DateTime t0;
    static void Cb(IntPtr h, uint msg, IntPtr inst, IntPtr p1, IntPtr p2) {
        if (msg != 0x3C3) return; // MIM_DATA
        uint d = (uint)p1.ToInt64();
        int st = (int)(d & 0xFF), a = (int)((d >> 8) & 0xFF), b = (int)((d >> 16) & 0xFF);
        if (st == 0xF8 || st == 0xFE) return;
        string s;
        int t = st & 0xF0, ch = (st & 0x0F) + 1;
        if (t == 0x90) s = "note on  " + a + " vel " + b + " ch" + ch;
        else if (t == 0x80) s = "note off " + a + " ch" + ch;
        else if (t == 0xB0) s = "cc " + a + " = " + b + " ch" + ch;
        else if (t == 0xC0) s = "program " + a + " ch" + ch;
        else if (t == 0xE0) s = "pitch " + (a | (b << 7)) + " ch" + ch;
        else if (t == 0xD0) s = "aftertouch " + a + " ch" + ch;
        else if (t == 0xA0) s = "poly at " + a + " = " + b + " ch" + ch;
        else s = string.Format("sys 0x{0:X2} {1} {2}", st, a, b);
        Log.Enqueue(string.Format("{0,8:F3}  {1}", (DateTime.Now - t0).TotalSeconds, s));
    }
    public static string ListAndOpen(string match, out IntPtr handle) {
        handle = IntPtr.Zero;
        var sb = new StringBuilder();
        uint n = midiInGetNumDevs();
        int found = -1;
        for (uint i = 0; i < n; i++) {
            MIDIINCAPS c; midiInGetDevCaps((UIntPtr)i, out c, (uint)Marshal.SizeOf(typeof(MIDIINCAPS)));
            sb.AppendLine("in " + i + ": " + c.szPname);
            if (found < 0 && c.szPname.IndexOf(match, StringComparison.OrdinalIgnoreCase) >= 0) found = (int)i;
        }
        if (found < 0) { sb.AppendLine("nie znaleziono wejścia: " + match); return sb.ToString(); }
        keep = Cb; t0 = DateTime.Now;
        uint r = midiInOpen(out handle, (uint)found, keep, IntPtr.Zero, 0x30000);
        sb.AppendLine("open " + found + " -> " + r + (r == 0 ? " (ok)" : " (BŁĄD - port zajęty?)"));
        if (r == 0) midiInStart(handle);
        return sb.ToString();
    }
}
'@

$h = [IntPtr]::Zero
$header = [MidiMon]::ListAndOpen($Match, [ref]$h)
[IO.File]::WriteAllText($Out, $header, [Text.Encoding]::UTF8)
if ($h -ne [IntPtr]::Zero) {
    $end = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $end) {
        Start-Sleep -Milliseconds 200
        $line = $null; $lines = @()
        while ([MidiMon]::Log.TryDequeue([ref]$line)) { $lines += $line }
        if ($lines.Count) { [IO.File]::AppendAllLines($Out, [string[]]$lines, [Text.Encoding]::UTF8) }
    }
    [MidiMon]::midiInStop($h) | Out-Null
    [MidiMon]::midiInClose($h) | Out-Null
}
"koniec" | Add-Content -Path $Out -Encoding UTF8
