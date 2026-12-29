# Desktops whose wallpaper file is gone, comes back, is replaced or is half written (issue 22): what their pictures in the row
# at the bottom of the overview look like. Runs on the host and drives the VM; about a minute for each part. 2560x1440, no other window open.
# Needs build.ps1 main, settings and vdprobe. Before the fix the pictures of the desktops without a file were black.
#   test\wallpaper.ps1                      the build in bin\
#   test\wallpaper.ps1 -Part looks          only the pictures; memory: only whether changing the wallpaper again and again takes memory
#   test\wallpaper.ps1 -Exe other.exe       another build of the program
#   test\wallpaper.ps1 -Pictures <folder>   keeps the pictures of the screen
# Afterwards the wallpaper is Windows' own again, and one desktop is left.
param([string]$Exe = '', [string]$Pictures = '', [ValidateSet('all', 'looks', 'memory')][string]$Part = 'all')
. "$PSScriptRoot\vm.ps1"; Add-Type -AssemblyName System.Drawing; $ten = $env:DT_VM -eq '10'; $script:bad = 0
if (!$Pictures) { $Pictures = "$env:TEMP\rg-wallpaper" }; $null = New-Item -ItemType Directory -Force $Pictures; $Pictures = (Resolve-Path $Pictures).Path
PSG 'gps DesktopTilt,vdprobe -ea 0 | spps -force' | Out-Null; Deploy; if ($Exe) { Put (Resolve-Path $Exe).Path C:\r\DesktopTilt.exe }; Put "$PSScriptRoot\..\obj\vdprobe.exe" C:\r\vdprobe.exe
$common = @'
cd C:\r; Add-Type @"
using System;using System.Runtime.InteropServices;
public static class K{[DllImport("user32.dll")]public static extern void keybd_event(byte v,byte s,uint f,UIntPtr e);
[DllImport("user32.dll",CharSet=CharSet.Unicode)]public static extern IntPtr FindWindow(string c,string t);
[DllImport("user32.dll")]public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")]public static extern IntPtr MonitorFromWindow(IntPtr h,uint f);
public static void Hot(){keybd_event(17,0,0,UIntPtr.Zero);keybd_event(18,0,0,UIntPtr.Zero);keybd_event(68,0,0,UIntPtr.Zero);keybd_event(68,0,2,UIntPtr.Zero);keybd_event(18,0,2,UIntPtr.Zero);keybd_event(17,0,2,UIntPtr.Zero);}
public static bool Up(){var h=FindWindow("DesktopTilt.overlay",null);return h!=IntPtr.Zero&&IsWindowVisible(h)&&MonitorFromWindow(h,0)!=IntPtr.Zero;}}
"@
function On($n, $f) { .\vdprobe.exe go $n | Out-Null; Start-Sleep -Milliseconds 600; .\vdprobe.exe paper $f }
function Tilt { gps DesktopTilt -ea 0 | spps -force; Start-Sleep -Milliseconds 300; Start-Process C:\r\DesktopTilt.exe; Start-Sleep 2 }
function Close { if ([K]::Up()) { [K]::Hot(); Start-Sleep -Milliseconds 900 } }
function Begin($from, $to, $part) { $x = [IO.File]::ReadAllBytes($from); if ($part) { $x = $x[0..([int]($x.Length * $part))] }; [IO.File]::WriteAllBytes($to, $x) }
'@
# Closes the overview, does something on the desktop of the VM, opens it again and gives the colours of the desktops from the second on.
function Look([string]$name, [string]$do) {
  $o = PSG -I "$common`r`nClose`r`n$do`r`nfor(`$i=0;`$i -lt 3 -and ![K]::Up();`$i++){ [K]::Hot(); Start-Sleep -Milliseconds 700 }; Start-Sleep -Milliseconds 1200; `"view up `$([K]::Up())`""; $f = "$Pictures\$name.png"; ri $f -ea 0; $null = Shot $f; Write-Host "--- $name`r`n$o"
  $b = [Drawing.Bitmap]::FromFile($f); $k = $b.Width / 2560
  $c = foreach ($i in 2..6) { $r = $g = $u = 0; for ($y = -20; $y -lt 20; $y += 4) { for ($x = -50; $x -lt 50; $x += 4) { $p = $b.GetPixel([int]((998 + ($i - 3.5) * 252 + $x) * $k), [int]((1274 + $y) * $k)); $r += $p.R; $g += $p.G; $u += $p.B } }; , @([int]($r / 250), [int]($g / 250), [int]($u / 250)) }
  $b.Dispose(); $c
}
$colours = @{ green = 30, 150, 60; blue = 30, 70, 210; pink = 210, 40, 160; orange = 230, 130, 20; brown = 128, 64, 32; black = 0, 0, 0 }
function Same($a, $b) { foreach ($k in 0..2) { if ([Math]::Abs($a[$k] - $b[$k]) -gt 14) { return $false } }; $true }
# want: for desktops 2 to 6. In Windows 10 all desktops have the wallpaper of the first.
function Check($c, [string[]]$want, [string[]]$why) { foreach ($i in 0..4) { $w = if ($ten -and $want.Count -gt 1) { 'green' } elseif ($want.Count -gt 1) { $want[$i] } else { $want[0] }; $ok = Same $c[$i] $colours[$w]; if (!$ok) { $script:bad++ }; Write-Host "$(if ($ok) { 'ok  ' } else { 'FAIL' }): desktop $($i + 2) is $w ($($c[$i] -join ' '))$(if ($why) { ', ' + $why[$i] })" } }
function Lit($c) { foreach ($i in 0..4) { $ok = ($c[$i] | measure -Sum).Sum -gt 90; if (!$ok) { $script:bad++ }; Write-Host "$(if ($ok) { 'ok  ' } else { 'FAIL' }): desktop $($i + 2) is not black ($($c[$i] -join ' '))" } }
$make = "Add-Type -AssemblyName System.Drawing; ri C:\r\w -Recurse -Force -ea 0; mkdir C:\r\w, C:\r\keep, C:\r\slides -Force | Out-Null`r`n" + (($colours.Keys | % { "`$b=New-Object Drawing.Bitmap 1920,1080; `$g=[Drawing.Graphics]::FromImage(`$b); `$g.Clear([Drawing.Color]::FromArgb($($colours[$_] -join ','))); `$b.Save('C:\r\keep\$_.jpg','Jpeg'); `$b.Save('C:\r\keep\$_.png','Png')" }) -join "`r`n") +
  "`r`n`$r=New-Object Random 1; for(`$i=0;`$i -lt 900;`$i++){ `$g.FillRectangle((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(230,130,20))),`$r.Next(1900),`$r.Next(1000),90,90) }; `$g.Clear([Drawing.Color]::FromArgb(230,130,20)); for(`$i=0;`$i -lt 900;`$i++){ `$g.FillRectangle([Drawing.Brushes]::White,`$r.Next(1900),`$r.Next(200),9,9) }; `$b.Save('C:\r\keep\busy.jpg','Jpeg'); `$x=[IO.File]::ReadAllBytes('C:\r\keep\busy.jpg'); [IO.File]::WriteAllBytes('C:\r\keep\half.jpg',`$x[0..([int](`$x.Length/3))])`r`ncopy C:\r\keep\green.jpg C:\r\w\1.jpg; copy C:\r\keep\blue.jpg C:\r\w\2.jpg; copy C:\r\keep\pink.png C:\r\w\3.png; copy C:\r\keep\blue.jpg C:\r\w\4.jpg; copy C:\r\keep\blue.jpg C:\r\w\5.jpg; copy C:\r\keep\orange.jpg C:\r\w\6.jpg; copy C:\r\keep\blue.jpg,C:\r\keep\pink.jpg C:\r\slides"
