# Why does Task Scheduler refuse a task from one program and not from another (issue #11)? For the PC where that happens:
#   powershell -ExecutionPolicy Bypass -File taskprobe.ps1
# The same code runs twice: inside PowerShell, which Microsoft signed, and as a small unsigned program that is compiled here.
# Each asks Task Scheduler to CHECK a task like the one of Setup (TASK_VALIDATE_ONLY: nothing is registered), then lists what
# other software has put into the process. Nothing is sent anywhere, no setting is changed; the compiled program is deleted.
# What it tells: a broken task that gets 0x80041316 was read by the service, and one that gets the same code as a good task
# was refused before that. The modules and the changed code say who is in the process.
$code = @'
using System; using System.Collections.Generic; using System.Diagnostics; using System.IO; using System.Reflection; using System.Runtime.InteropServices; using System.Security.Principal; using System.Text;
public static class TaskProbe {
    static object Call(object o, string n, params object[] a) { return o.GetType().InvokeMember(n, BindingFlags.InvokeMethod, null, o, a); }
    static string Try(string what, Action f) {
        var t = Stopwatch.StartNew(); string r;
        try { f(); r = "0x00000000"; } catch (Exception e) { while (e.InnerException != null) e = e.InnerException; r = "0x" + Marshal.GetHRForException(e).ToString("X8") + "  " + e.Message.Replace("\r", "").Replace("\n", " "); }
        return "  " + what.PadRight(34) + r + "  (" + t.ElapsedMilliseconds + " ms)";
    }
    static string Xml(string sid, string exe, string more) {
        return "<?xml version=\"1.0\" encoding=\"UTF-16\"?><Task version=\"1.3\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\"><Triggers><LogonTrigger><Enabled>true</Enabled><UserId>" + sid + "</UserId></LogonTrigger></Triggers><Principals><Principal id=\"Author\"><UserId>" + sid + "</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals><Settings>" + more + "<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>4</Priority></Settings><Actions Context=\"Author\"><Exec><Command>" + exe + "</Command></Exec></Actions></Task>";
    }
    // The code of a system DLL in this process against its file: a hook is where they differ. Windows itself fills in the target
    // of a jump or two in each of them, so a jump that was one before does not count.
    static string Changed(ProcessModule m) {
        byte[] f = File.ReadAllBytes(m.FileName); int pe = BitConverter.ToInt32(f, 60), n = BitConverter.ToUInt16(f, pe + 6), sec = pe + 24 + BitConverter.ToUInt16(f, pe + 20); Func<int, int> at = rva => { for (int i = 0; i < n; i++) { int s = sec + 40 * i, va = BitConverter.ToInt32(f, s + 12); if (rva >= va && rva < va + BitConverter.ToInt32(f, s + 16)) return rva - va + BitConverter.ToInt32(f, s + 20); } return -1; };
        var names = new SortedList<int, string>(); int ex = at(BitConverter.ToInt32(f, pe + 24 + 112)); if (ex >= 0) { int k = BitConverter.ToInt32(f, ex + 24), fn = at(BitConverter.ToInt32(f, ex + 28)), nm = at(BitConverter.ToInt32(f, ex + 32)), or = at(BitConverter.ToInt32(f, ex + 36)); for (int i = 0; i < k; i++) { int p = at(BitConverter.ToInt32(f, nm + 4 * i)), q = p; while (f[q] != 0) q++; names[BitConverter.ToInt32(f, fn + 4 * BitConverter.ToUInt16(f, or + 2 * i))] = Encoding.ASCII.GetString(f, p, q - p); } }
        var o = new List<string>(); for (int i = 0; i < n; i++) {
            int s = sec + 40 * i; if ((BitConverter.ToUInt32(f, s + 36) & 0x20000000) == 0) continue; int va = BitConverter.ToInt32(f, s + 12), raw = BitConverter.ToInt32(f, s + 20), len = Math.Min(BitConverter.ToInt32(f, s + 8), BitConverter.ToInt32(f, s + 16)); var b = new byte[len]; Marshal.Copy(new IntPtr(m.BaseAddress.ToInt64() + va), b, 0, len);
            for (int j = 0; j < len; j++) { if (b[j] == f[raw + j]) continue; int jump = 0; for (int k = 1; k <= 4 && k <= j && jump == 0; k++) if (b[j - k] == f[raw + j - k] && (b[j - k] == 0xE8 || b[j - k] == 0xE9)) jump = 5 - k; if (jump > 0) { j += jump - 1; continue; } int rva = va + j, near = -1; foreach (int r in names.Keys) { if (r > rva) break; near = r; } o.Add((near < 0 ? "" : names[near] + "+0x" + (rva - near).ToString("X") + " ") + BitConverter.ToString(b, j, Math.Min(12, len - j))); j += 31; }
        }
        return o.Count == 0 ? "unchanged" : o.Count + " changed: " + string.Join("; ", o.GetRange(0, Math.Min(12, o.Count)).ToArray());
    }
    public static string Run() {
        var o = new StringBuilder(); var me = Process.GetCurrentProcess(); var id = WindowsIdentity.GetCurrent(); string sid = id.User.Value;
        o.AppendLine(Path.GetFileName(me.MainModule.FileName) + ", " + 8 * IntPtr.Size + "-bit, administrator: " + new WindowsPrincipal(id).IsInRole(WindowsBuiltInRole.Administrator));
        object s = null, d = null; o.AppendLine(Try("connect", () => { s = Activator.CreateInstance(Type.GetTypeFromProgID("Schedule.Service")); Call(s, "Connect"); d = Call(s, "GetFolder", "\\"); }));
        if (d != null) {
            Action<string, string, string> check = (what, exe, more) => o.AppendLine(Try(what, () => Call(d, "RegisterTask", "DesktopTiltProbe", Xml(sid, exe, more), 1, null, null, 3, null)));   // 1: TASK_VALIDATE_ONLY
            check("task that runs cmd.exe", Environment.SystemDirectory + "\\cmd.exe", ""); check("task that runs DesktopTilt", Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles) + "\\DesktopTilt\\DesktopTilt.exe", ""); check("broken task (0x80041316 is right)", "cmd.exe", "<Nonsense>1</Nonsense>");
        }
        me.Refresh(); o.AppendLine("  modules from elsewhere than Windows:"); string win = Environment.GetFolderPath(Environment.SpecialFolder.Windows) + "\\"; var ours = new List<string>();
        foreach (ProcessModule m in me.Modules) { string by = ""; try { by = m.FileVersionInfo.CompanyName ?? ""; } catch (Exception) { } if (m.FileName == me.MainModule.FileName || (by.StartsWith("Microsoft") || by == "") && m.FileName.StartsWith(win, StringComparison.OrdinalIgnoreCase)) continue; ours.Add("    " + m.FileName + "  [" + by + "]"); }
        o.AppendLine(ours.Count == 0 ? "    none" : string.Join("\r\n", ours.ToArray())); o.AppendLine("  code in memory against the file:");
        foreach (ProcessModule m in me.Modules) { string n = m.ModuleName.ToLowerInvariant(); if (Array.IndexOf(new[] { "ntdll.dll", "kernelbase.dll", "rpcrt4.dll", "combase.dll", "oleaut32.dll", "taskschd.dll" }, n) < 0) continue; string c; try { c = Changed(m); } catch (Exception e) { c = "not read: " + e.Message; } o.AppendLine("    " + n.PadRight(16) + c); }
        return o.ToString();
    }
    [STAThread] public static void Main() { Console.OutputEncoding = Encoding.UTF8; Console.Write(Run()); }
}
'@
$ErrorActionPreference = 'Stop'; [Console]::OutputEncoding = [Text.Encoding]::UTF8
$v = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'; "Windows $($v.CurrentBuildNumber).$($v.UBR) $($v.DisplayVersion), taskschd.dll $((Get-Item "$env:SystemRoot\System32\taskschd.dll").VersionInfo.ProductVersion), schedsvc.dll $((Get-Item "$env:SystemRoot\System32\schedsvc.dll").VersionInfo.ProductVersion)"
$dir = Join-Path $env:TEMP "taskprobe-$([guid]::NewGuid().ToString('N'))"; $null = New-Item -ItemType Directory $dir
try {
    ''; '[1] inside PowerShell'; Add-Type -TypeDefinition $code; [TaskProbe]::Run()
    '[2] as a program of its own, unsigned'; Add-Type -TypeDefinition $code -OutputAssembly "$dir\taskprobe.exe" -OutputType ConsoleApplication; & "$dir\taskprobe.exe"
} finally { Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue }
