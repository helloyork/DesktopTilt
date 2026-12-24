# Recording without the view, in the VM: started before the view was ever up, quit half-way, a change
# of resolution before and during a recording. Leaves C:\r\video\*.mp4, sizes to be checked with ffprobe.
# With the special build: build.ps1 recording, Deploy -Keys -Recording.
cd C:\r
if (!((gc DesktopTilt.ini -raw) -match '(?m)^record_folder')) { 'FAIL: needs the special build: build.ps1 recording, Deploy -Keys -Recording'; exit 1 }
Remove-Item video -Recurse -ea 0; New-Item -ItemType Directory video | Out-Null
$ini = gc DesktopTilt.ini -raw -Encoding UTF8; ($ini -replace '(?m)^record_folder =[^\r\n#]*', 'record_folder = C:\r\video ') | Set-Content DesktopTilt.ini -Encoding UTF8
Add-Type 'using System;using System.Runtime.InteropServices;public static class M{[StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]public struct D{[MarshalAs(UnmanagedType.ByValTStr,SizeConst=32)]public string n;public ushort sv,dv,sz,ex;public uint f;public int x,y;public uint o,fo;public short c,du,yr,tt,co;[MarshalAs(UnmanagedType.ByValTStr,SizeConst=32)]public string fn;public ushort lp;public uint bpp,w,h,df,hz,a,b,cc,d,e,g,i,j;}
[DllImport("user32.dll",CharSet=CharSet.Unicode)]public static extern int ChangeDisplaySettingsW(ref D d,uint f);[DllImport("user32.dll",CharSet=CharSet.Unicode)]public static extern int ChangeDisplaySettingsW(IntPtr d,uint f);
public static int Set(uint w,uint h){var d=new D();d.sz=(ushort)Marshal.SizeOf(typeof(D));d.f=0x180000;d.w=w;d.h=h;return ChangeDisplaySettingsW(ref d,0);}public static int Back(){return ChangeDisplaySettingsW(IntPtr.Zero,0);}}'
function Rec { Start-Process .\DesktopTilt.exe --record -Wait }
function Done($n) { for ($i = 0; $i -lt 40 -and @(gc DesktopTilt.log | sls 'recording finished').Count -lt $n; $i++) { Start-Sleep -Milliseconds 250 } }
try {
  $p = Start-Process .\DesktopTilt.exe -PassThru; $null = $p.Handle; Start-Sleep 2
  "first thing after the start"; Rec; Start-Sleep 3; Rec; Done 1
  "after a change of resolution: $([M]::Set(1920,1080))"; Start-Sleep 3; Rec; Start-Sleep 3
  "resolution changes back half-way: $([M]::Back())"; Done 2; $n = @(gc DesktopTilt.log | sls 'recording finished').Count; "$(if ($n -eq 2) {'ok  '} else {'FAIL'}): the change ends the recording ($n finished)"; Start-Sleep 2
  "quit half-way"; Rec; Start-Sleep 3; Start-Process .\DesktopTilt.exe --quit; "exited $($p.WaitForExit(8000)) code $($p.ExitCode)"
  "without a running program"; Rec; Start-Sleep 1; "running: $([bool](gps DesktopTilt -ea 0))"
} finally { $null = [M]::Back(); $ini | Set-Content DesktopTilt.ini -Encoding UTF8 }
gc DesktopTilt.log | sls 'record|lost|abort|output|Duplicate'; ls video | % { "$($_.Name) $($_.Length)" }
$i = 0; ls video\*.mp4 | % { copy $_ "C:\r\q$((++$i)).mp4" -Force }
