cd C:\r
Add-Type @"
using System;using System.Text;using System.Runtime.InteropServices;
public static class K{[DllImport("user32.dll")]public static extern void keybd_event(byte v,byte s,uint f,UIntPtr e);
[DllImport("user32.dll",CharSet=CharSet.Unicode)]public static extern IntPtr FindWindow(string c,string t);
[DllImport("user32.dll")]public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")]public static extern IntPtr MonitorFromWindow(IntPtr h,uint f);
[DllImport("user32.dll")]public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")]public static extern bool RegisterHotKey(IntPtr h,int id,uint m,uint k);
[DllImport("user32.dll")]public static extern bool UnregisterHotKey(IntPtr h,int id);
public struct R{public int l,t,r,b;} [DllImport("user32.dll")]public static extern bool GetWindowRect(IntPtr h,out R r); public static void Hot(){keybd_event(17,0,0,UIntPtr.Zero);keybd_event(18,0,0,UIntPtr.Zero);keybd_event(68,0,0,UIntPtr.Zero);keybd_event(68,0,2,UIntPtr.Zero);keybd_event(18,0,2,UIntPtr.Zero);keybd_event(17,0,2,UIntPtr.Zero);}
public static void Tap(byte v){keybd_event(v,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(60);keybd_event(v,0,2,UIntPtr.Zero);}
public static bool Up(){var h=FindWindow("DesktopTilt.overlay",null);return h!=IntPtr.Zero&&IsWindowVisible(h)&&MonitorFromWindow(h,0)!=IntPtr.Zero;}}
"@
function Go($a){ $s=@{FilePath='C:\r\DesktopTilt.exe';PassThru=$true}; if($a){$s.ArgumentList=$a}; $p=Start-Process @s; $null=$p.Handle; Start-Sleep -Milliseconds 1500; $p }
function Gone($p,$ms){ $w=[Diagnostics.Stopwatch]::StartNew(); while([K]::Up() -and $w.ElapsedMilliseconds -lt $ms){Start-Sleep -Milliseconds 20}; if([K]::Up()){'STILL UP'}else{"gone after $($w.ElapsedMilliseconds) ms"} }
foreach($t in '--test-hang-render','--test-hang-ui','--test-crash'){ $p=Go $t; [K]::Hot(); Start-Sleep -Milliseconds 1000; "$t up=$([K]::Up())"; "  "+(Gone $p 8000); $null=$p.WaitForExit(2000); "  exit=$($p.ExitCode)"; if(!$p.HasExited){$p.Kill()} }
$p=Go; $f0=[K]::GetForegroundWindow(); [K]::Hot(); Start-Sleep -Milliseconds 280; "Esc in mid-entrance, up=$([K]::Up()) focus kept=$($f0 -eq [K]::GetForegroundWindow())"; [K]::Tap(27); "  "+(Gone $p 5000)
[K]::Hot(); Start-Sleep 1; [K]::Tap(16); Start-Sleep -Milliseconds 700; [K]::Tap(16); Start-Sleep -Milliseconds 300; "Shift twice, up=$([K]::Up())"; [K]::Tap(27); "  "+(Gone $p 5000); "alive after normal use: $(!$p.HasExited)"
gps msedge -ea 0|spps -force; Start-Sleep 2; Start-Process msedge.exe '--no-first-run --start-fullscreen --new-window file:///C:/r/anim.html'; Start-Sleep 5; $r=New-Object K+R; $null=[K]::GetWindowRect([K]::GetForegroundWindow(),[ref]$r); "foreground rect $($r.l),$($r.t),$($r.r),$($r.b)"; [K]::Hot(); Start-Sleep -Milliseconds 700; "full-screen browser in front: up=$([K]::Up())"; [K]::Tap(27); "  "+(Gone $p 5000)
[K]::Tap(122); Start-Sleep 1; gps msedge|spps -force; Start-Sleep 1
$n=Start-Process notepad.exe -WindowStyle Maximized -PassThru; Start-Sleep 3; [K]::Hot(); Start-Sleep -Milliseconds 700; "maximised window in front: up=$([K]::Up())"; [K]::Tap(27); "  "+(Gone $p 5000); gps notepad -ea 0|spps -force
Start-Process C:\r\DesktopTilt.exe --quit -Wait; Start-Sleep -Milliseconds 500; "after --quit exited=$($p.HasExited)"; gc DesktopTilt.log
"--- hotkey taken"; $r=[K]::RegisterHotKey([IntPtr]::Zero,77,3,68); $p=Go; gc DesktopTilt.log -TotalCount 1; Start-Process C:\r\DesktopTilt.exe --quit -Wait; $null=[K]::UnregisterHotKey([IntPtr]::Zero,77)
"--- fp16 path"; $ini=gc DesktopTilt.ini -raw -Encoding UTF8; Start-Sleep -Milliseconds 500; ($ini+"`r`nforce_format = 16`r`n")|Set-Content DesktopTilt.ini -Encoding UTF8; Start-Process C:\r\DesktopTilt.exe '--align C:\r\align16.txt --force' -Wait; gc align16.txt; gc DesktopTilt.log | sls output,DuplicateOutput; $ini|Set-Content DesktopTilt.ini -Encoding UTF8
