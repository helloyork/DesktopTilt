# Desktop duplications that are lost at once, as in some virtual machines (#24), and the one kept on standby against that. In the VM, on its
# desktop, after "Deploy" (Ctrl+Alt+D). VMware loses none, so --test-lose does it: 1 = all of them, 6 = all but every sixth. The other tests run
# with vm_standby = auto, which here is what a real PC runs, because none is lost. -Do: which parts, each a minute at most.
param([string]$Do = 'open,lost,some,still,desks,idle,mode', [string]$Exe = 'DesktopTilt.exe')
Set-Location C:\r; $script:bad = 0; $parts = $Do -split ','
Add-Type @"
using System;using System.Runtime.InteropServices;using System.Threading;
public static class S{[DllImport("user32.dll")]static extern void keybd_event(byte v,byte s,uint f,UIntPtr e);
[DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern IntPtr FindWindow(string c,string t);
[DllImport("user32.dll")]static extern bool IsWindowVisible(IntPtr h); [DllImport("user32.dll")]public static extern bool SetCursorPos(int x,int y);
public static bool Up(){return IsWindowVisible(FindWindow("DesktopTilt.overlay",null));}
public static void Hot(){foreach(byte b in new byte[]{17,18,68})keybd_event(b,0,0,UIntPtr.Zero);foreach(byte b in new byte[]{68,18,17})keybd_event(b,0,2,UIntPtr.Zero);}
public static int Until(bool up,int ms){var w=System.Diagnostics.Stopwatch.StartNew();while(Up()!=up&&w.ElapsedMilliseconds<ms)Thread.Sleep(1);return Up()==up?(int)w.ElapsedMilliseconds:-1;}
[StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]public struct D{[MarshalAs(UnmanagedType.ByValTStr,SizeConst=32)]public string n;public ushort a,b,size,c;public uint fields;public int x,y;public uint o,p;public short q,r,s,t,u;[MarshalAs(UnmanagedType.ByValTStr,SizeConst=32)]public string f;public ushort l;public uint bits,w,h,g,hz,i,j,k,m,v,z,aa,bb;}
[DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern int ChangeDisplaySettings(ref D d,uint f); public static int Mode(uint w,uint h){var d=new D();d.size=(ushort)Marshal.SizeOf(typeof(D));d.fields=0x180000;d.w=w;d.h=h;return ChangeDisplaySettings(ref d,0);}}
"@
function Check($what, $ok, $more = '') { if ($ok) { "ok  : $what" } else { $script:bad++; "FAIL: $what   $more"; gc DesktopTilt.log -Tail 25 -Encoding UTF8 | % { "      | $_" } } }
$ini = [IO.File]::ReadAllText('C:\r\DesktopTilt.ini')
function Stop-It { gps DesktopTilt, ($Exe -replace '\.exe$') -ea 0 | spps -Force; for ($i = 0; $i -lt 80 -and (gps DesktopTilt, ($Exe -replace '\.exe$') -ea 0); $i++) { Start-Sleep -m 50 }; Start-Sleep -m 200 }
function Start-It($standby, $line, $wait = 2500) { Stop-It; [IO.File]::WriteAllText('C:\r\DesktopTilt.ini', ($ini -replace '(?m)^vm_standby = \S+', "vm_standby = $standby")); $s = @{ FilePath = "C:\r\$Exe"; WorkingDirectory = 'C:\r'; PassThru = $true }; if ($line) { $s.ArgumentList = $line }; $script:p = Start-Process @s; Start-Sleep -m $wait }
function Log-Has($re) { @(gc DesktopTilt.log -Encoding UTF8 | sls $re) }
# Opens and closes it so many times; what came of it: how often it opened, and how long the first frame took by its own log.
function Rounds($n, $gap = 250) { $up = 0; $from = (Log-Has 'cycle').Count; foreach ($i in 1..$n) { [S]::Hot(); if ([S]::Until($true, 2500) -ge 0) { $up++; Start-Sleep -m 650; [S]::Hot(); $null = [S]::Until($false, 3000) }; Start-Sleep -m $gap }
  $script:ms = @(Log-Has 'cycle' | select -Skip $from | % { [double]($_.Line -replace '.*first present ([\d.]+) ms.*', '$1') } | sort); $script:up = $up; "      opened $up of $n, first frame: median $(if ($ms) { $ms[[int][math]::Floor($ms.Count / 2)] }) max $(if ($ms) { $ms[-1] }) ms" }
function Cpu($sec) { $q = gps -Id $p.Id; $a = $q.TotalProcessorTime.TotalMilliseconds; Start-Sleep $sec; $q.Refresh(); [math]::Round(($q.TotalProcessorTime.TotalMilliseconds - $a) / $sec / 10, 2) }   # % of one core
function Mem { [int](((Get-Counter "\GPU Process Memory(pid_$($p.Id)_*)\Dedicated Usage", "\GPU Process Memory(pid_$($p.Id)_*)\Shared Usage" -ea 0).CounterSamples | % { $_.CookedValue / 1MB } | measure -Maximum).Maximum) }
$null = [S]::SetCursorPos(1270, 1400)
try {
  if ($parts -contains 'open') { foreach ($v in '0', 'auto', '1') { "vm_standby = $v"; Start-It $v; Rounds 10; Check 'opens every time' ($up -eq 10); Check 'on a live picture' (!(Log-Has 'still picture|lost 0x|no desktop')); $kept = (Log-Has 'is kept on standby$').Count; Check 'on standby only when told to, as nothing is lost here' ($kept -eq [int]($v -eq '1')) } }
  if ($parts -contains 'lost') {   # all of them
    'none lasts, vm_standby = 0: as before'; Start-It 0 '--test-lose 1'; Rounds 3; Check 'does not open' ($up -eq 0)
    'none lasts, vm_standby = auto'; Start-It auto '--test-lose 1' 1000; Rounds 8; Check 'opens every time, on a still picture' ($up -eq 8 -and (Log-Has 'opening on a still').Count -eq 8)
    Start-Sleep 16; $n = (Log-Has 'lost 0x').Count; $c = Cpu 8; Check 'then it rests' ((Log-Has 'lost 0x').Count -eq $n -and (Log-Has '10 in a row').Count -eq 1 -and $c -lt 1) "$c % of a core"; Rounds 2; Check 'and still opens' ($up -eq 2) }
  if ($parts -contains 'some') {   # most of them
    'every sixth lasts, vm_standby = auto'; Start-It auto '--test-lose 6' 500; [S]::Hot(); $a = [S]::Until($true, 2500); for ($i = 0; $i -lt 60 -and !(Log-Has 'lasts, after'); $i++) { Start-Sleep -m 250 }; Check 'opens at once, and goes live while it is up' ($a -ge 0 -and [S]::Up() -and (Log-Has 'lasts, after')) "$a ms"; [S]::Hot(); $null = [S]::Until($false, 3000)
    $n = (Log-Has 'lost 0x').Count; Start-Sleep 3; Rounds 10; Check 'from then on every time, on the one on standby' ($up -eq 10 -and (Log-Has 'lost 0x').Count -eq $n -and (Log-Has 'opening on a still').Count -le 1) }
  if ($parts -contains 'still') { foreach ($l in '--test-lose 1', '') { Start-It auto '' 100; Stop-It; Start-Process ".\$Exe" "--align C:\r\still.txt --force $l" -WorkingDirectory C:\r -Wait; $t = gc still.txt; $t | % { "      $_" }; Check "the first frame is the screen $l" (@($t | sls 'first frame.*: 0 of').Count -eq 1) } }
  if ($parts -contains 'desks') {   # switching without a live picture
    Start-It auto '' 100; Stop-It; $null = .\vdprobe.exe make 2; Start-Process ".\$Exe" '--desks C:\r\lostdesks.txt --force --test-lose 1 --deskshots C:\r\lostdesks' -WorkingDirectory C:\r -Wait; gc lostdesks.txt | sls 'FAIL|failed'; Check 'desktops can be switched without one' ((gc lostdesks.txt) -contains '0 failed') }
  if ($parts -contains 'idle') { foreach ($busy in $false, $true) { $k = if ($busy) { Start-Process .\vdprobe.exe 'child R' -PassThru }; foreach ($v in '0', '1') { Start-It $v; Rounds 2 | Out-Null; Start-Sleep 2; $c = Cpu 8; "      vm_standby = $v, $(if ($busy) { 'a window repaints ten times a second' } else { 'nothing changes' }): CPU $c % of a core, $(Mem) MB of graphics memory"; Check 'next to nothing at rest' ($c -lt 1) }; if ($k) { $k.Kill() } } }
  if ($parts -contains 'mode') { foreach ($l in '', '--test-lose 6') { "the display mode changes, vm_standby = 1 $l"; Start-It 1 $l; Rounds 1; foreach ($m in @(1920, 1080), @(2560, 1440)) { $r = [S]::Mode($m[0], $m[1]); Start-Sleep -m 2500; Rounds 3; Check "opens at $($m[0]) x $($m[1])" ($r -eq 0 -and $up -eq 3 -and (Log-Has 'output \d').Line[-1] -match "$($m[0])x$($m[1])") } } }
} finally { Stop-It; [IO.File]::WriteAllText('C:\r\DesktopTilt.ini', $ini); if ($parts -contains 'mode') { $null = [S]::Mode(2560, 1440) } }
"$script:bad failed"