PSG $make
if ($Part -ne 'memory') {
  $c = Look '1-one-gone-before-the-start' '.\vdprobe.exe keep 1; .\vdprobe.exe make 6; foreach ($i in 2, 4, 5, 6) { On $i "C:\r\w\$i.jpg" | Out-Null }; On 3 C:\r\w\3.png | Out-Null; On 1 C:\r\w\1.jpg | Out-Null; ri C:\r\w\2.jpg; .\vdprobe.exe papers; Tilt'
  Check $c green, pink, blue, blue, orange 'its file gone before the start', 'there', 'there', 'there', 'there'
  $c = Look '2-gone-while-it-runs' 'ri C:\r\w\3.png, C:\r\w\4.jpg; Begin C:\r\keep\pink.jpg C:\r\w\5.jpg; Begin C:\r\keep\busy.jpg C:\r\w\6.jpg .3'
  Check $c green, pink, blue, pink, orange 'still gone', 'its file gone meanwhile', 'its file gone meanwhile', 'another picture under the same name', 'its file half written'
  $c = Look '3-back' 'Begin C:\r\keep\brown.jpg C:\r\w\4.jpg; Begin C:\r\keep\blue.jpg C:\r\w\6.jpg; Begin C:\r\keep\pink.png C:\r\w\3.png .001; ri C:\r\w\5.jpg; Begin C:\r\keep\busy.jpg C:\r\w\2.jpg .3'
  Check $c green, pink, brown, pink, blue 'half written, never seen whole', 'only begun', 'back with another picture', 'gone', 'finished'
  $c = Look '4-all-gone-before-the-start' 'gps DesktopTilt | spps -force; ri C:\r\w\*; .\vdprobe.exe papers; Tilt'; Check $c green
  $c = Look '5-black' '.\vdprobe.exe colour 000000'; Check $c black
  $c = Look '6-brown' '.\vdprobe.exe colour 804020; Tilt'; Check $c brown
  $c = Look '7-slides' '.\vdprobe.exe colour 000000 | Out-Null; .\vdprobe.exe slides C:\r\slides'; Lit $c; $was = $c
  $c = Look '8-slides-gone' 'ri C:\r\slides\*; Tilt; dir $env:APPDATA\Microsoft\Windows\Themes | select Name, Length'; Lit $c; if (!(Same $c[0] $was[0])) { $script:bad++; Write-Host 'FAIL: not the picture from before' }
}
if ($Part -ne 'looks') {
# A wallpaper program: a new file each time, the one before deleted. Neither the memory nor the handles may grow with it.
$o = PSG -I ($common + @'

Close; .\vdprobe.exe make 3
.\vdprobe.exe paper C:\r\keep\green.jpg | Out-Null; Tilt; $p = gps DesktopTilt | ? { (gcim Win32_Process -Filter "ProcessId=$($_.Id)").CommandLine -notmatch '--capture' }
function Mem { $s = (Get-Counter "\GPU Process Memory(pid_$($p.Id)_*)\Shared Usage", "\GPU Process Memory(pid_$($p.Id)_*)\Dedicated Usage" -ea 0).CounterSamples | measure CookedValue -Maximum; $p.Refresh(); "{0:n0} MB of graphics memory, {1:n0} MB private, {2} handles" -f ($s.Maximum / 1MB), ($p.PrivateMemorySize64 / 1MB), $p.HandleCount }
for ($i = 1; $i -le 8; $i++) { copy C:\r\keep\blue.jpg "C:\r\w\r$i.jpg"; On 2 "C:\r\w\r$i.jpg" | Out-Null; .\vdprobe.exe go 1 | Out-Null; Start-Sleep -Milliseconds 600; ri "C:\r\w\r$($i-1).jpg" -ea 0; [K]::Hot(); Start-Sleep -Milliseconds 1300; Close; if ($i -in 2, 5, 8) { "after $i wallpapers: $(Mem)" } }
.\vdprobe.exe keep 1; [K]::Hot(); Start-Sleep -Milliseconds 1300; Close; "one desktop left: $(Mem)"
Start-Process C:\r\DesktopTilt.exe --quit -Wait; Start-Sleep 1; $w = 'C:\Windows\Web\Wallpaper\Windows\img0.jpg'; .\vdprobe.exe paper $w; '--- log'; gc DesktopTilt.log | sls 'wallpaper|lost|abort|fail'
'@); Write-Host "--- memory`r`n$o"
} else { PSG -I "$common`r`nClose; .\vdprobe.exe keep 1; Start-Process C:\r\DesktopTilt.exe --quit -Wait; .\vdprobe.exe paper C:\Windows\Web\Wallpaper\Windows\img0.jpg; '--- log'; gc DesktopTilt.log | sls 'wallpaper|lost|abort|fail'" }
Write-Host "$script:bad failed; pictures in $Pictures"; exit $script:bad
