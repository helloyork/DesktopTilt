# Adding and removing desktops with the real mouse, inside the VM: 2560x1440, default looks, Ctrl+Alt+D (Deploy).
# Needs DesktopTilt.exe, DesktopTilt.ini and vdprobe.exe in C:\r. "tile", "cross" and "plus" only open the view with
# the mouse on the picture of the first desktop, on its cross or on the plus, for a picture taken from outside.
param([string]$What='')
cd C:\r
Add-Type @"
using System;using System.Runtime.InteropServices;
public static class K{[DllImport("user32.dll")]public static extern void keybd_event(byte v,byte s,uint f,UIntPtr e);
[DllImport("user32.dll")]public static extern bool SetProcessDPIAware();
[DllImport("user32.dll")]public static extern bool SetCursorPos(int x,int y);
[DllImport("user32.dll")]public static extern void mouse_event(uint f,int x,int y,uint d,UIntPtr e);
[DllImport("user32.dll",CharSet=CharSet.Unicode)]public static extern IntPtr FindWindow(string c,string t);
[DllImport("user32.dll")]public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")]public static extern IntPtr MonitorFromWindow(IntPtr h,uint f);
[DllImport("dwmapi.dll")]public static extern int DwmGetWindowAttribute(IntPtr h,int a,out int v,int n);
public static void Hot(){keybd_event(17,0,0,UIntPtr.Zero);keybd_event(18,0,0,UIntPtr.Zero);keybd_event(68,0,0,UIntPtr.Zero);keybd_event(68,0,2,UIntPtr.Zero);keybd_event(18,0,2,UIntPtr.Zero);keybd_event(17,0,2,UIntPtr.Zero);}
public static void Click(int x,int y,int then){SetCursorPos(x,y);System.Threading.Thread.Sleep(250);mouse_event(2,0,0,0,UIntPtr.Zero);mouse_event(4,0,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(then);}
public static bool Up(){var h=FindWindow("DesktopTilt.overlay",null);return h!=IntPtr.Zero&&IsWindowVisible(h)&&MonitorFromWindow(h,0)!=IntPtr.Zero;}
public static IntPtr Find(string c){return FindWindow(c,null);}
public static int Cloak(IntPtr h){int v=-1;DwmGetWindowAttribute(h,14,out v,4);return v;}}
"@
$null=[K]::SetProcessDPIAware(); $script:bad=0
$key='HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\VirtualDesktops'
function Count{ (gp $key).VirtualDesktopIDs.Length/16 }
function Current{ $k=gp $key; $now=$k.CurrentVirtualDesktop; if(!$now){ $now=(gp "HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\SessionInfo\$((gps -Id $PID).SessionId)\VirtualDesktops").CurrentVirtualDesktop }   # the second place: Windows 10
  $c=[BitConverter]::ToString($now); for($i=0;$i -lt $k.VirtualDesktopIDs.Length/16;$i++){ if([BitConverter]::ToString($k.VirtualDesktopIDs,16*$i,16) -eq $c){return $i+1} }; 0 }
function Check($n,$ok){ if(!$ok){$script:bad++}; "$(if($ok){'ok  '}else{'FAIL'}): $n (desktops $(Count), on $(Current), view up $([K]::Up()))" }
# where things are, as TileW, TileX and TileButton have it (row_x .39, all in 1440p pixels; the tilt moves them by a few)
function W($n){ $w=if($n -lt 16){(1900-28*($n+1)-112)/$n}else{(1900-28*($n-1))/$n}; [Math]::Min(224,$w) }
function X($i,$n){ 998+($i-1-($n-1)/2)*((W $n)+28) }
function Tile($i,$n){ [K]::Click((X $i $n),1290,900) }
function Cross($i,$n){ $w=W $n; $b=[Math]::Min(12,$w*.28125*.45)*17/12; [K]::Click((X $i $n)+$w/2-$b,1274-$w*.28125+$b,1100) }
function Plus($n,$then=1100){ $w=W $n; [K]::Click((X $n $n)+$w/2+28+[Math]::Min(28,$w*.225),1274,$then) }
gps DesktopTilt,vdprobe -ea 0 | spps -force; .\vdprobe.exe make 3 | Out-Null; .\vdprobe.exe go 1 | Out-Null; Start-Sleep 1
Start-Process C:\r\DesktopTilt.exe; Start-Sleep 2; [K]::Hot(); Start-Sleep 2
if($What){ $n=Count; $w=W $n; if($What -eq 'plus'){$p=((X $n $n)+$w/2+56),1274}elseif($What -eq 'cross'){$p=((X 1 $n)+$w/2-17),(1274-$w*.28125+17)}else{$p=(X 1 $n),1290}; [K]::SetCursorPos($p[0],$p[1]) | Out-Null; Start-Sleep 1; "mouse on the $What, $n desktops"; return }
while((Count) -gt 3){ Cross (Count) (Count) }
Check 'starts with three, on the first' ((Count) -eq 3 -and (Current) -eq 1 -and [K]::Up())
Plus 3; Check 'the plus adds one and stays' ((Count) -eq 4 -and (Current) -eq 1 -and [K]::Up())
Cross 4 4; Check 'the cross removes it' ((Count) -eq 3 -and (Current) -eq 1 -and [K]::Up())
Tile 2 3; Check 'a click beside the cross only switches' ((Count) -eq 3 -and (Current) -eq 2 -and [K]::Up())
[K]::Hot(); Start-Sleep 1; Start-Process .\vdprobe.exe 'child G' -NoNewWindow; Start-Sleep 2; $g=[K]::Find('VdGreen'); [K]::Hot(); Start-Sleep 2
Tile 1 3; Check 'back on the first; the window is on the second' ((Current) -eq 1 -and $g -ne 0 -and [K]::Cloak($g) -gt 0)
Cross 2 3; Check 'removing the second: its window moves to the first' ((Count) -eq 2 -and (Current) -eq 1 -and [K]::Up() -and [K]::Cloak($g) -eq 0)
Cross 1 2; Start-Sleep 1; Check 'removing the first while on it: its windows move on' ((Count) -eq 1 -and (Current) -eq 1 -and [K]::Up() -and [K]::Cloak($g) -eq 0)
Cross 1 1; Check 'the last one has no cross and stays' ((Count) -eq 1 -and [K]::Up())
for($n=1;$n -lt 16;$n++){ Plus $n 900 }; Check 'the plus stays within reach up to sixteen' ((Count) -eq 16 -and [K]::Up())
Plus 16; Check 'sixteen is the most' ((Count) -eq 16)
if(![K]::Up()){ [K]::Hot(); Start-Sleep 2 }
for($n=16;$n -gt 3;$n--){ Cross $n $n }; Check 'down to three again' ((Count) -eq 3 -and [K]::Up())
if([K]::Up()){ [K]::Hot(); Start-Sleep 1 }; Check 'closes' (![K]::Up()); "$script:bad failed"
Start-Process C:\r\DesktopTilt.exe --quit -Wait; gps vdprobe -ea 0 | spps -force; gc DesktopTilt.log | sls 'FAILED|still on|failed'
