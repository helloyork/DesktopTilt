# The real mouse wheel over the column of cards, with Windows set to send the wheel to the window under the mouse (2, as
# Windows comes) and to the window that has the keyboard (0: Settings, Mouse, "Scroll inactive windows when hovering over
# them" turned off). Runs on the host and drives the VM; about a minute. Before the wheel was taken by a hook, 0 failed.
#   test\wheel.ps1                                    the build in bin\
#   test\wheel.ps1 -Exe obj\stage\DesktopTilt.exe     another build of the program
param([string]$Exe = '', [int[]]$Routing = @(2, 0))
. "$PSScriptRoot\vm.ps1"; Add-Type -AssemblyName System.Drawing
Deploy; if ($Exe) { Put (Resolve-Path $Exe).Path C:\r\DesktopTilt.exe }
$guest = @'
param([int]$Routing)
cd C:\r; Remove-Item wheel.up, wheel.go, wheel.done, wheel.end, wheel.txt -ea 0
function Wait($f) { for ($i = 0; $i -lt 150 -and !(Test-Path $f); $i++) { Start-Sleep -Milliseconds 200 } }
Add-Type @"
using System;using System.Runtime.InteropServices;
public static class W{[DllImport("user32.dll")]public static extern void keybd_event(byte v,byte s,uint f,UIntPtr e);
[DllImport("user32.dll")]public static extern bool SetProcessDPIAware();
[DllImport("user32.dll")]public static extern bool SetCursorPos(int x,int y);
[DllImport("user32.dll")]public static extern void mouse_event(uint f,int x,int y,uint d,UIntPtr e);
[DllImport("user32.dll")]public static extern bool SystemParametersInfo(uint a,uint u,ref uint p,uint f);
[DllImport("user32.dll",EntryPoint="SystemParametersInfo")]public static extern bool Set(uint a,uint u,IntPtr p,uint f);
[DllImport("user32.dll",CharSet=CharSet.Unicode)]public static extern IntPtr FindWindow(string c,string t);
[DllImport("user32.dll")]public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")]public static extern IntPtr MonitorFromWindow(IntPtr h,uint f);
[DllImport("user32.dll")]public static extern int GetSystemMetrics(int i);
public static void Hot(){keybd_event(17,0,0,UIntPtr.Zero);keybd_event(18,0,0,UIntPtr.Zero);keybd_event(68,0,0,UIntPtr.Zero);keybd_event(68,0,2,UIntPtr.Zero);keybd_event(18,0,2,UIntPtr.Zero);keybd_event(17,0,2,UIntPtr.Zero);}
public static uint Route(int set){if(set>=0)Set(0x201D,0,(IntPtr)set,0);uint v=9;SystemParametersInfo(0x201C,0,ref v,0);return v;}   // the value itself goes in the pointer; not kept across a restart
public static void Wheel(int d){mouse_event(0x0800,0,0,unchecked((uint)d),UIntPtr.Zero);}
public static bool Up(){var h=FindWindow("DesktopTilt.overlay",null);return h!=IntPtr.Zero&&IsWindowVisible(h)&&MonitorFromWindow(h,0)!=IntPtr.Zero;}}
"@
$null = [W]::SetProcessDPIAware(); $was = [W]::Route(-1)
$w = 1..10 | % { Start-Process charmap -PassThru }     # more cards than the column is high
$t = [Diagnostics.Stopwatch]::StartNew(); do { Start-Sleep -Milliseconds 300; $n = @($w | ? { $_.Refresh(); $_.MainWindowHandle -ne 0 }).Count } while ($n -lt 10 -and $t.Elapsed.TotalSeconds -lt 30); Start-Sleep 1     # with a busy host they take their time
$o = @("$n windows", "routing was $was, now $([W]::Route($Routing))")
[W]::SetCursorPos([W]::GetSystemMetrics(0) / 2, [W]::GetSystemMetrics(1) / 2) | Out-Null     # over the desktop, away from the cards
$dt = Start-Process C:\r\DesktopTilt.exe -PassThru; Start-Sleep 2; [W]::Hot(); Start-Sleep 4; $o += "up=$([W]::Up())"
'up' | Set-Content wheel.up; Wait wheel.go        # the host takes the first picture
[W]::Wheel(-360); Start-Sleep 2                   # three notches down
'done' | Set-Content wheel.done; Wait wheel.end   # the host takes the second
$o += "still up=$([W]::Up())"; $o += "program $(if ($dt.HasExited) { "ended with $($dt.ExitCode)" } else { "running" })"; [W]::Hot(); Start-Sleep 1; $o += "up after closing=$([W]::Up())"
Start-Process C:\r\DesktopTilt.exe --quit -Wait; $o += "routing back to $([W]::Route($was))"; $w | spps -Force -ea 0
$o += (gc DesktopTilt.log | sls 'wheel|lost|abort|another'); $o | Set-Content wheel.txt
'@
$g = "$env:TEMP\rg-wheel.ps1"; [IO.File]::WriteAllText($g, $guest, (New-Object Text.UTF8Encoding $true)); Put $g C:\r\wheel.ps1 | Out-Null
function There($f) { for ($i = 0; $i -lt 80; $i++) { if ((G fileExistsInGuest $x "C:\r\$f") -match 'The file exists') { return $true }; Start-Sleep -Milliseconds 300 }; $false }
# How much of the picture differs, in the part of the screen given as fractions of its width.
function Differ($a, $b, $x0, $x1) {
  $p = [Drawing.Bitmap]::FromFile($a); $q = [Drawing.Bitmap]::FromFile($b); $n = 0; $d = 0
  for ($y = 0; $y -lt $p.Height; $y += 4) { for ($x = [int]($p.Width * $x0); $x -lt [int]($p.Width * $x1); $x += 4) { $n++; $c = $p.GetPixel($x, $y); $e = $q.GetPixel($x, $y); if ([Math]::Abs($c.R - $e.R) + [Math]::Abs($c.G - $e.G) + [Math]::Abs($c.B - $e.B) -gt 40) { $d++ } } }
  $p.Dispose(); $q.Dispose(); [Math]::Round(100.0 * $d / $n, 1)
}
# A round is void when the view went away between the two pictures: with the VM at 3840x2160, a screenshot taken from outside
# can hold the picture inside for more than a second, and the watchdog then ends the program (exit code 101). It is run again.
$bad = 0
foreach ($r in $Routing) {
  $a = "$env:TEMP\rg-wheel-$r-a.png"; $b = "$env:TEMP\rg-wheel-$r-b.png"; $line = "routing ${r}: the view did not come up"; $ok = $false
  for ($try = 1; $try -le 4 -and !$ok; $try++) {
    ri $a, $b -ea 0; foreach ($f in 'wheel.up', 'wheel.go', 'wheel.done', 'wheel.end', 'wheel.txt') { G deleteFileInGuest $x "C:\r\$f" | Out-Null }   # of the round before: the guest takes a while to start
    G runProgramInGuest $x -noWait -interactive -activeWindow 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe' -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File C:\r\wheel.ps1 -Routing $r | Out-Null
    if (!(There wheel.up)) { continue }
    Shot $a | Out-Null; Put $g C:\r\wheel.go | Out-Null; $null = There wheel.done; Shot $b | Out-Null; Put $g C:\r\wheel.end | Out-Null; $null = There wheel.txt
    $o = "$env:TEMP\rg-wheel.txt"; Get-G C:\r\wheel.txt $o | Out-Null; $log = if (Test-Path $o) { (gc $o) -join '; ' }; ri $o -ea 0
    $col = Differ $a $b .72 1; $desk = Differ $a $b .05 .6; $there = $log -match 'still up=True' -and $desk -lt 5; $ok = $there -and $col -gt 5
    $line = "routing ${r}: $(if ($ok) { 'ok  ' } elseif (!$there) { 'VOID' } else { 'FAIL' }) the cards moved in $col% of the column (the desktop beside it: $desk%), try $try   [$log]   $a $b"
    if ($there) { break }
  }
  if (!$ok) { $bad++ }; $line
}
ri $g; "$bad failed"; exit $bad
