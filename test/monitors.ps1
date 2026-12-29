# The overview with two monitors or more. Runs in the guest, on its desktop, beside DesktopTilt.exe, its ini (hotkey Ctrl+Alt+D, no stacks) and
# monprobe.exe; docs/development.md says how the VM gets two. -Do: which parts, each about half a minute.
param([string]$Do='where,windows,pins,full,menu,align')
Set-Location $PSScriptRoot
Add-Type @"
using System;using System.Text;using System.Collections.Generic;using System.Runtime.InteropServices;
public static class M{[DllImport("user32.dll")]static extern void keybd_event(byte v,byte s,uint f,UIntPtr e);
[DllImport("user32.dll")]static extern void mouse_event(uint f,int x,int y,int d,UIntPtr e);
[DllImport("user32.dll")]public static extern bool SetCursorPos(int x,int y);
[DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern IntPtr FindWindow(string c,string t);
[DllImport("user32.dll")]static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")]static extern IntPtr MonitorFromWindow(IntPtr h,uint f);
[DllImport("user32.dll")]public static extern bool SetProcessDpiAwarenessContext(IntPtr c);
[DllImport("user32.dll")]public static extern bool SetWindowPos(IntPtr h,IntPtr a,int x,int y,int w,int t,uint f);
[DllImport("user32.dll")]public static extern IntPtr GetForegroundWindow();
public struct R{public int l,t,r,b;} [DllImport("user32.dll")]static extern bool GetWindowRect(IntPtr h,out R r);
delegate bool E(IntPtr h,IntPtr d,ref R r,IntPtr l); [DllImport("user32.dll")]static extern bool EnumDisplayMonitors(IntPtr d,IntPtr c,E f,IntPtr l);
public static List<R> All(){var v=new List<R>();EnumDisplayMonitors(IntPtr.Zero,IntPtr.Zero,delegate(IntPtr h,IntPtr d,ref R r,IntPtr l){v.Add(r);return true;},IntPtr.Zero);return v;}
public static void Keys(params byte[] k){foreach(var v in k)keybd_event(v,0,0,UIntPtr.Zero);for(int i=k.Length;i-->0;)keybd_event(k[i],0,2,UIntPtr.Zero);}
public static void Down(byte v){keybd_event(v,0,0,UIntPtr.Zero);} public static void Release(byte v){keybd_event(v,0,2,UIntPtr.Zero);}
public static void Click(){mouse_event(2,0,0,0,UIntPtr.Zero);mouse_event(4,0,0,0,UIntPtr.Zero);}
[DllImport("user32.dll")]public static extern bool IsIconic(IntPtr h); [DllImport("user32.dll")]static extern bool ShowWindow(IntPtr h,int n); [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern IntPtr FindWindowEx(IntPtr p,IntPtr a,string c,string t); [DllImport("dwmapi.dll")]static extern int DwmGetWindowAttribute(IntPtr h,int a,out R r,int n);
public static void HideTerminals(){foreach(var c in new[]{"CASCADIA_HOSTING_WINDOW_CLASS","ConsoleWindowClass"}){var h=IntPtr.Zero;while((h=FindWindowEx(IntPtr.Zero,h,c,null))!=IntPtr.Zero)if(IsWindowVisible(h))ShowWindow(h,0);}}
// The pin of the only card on a screen of 2560 x 1440: the card has the shape of the window (CardPainter::High), and the perspective is that of vdprobe's OnScreen.
public static int PinY(IntPtr h){R r;DwmGetWindowAttribute(h,9,out r,16);double high=56+Math.Round(420.0*(r.b-r.t)/(r.r-r.l));return (int)Math.Round(720+(22-high/2)/.98153);}
public static void Menu(){keybd_event(160,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(40);mouse_event(8,0,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(40);mouse_event(16,0,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(40);keybd_event(160,0,2,UIntPtr.Zero);}
public static void ClickTitle(IntPtr h){R r;GetWindowRect(h,out r);SetCursorPos(r.l+200,r.t+16);System.Threading.Thread.Sleep(60);Click();}
static IntPtr V(){return FindWindow("DesktopTilt.overlay",null);} public static bool Up(){var h=V();return h!=IntPtr.Zero&&IsWindowVisible(h)&&MonitorFromWindow(h,0)!=IntPtr.Zero;}
public static string Where(){R r;GetWindowRect(V(),out r);return r.l+","+r.t+","+r.r+","+r.b;}}
"@
$null=[M]::SetProcessDpiAwarenessContext([IntPtr](-4)); $all=[M]::All(); $bad=0; $log="$PSScriptRoot\DesktopTilt.log"
function Check($what,$ok){ "$(if($ok){'ok  '}else{'FAIL'}): $what"; if(!$ok){$script:bad++} }
function Name($m){ "$($m.l),$($m.t),$($m.r),$($m.b)" }
function At($m){ $null=[M]::SetCursorPos([int](($m.l+$m.r)/2)+300,[int](($m.t+$m.b)/2)); Start-Sleep -Milliseconds 80 }
function Until($up,$ms=3000){ $w=[Diagnostics.Stopwatch]::StartNew(); while([M]::Up() -ne $up -and $w.ElapsedMilliseconds -lt $ms){Start-Sleep -Milliseconds 10}; [M]::Up() -eq $up }
function Open(){ [M]::Keys(17,18,68); $null=Until $true; Start-Sleep -Milliseconds 900 }
function Shut(){ if([M]::Up()){ [M]::Keys(17,18,68) }; $null=Until $false; Start-Sleep -Milliseconds 300 }
function Run($a){ $s=@{FilePath="$PSScriptRoot\DesktopTilt.exe";PassThru=$true}; if($a){$s.ArgumentList=$a}; $p=Start-Process @s; $null=$p.Handle; $p }
function Quit($p){ Start-Process "$PSScriptRoot\DesktopTilt.exe" --quit -Wait; if(!$p.WaitForExit(4000)){ Check 'quits' $false; $p.Kill() } }
function Window($m,$k){ $p=Start-Process charmap.exe -PassThru; for($n=0;$n -lt 60 -and [int64]$p.MainWindowHandle -eq 0;$n++){Start-Sleep -Milliseconds 50;$p.Refresh()}; $null=[M]::SetWindowPos($p.MainWindowHandle,[IntPtr]::Zero,$m.l+80+420*$k,$m.t+80+90*$k,0,0,0x15); Start-Sleep -Milliseconds 100; $p }
function Close-Made(){ $script:made|%{ if($_ -and !$_.HasExited){$_.Kill()} }; $script:made=@(); Start-Sleep -Milliseconds 300 }
function Set-Ini($line){ ($keep+"`r`n$line`r`n")|Set-Content DesktopTilt.ini -Encoding UTF8; Start-Sleep -Milliseconds 400 }
if($all.Count -lt 2){ 'needs two monitors'; return }
"monitors: $(($all|%{Name $_}) -join '  ')"; $keep=Get-Content DesktopTilt.ini -Raw -Encoding UTF8; $parts=$Do -split ','; $made=@()
try{
if($parts -contains 'where'){ At $all[0]; $p=Run; Start-Sleep 2
 foreach($m in $all[0],$all[1],$all[0]){ At $m; Open; Check "opens on $(Name $m)" ([M]::Up() -and [M]::Where() -eq (Name $m)); Shut }
 Open; At $all[1]; Start-Sleep -Milliseconds 300; Check 'stays where it is when the pointer leaves' ([M]::Up() -and [M]::Where() -eq (Name $all[0])); Shut; Check 'the hotkey closes it from there' (![M]::Up()); Open; Check 'and opens it where the pointer is now' ([M]::Where() -eq (Name $all[1])); Shut
 Set-Ini 'open_on = primary'; $main=$all|?{$_.l -eq 0 -and $_.t -eq 0}; foreach($m in $all){ At $m; Open; Check "open_on = primary, pointer on $(Name $m)" ([M]::Where() -eq (Name $main)); Shut }
 Set-Content DesktopTilt.ini $keep -Encoding UTF8 -NoNewline; Quit $p; gc $log | sls 'on \\\\|lost|cycle' | %{ '      '+($_.Line -replace ' \(dup.*?\), \d+ animated frames','' -replace '; windows.*','') } }
if($parts -contains 'windows'){   # Win+Tab, Tab goes to the window used before on this monitor, though one on the other was used in between
 $a=Window $all[0] 0; $b=Window $all[0] 1; $c=Window $all[1] 0; $made+=$a,$b,$c; Set-Ini 'take_win_tab = 1'; At $all[0]; $p=Run; Start-Sleep 2
 foreach($w in $b,$a,$c){
 [M]::ClickTitle($w.MainWindowHandle); Start-Sleep -Milliseconds 300; if([M]::GetForegroundWindow() -ne $w.MainWindowHandle){ 'a test window did not come to the front' } }; At $all[0]
 function Tabs($n){ [M]::Down(91); foreach($i in 1..$n){ [M]::Keys(9); Start-Sleep -Milliseconds 500 }; [M]::Release(91); $null=Until $false; Start-Sleep -Milliseconds 300; $f=[M]::GetForegroundWindow(); if($f -eq $a.MainWindowHandle){'a'}elseif($f -eq $b.MainWindowHandle){'b'}elseif($f -eq $c.MainWindowHandle){'c'}else{"another one"} }
 $r=Tabs 2; Check "the last window of this monitor: $r" ($r -eq 'a'); $r=Tabs 2; Check "the one before it: $r" ($r -eq 'b'); At $all[1]; $r=Tabs 2; Check "on the other monitor: $r" ($r -eq 'c')
 Quit $p; Close-Made; Set-Content DesktopTilt.ini $keep -Encoding UTF8 -NoNewline }
if($parts -contains 'pins'){   # pinned on the primary monitor (2560 x 1440, with no other window than this one: the terminal of the test is hidden), and chosen with its key on the other one
 $main=$all|?{ $_.l -eq 0 -and $_.t -eq 0 -and $_.r -eq 2560 -and $_.b -eq 1440 }; $far=$all|?{ $_.l -ne 0 }|select -First 1; if(!$main){ 'pins: the primary monitor has to be 2560 x 1440' } else {
 [M]::HideTerminals(); $a=Window $main 0; $b=Window $far 0; $made+=$a,$b; $pin=[M]::PinY($a.MainWindowHandle); At $main; $p=Run; Start-Sleep 2; [M]::ClickTitle($a.MainWindowHandle); Start-Sleep -Milliseconds 300
 At $far; Open; [M]::Keys(49); Start-Sleep -Milliseconds 600; Check 'nothing is pinned yet' ([M]::Up()); Shut
 At $main; Open; foreach($d in 40,20,0){ $null=[M]::SetCursorPos(2402-$d,$pin+$d); Start-Sleep -Milliseconds 60 }; Start-Sleep -Milliseconds 400; [M]::Click(); Start-Sleep -Milliseconds 900; Check 'the click on the pin leaves the overview open' ([M]::Up()); Shut
 [M]::ClickTitle($b.MainWindowHandle); Start-Sleep -Milliseconds 300; At $far; Open; Check 'on the other monitor' ([M]::Where() -eq (Name $far)); [M]::Keys(49); $shut=Until $false; Start-Sleep -Milliseconds 300; Check 'its key switches to it from there' ($shut -and [M]::GetForegroundWindow() -eq $a.MainWindowHandle); Quit $p; Close-Made } }
if($parts -contains 'full'){   # a full-screen window keeps the overview off its own monitor only
 Add-Type -AssemblyName System.Windows.Forms; Set-Ini 'block_fullscreen = 2'; $p=Run; Start-Sleep 2
 foreach($i in 0,1){ $m=$all[$i]; $o=$all[1-$i]; $f=New-Object Windows.Forms.Form; $f.FormBorderStyle='None'; $f.StartPosition='Manual'; $f.SetBounds($m.l,$m.t,$m.r-$m.l,$m.b-$m.t); $f.Show(); [Windows.Forms.Application]::DoEvents(); At $m; [M]::Click(); foreach($k in 1..10){ [Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 30 }
  if([M]::GetForegroundWindow() -ne $f.Handle){ 'the full-screen window did not come to the front' }
  [M]::Keys(17,18,68); Start-Sleep -Milliseconds 700; Check "full screen on $(Name $m): does not open there" (![M]::Up()); if([M]::Up()){ Shut }
  At $o; Open; Check "but on $(Name $o)" ([M]::Up() -and [M]::Where() -eq (Name $o)); Shut; $f.Close(); $f.Dispose(); [Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 300 }
 Quit $p; Set-Content DesktopTilt.ini $keep -Encoding UTF8 -NoNewline }
if($parts -contains 'menu'){   # the menu of a window opens beside the pointer on either monitor, and its rows are where the log says
 function Menus { @(gc $log -Encoding UTF8 | sls ' menu: (\d+)x(\d+) at (-?\d+),(-?\d+); minimize (-?\d+),(-?\d+)') }
 $p=Run; Start-Sleep 2; foreach($m in $all){ $a=Window $m 0; $made+=$a; [M]::ClickTitle($a.MainWindowHandle); Start-Sleep -Milliseconds 300; At $m; Open; $x=[int]($m.l+($m.r-$m.l)*.88); $done=$false; $in=$true; $seen=''
  foreach($part in .5,.42,.58,.35,.65){ if($done){ break }; $y=[int]($m.t+($m.b-$m.t)*$part); foreach($d in 30,15,0){ $null=[M]::SetCursorPos($x-$d,$y); Start-Sleep -Milliseconds 40 }; Start-Sleep -Milliseconds 300; $n=(Menus).Count; [M]::Menu(); Start-Sleep -Milliseconds 600; $l=Menus; if($l.Count -le $n){ continue }
   $g=$l[-1].Matches[0].Groups; $w=[int]$g[1].Value; $h=[int]$g[2].Value; $mx=[int]$g[3].Value; $my=[int]$g[4].Value; $seen="${w}x$h at $mx,$my"; $in=$in -and $mx -ge $m.l -and $my -ge $m.t -and $mx+$w -le $m.r -and $my+$h -le $m.b -and ($mx -gt $x -or $mx+$w -lt $x)
   $null=[M]::SetCursorPos([int]$g[5].Value,[int]$g[6].Value); Start-Sleep -Milliseconds 200; [M]::Click(); Start-Sleep -Milliseconds 700; $done=[M]::IsIconic($a.MainWindowHandle) }
  Check "the menu on $(Name $m) minimizes the window ($seen)" ($done -and [M]::Up()); Check 'and lies on that monitor, beside the pointer' ($in -and $seen); Shut }
 Quit $p; Close-Made }
if($parts -contains 'align'){ foreach($m in $all){ At $m; foreach($k in 'align','livealign'){ ri "$k.txt" -ea 0; $p=Run "--$k $PSScriptRoot\$k.txt --force"; if(!$p.WaitForExit(20000)){ $p.Kill() }; $l=gc "$k.txt" -ea 0 | ?{ $_ -match 'before: ' -and $_ -notmatch 'sanity' };   # the caret of a window can blink after that
  Check "$k on $(Name $m)" ($l -and !($l | ?{ $_ -notmatch ': 0 of ' })); $l | ?{ $_ -notmatch ': 0 of ' } | %{ "      $_" } } } }
if($parts -contains 'shots'){ $i=0; foreach($m in $all){ $made+=Window $m 0; $made+=Window $m 1 }; foreach($m in $all){ At $m; $p=Run "--shots $PSScriptRoot\sh$i --force"; if(!$p.WaitForExit(60000)){ $p.Kill() }; "shots of $(Name $m) in sh$i"; $i++ } }
}finally{ Set-Content DesktopTilt.ini $keep -Encoding UTF8 -NoNewline; Close-Made }
"$bad failed"
