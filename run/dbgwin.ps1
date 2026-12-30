param(
  [string]$Out = 'C:\sa-run\dbg.txt',
  [int]$Seconds = 200
)
$ErrorActionPreference = 'Continue'

$src = @'
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Diagnostics;

public class DbgWin
{
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr CreateFileMapping(IntPtr hFile, IntPtr lpAttributes, uint flProtect, uint dwMaximumSizeHigh, uint dwMaximumSizeLow, string lpName);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr MapViewOfFile(IntPtr hFileMappingObject, uint dwDesiredAccess, uint dwFileOffsetHigh, uint dwFileOffsetLow, UIntPtr dwNumberOfBytesToMap);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr CreateEvent(IntPtr lpEventAttributes, bool bManualReset, bool bInitialState, string lpName);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool SetEvent(IntPtr hEvent);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern uint WaitForSingleObject(IntPtr hHandle, uint dwMilliseconds);

    public static void Run(string path, int seconds)
    {
        var log = new StringBuilder();
        IntPtr map = CreateFileMapping(new IntPtr(-1), IntPtr.Zero, 0x04, 0, 4096, "DBWIN_BUFFER");
        if (map == IntPtr.Zero) { File.AppendAllText(path, "[dbgwin] CreateFileMapping failed " + Marshal.GetLastWin32Error() + "\r\n"); return; }
        IntPtr view = MapViewOfFile(map, 0x0004, 0, 0, new UIntPtr(4096));
        IntPtr ready = CreateEvent(IntPtr.Zero, true, false, "DBWIN_BUFFER_READY");
        IntPtr data = CreateEvent(IntPtr.Zero, false, false, "DBWIN_DATA_READY");
        if (view == IntPtr.Zero || ready == IntPtr.Zero || data == IntPtr.Zero) { File.AppendAllText(path, "[dbgwin] view/events failed\r\n"); return; }
        File.AppendAllText(path, "[dbgwin] listening\r\n");
        var sw = Stopwatch.StartNew();
        while (sw.Elapsed.TotalSeconds < seconds)
        {
            SetEvent(ready);
            if (WaitForSingleObject(data, 1000) != 0) continue;
            int pid = Marshal.ReadInt32(view);
            IntPtr p = new IntPtr(view.ToInt64() + 4);
            string s = Marshal.PtrToStringAnsi(p);
            if (s != null) log.Append(pid.ToString()).Append('\t').Append(s.Replace("\r", "\\r").Replace("\n", "\\n")).Append("\r\n");
            if (log.Length > 16000) { File.AppendAllText(path, log.ToString()); log.Clear(); }
        }
        File.AppendAllText(path, log.ToString());
        File.AppendAllText(path, "[dbgwin] done\r\n");
    }
}
'@

Add-Type -TypeDefinition $src -Language CSharp
[DbgWin]::Run($Out, $Seconds)
