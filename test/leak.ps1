# Graphics memory over many openings, inside the VM: Ctrl+Alt+D (Deploy). Needs DesktopTilt.exe, DesktopTilt.ini and
# vdprobe.exe in C:\r. Windows keeps a buffer for every window capture that was ever closed until the process ends
# (src\capture.h), so the captures are made by a helper process that is ended after each closing: the program itself
# must not grow, the helper must be another one each time, and none may be left behind.
param([int]$Times = 8)
cd C:\r
Add-Type @"
using System;using System.Runtime.InteropServices;using System.Threading;
public static class K{[DllImport("user32.dll")]public static extern void keybd_event(byte v,byte s,uint f,UIntPtr e);
[DllImport("user32.dll",CharSet=CharSet.Unicode)]public static extern IntPtr FindWindow(string c,string t);
[DllImport("user32.dll")]public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")]public static extern IntPtr MonitorFromWindow(IntPtr h,uint f);
public static bool Up(){var h=FindWindow("DesktopTilt.overlay",null);return h!=IntPtr.Zero&&IsWindowVisible(h)&&MonitorFromWindow(h,0)!=IntPtr.Zero;}
public static void Keys(params byte[] k){foreach(var b in k){keybd_event(b,0,0,UIntPtr.Zero);Thread.Sleep(30);}for(int i=k.Length-1;i>=0;i--){keybd_event(k[i],0,2,UIntPtr.Zero);Thread.Sleep(30);}}}
"@
$script:bad = 0; function Check($what, $ok, $more = '') { if ($ok) { "ok  : $what" } else { $script:bad++; "FAIL: $what $more" } }
# The program and its helper have the same name: the helper is the one the program started.
function Both { $a = @(gcim Win32_Process -Filter 'Name="DesktopTilt.exe"'); $a | % { [pscustomobject]@{ Id = $_.ProcessId; Helper = $a.ProcessId -contains $_.ParentProcessId } } }
function Mem($id) { [int](((Get-Counter "\GPU Process Memory(pid_${id}_*)\Dedicated Usage", "\GPU Process Memory(pid_${id}_*)\Shared Usage" -ea 0).CounterSamples | % { $_.CookedValue / 1MB } | measure -Maximum).Maximum) }

gps DesktopTilt, vdprobe -ea 0 | spps -Force; Remove-Item DesktopTilt.log -ea 0
Start-Process mspaint -WindowStyle Maximized; Start-Sleep 3; Start-Process .\vdprobe.exe 'child R'; Start-Process .\vdprobe.exe 'child G'; Start-Sleep 1
Start-Process .\DesktopTilt.exe; Start-Sleep 4
$main = @(Both | ? { !$_.Helper }); $help = @(Both | ? Helper)
Check 'the program, and one helper waiting' ($main.Count -eq 1 -and $help.Count -eq 1) "$($main.Count) $($help.Count)"
$id = $main[0].Id; $mem = @(); $hnd = @(); $helpers = @($help.Id)
for ($i = 1; $i -le $Times; $i++) {
  [K]::Keys(0x11, 0x12, 0x44); Start-Sleep -Milliseconds 1600; $up = [K]::Up(); [K]::Keys(0x1B); Start-Sleep -Milliseconds 1500
  $h = @(Both | ? Helper); $helpers += $h.Id; $mem += Mem $id; $hnd += (gps -Id $id).HandleCount
  "      opening ${i}: up $up, program $($mem[-1]) MB of graphics memory, $($hnd[-1]) handles, helpers $($h.Id -join ' ')"
}
# The first opening makes what stays for good (wallpapers, the pictures of the desktops): count from the second.
$grown = $mem[-1] - $mem[1]; Check "the program's graphics memory stays where it was" ($mem[1] -gt 0 -and $grown -le 8) "$($mem -join ' ') MB"
Check 'and so do its handles' ($hnd[-1] - $hnd[1] -le 4) ($hnd -join ' ')
Check 'another helper after every closing' (@($helpers | select -Unique).Count -eq $Times + 1) ($helpers -join ' ')
Check 'one helper at rest, and it holds nothing' (@(Both | ? Helper).Count -eq 1 -and (Mem $helpers[-1]) -le 8) "$(@(Both | ? Helper).Count) helpers, $(Mem $helpers[-1]) MB"
$log = gc DesktopTilt.log; Check 'every opening had its pictures' (@($log | sls 'a picture of each after \d').Count -eq $Times -and !($log | sls 'capture failed|helper|cannot be opened')) (($log | sls 'capture failed|helper|cannot be opened') -join ' / ')
Start-Process .\DesktopTilt.exe --quit -Wait; Start-Sleep 1; Check 'nothing left after quitting' (!(gps DesktopTilt -ea 0))
gps vdprobe, mspaint -ea 0 | spps -Force; "$script:bad failed"
