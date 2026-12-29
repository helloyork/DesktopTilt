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
public static void Hot(){keybd_event(17,0,0,UIntPtr.Zero);keybd_event(18,0,0,UIntPtr.Zero);keybd_event(68,0,0,UIntPtr.Zero);keybd_event(68,0,2,UIntPtr.Zero);keybd_event(18,0,2,UIntPtr.Zero);keybd_event(17,0,2,UIntPtr.Zero);}
public static void Click(int x,int y){SetCursorPos(x,y);System.Threading.Thread.Sleep(250);mouse_event(2,0,0,0,UIntPtr.Zero);mouse_event(4,0,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(700);}
public static bool Up(){var h=FindWindow("DesktopTilt.overlay",null);return h!=IntPtr.Zero&&IsWindowVisible(h)&&MonitorFromWindow(h,0)!=IntPtr.Zero;}}
"@
$null=[K]::SetProcessDPIAware()
Start-Process C:\r\DesktopTilt.exe; Start-Sleep 2; [K]::Hot(); Start-Sleep 1
# coordinates are for 2560x1440 and three desktops, starting on the first (.\vdprobe.exe make 3; .\vdprobe.exe go 1); four windows on
# the second (charmap will do). It waits for C:\r\mouse.go. Right: tile up=True, card up=False
[K]::Click(998,1270); "clicked tile 2, up=$([K]::Up())"; .\vdprobe.exe make 3
[K]::Click(2230,560); "clicked a card, up=$([K]::Up())"
'ready' | Set-Content C:\r\mouse.ready
for($i=0;$i -lt 100 -and !(Test-Path C:\r\mouse.go);$i++){Start-Sleep -Milliseconds 200}
[K]::Click(900,600); "clicked the desktop, up=$([K]::Up())"; .\vdprobe.exe make 3
ri C:\r\mouse.* ; Start-Process C:\r\DesktopTilt.exe --quit -Wait
