# Run on an interactive Windows desktop with the user's regular DesktopTilt exited.
# Only disposable WinForms windows and the exact portable instance are controlled.
param([Parameter(Mandatory=$true)][string]$PortableFolder,[string]$OutputCsv,[switch]$HoverOnly,[switch]$CloseOnly,[switch]$ConfirmIsolatedDesktop)
$ErrorActionPreference = 'Stop'
if($CloseOnly -and !$ConfirmIsolatedDesktop){throw '-CloseOnly sends real mouse close gestures. Run only in a disposable isolated Windows desktop and pass -ConfirmIsolatedDesktop.'}
$folder = (Resolve-Path -LiteralPath $PortableFolder).Path
$exe = Join-Path $folder 'DesktopTilt.exe'; $ini = Join-Path $folder 'DesktopTilt.ini'
if (!$OutputCsv) { $OutputCsv = Join-Path $folder 'alt-tab-smoke.csv' }
if (Get-Process DesktopTilt* -ErrorAction SilentlyContinue) { throw 'Exit all running DesktopTilt instances before testing.' }
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class AltSmoke {
 [DllImport("user32.dll")] static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
 [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr w,int n);
 [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr w);
 [DllImport("user32.dll")] static extern int GetSystemMetrics(int n);
 public static bool PhysicalDpi(int w,int h){return w==GetSystemMetrics(0)&&h==GetSystemMetrics(1);}
 public static void SetDpi(){SetThreadDpiAwarenessContext(new IntPtr(-4));}
 public static bool ShowFixture(IntPtr w){ShowWindow(w,5);return IsWindowVisible(w);}
 public static void FocusFixture(IntPtr w){ShowWindow(w,5);SetForegroundWindow(w);}
 [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern IntPtr FindWindow(string c,string t);
 [DllImport("user32.dll")]static extern bool IsWindowVisible(IntPtr w);
 [DllImport("user32.dll")]static extern uint GetWindowThreadProcessId(IntPtr w,out uint id);
 [DllImport("user32.dll")]public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll")]static extern short GetAsyncKeyState(int k);
 [DllImport("user32.dll")]static extern void mouse_event(uint f,uint dx,uint dy,uint data,UIntPtr e);
 public static void Mouse(uint f){mouse_event(f,0,0,0,UIntPtr.Zero);}
 [DllImport("user32.dll")]static extern void keybd_event(byte v,byte s,uint f,UIntPtr e);
 public static bool ModDown(){return (GetAsyncKeyState(17)&0x8000)!=0||(GetAsyncKeyState(18)&0x8000)!=0||(GetAsyncKeyState(16)&0x8000)!=0||(GetAsyncKeyState(91)&0x8000)!=0||(GetAsyncKeyState(92)&0x8000)!=0;}
 public static bool Visible(uint pid){var h=FindWindow("DesktopTilt.overlay",null);uint id;GetWindowThreadProcessId(h,out id);return h!=IntPtr.Zero && id==pid && IsWindowVisible(h);}
 public static void Down(byte k){keybd_event(k,0,k==91?1u:0u,UIntPtr.Zero);}
 public static void Up(byte k){keybd_event(k,0,k==91?3u:2u,UIntPtr.Zero);}
 public static void Tap(byte k){Down(k);Up(k);}
 // Detect the explicit cyan focus frame from pixels, not window application content.
 // Only return the center of two long matching horizontal edges. No frames are saved.
 public static int[] FocusCenter(byte[] p,int w,int h,int stride){
   int[] left=new int[h], width=new int[h];
   for(int y=0;y<h;y++){
     int run=0; for(int x=0;x<=w;x++){
       bool match=false;
       if(x<w){int i=y*stride+x*4;int b=p[i],g=p[i+1],r=p[i+2];match=b>=235 && g>=175 && b-g>=6 && r>=30 && r<=150 && g-r>=65;}
       if(match){run++;continue;}
       if(run>width[y]){width[y]=run;left[y]=x-run;}
       run=0;
     }
   }
   long best=0; int bx=-1, by=-1, bl=0, bt=0, br=0, bb=0;
   for(int y=0;y<h;y++) if(width[y]>=80)
     for(int z=y+60;z<h && z-y<=width[y];z++) {
       if(width[z]<80 || Math.Abs(width[z]-width[y])>10 || Math.Abs(left[z]-left[y])>10)continue;
       long score=(long)Math.Min(width[y],width[z])*(z-y);
       if(score>best){best=score;bx=(left[y]+left[z]+width[y])/2;by=(y+z)/2;bl=left[y];bt=y;br=left[y]+width[y];bb=z;}
     }
   return new int[]{bx,by,bl,bt,br,bb};
 }
}
"@
[AltSmoke]::SetDpi()
$screen=[Windows.Forms.Screen]::PrimaryScreen.Bounds
if(![AltSmoke]::PhysicalDpi($screen.Width,$screen.Height)){throw 'Physical screen coordinates not verified'}
$rows = [Collections.Generic.List[object]]::new()
$forms = [Collections.Generic.List[Windows.Forms.Form]]::new()
$main = $null; $original = [IO.File]::ReadAllText($ini)
$leftDown=$false;$middleDown=$false;$modal=$null;$allowFixtureClose=$false;$altDown=$false;$shiftDown=$false;$winDown=$false;$tabDown=$false;$savedCursor=[Windows.Forms.Cursor]::Position
function Pump([int]$ms) { $w=[Diagnostics.Stopwatch]::StartNew(); do { [Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 15 } while($w.ElapsedMilliseconds -lt $ms) }
function WaitFor([scriptblock]$condition,[int]$ms) { $w=[Diagnostics.Stopwatch]::StartNew();do {[Windows.Forms.Application]::DoEvents();if (&$condition){return $true};Start-Sleep -Milliseconds 15} while($w.ElapsedMilliseconds -lt $ms);return $false }
function AddResult($name,$pass,$detail){$rows.Add([pscustomobject]@{Case=$name;Pass=$pass;Detail=$detail});$rows|Export-Csv -LiteralPath $OutputCsv;Write-Output "$name pass=$pass $detail"}
function Form($name,$x,$y,$color) { $f=[Windows.Forms.Form]::new();$f.Text="DesktopTilt Alt test $name";$f.StartPosition='Manual';$f.Location=[Drawing.Point]::new($x,$y);$f.Size=[Drawing.Size]::new(580,350);$f.BackColor=[Drawing.Color]::FromName($color);$forms.Add($f);$f.Show();if(![AltSmoke]::ShowFixture($f.Handle)){throw "Fixture $name not visible"};Pump 150;return $f }
function Focus($f){$f.BringToFront();$f.Activate();[AltSmoke]::FocusFixture($f.Handle);Pump 200;if([AltSmoke]::GetForegroundWindow() -ne $f.Handle){throw "Cannot focus owned fixture $($f.Text); stop before sending input"}}
function Order($a,$b,$c){Focus $a; Focus $b; Focus $c}
function AltDown { if ([AltSmoke]::ModDown()) {throw 'User modifier down; no injection'};$script:altDown=$true;[AltSmoke]::Down(0xA4) }
function AltUp { if($script:altDown){[AltSmoke]::Up(0xA4);$script:altDown=$false} }
function WaitOpen { WaitFor { [AltSmoke]::Visible([uint32]$main.Id) } 5000 }
function WaitClosed { WaitFor { ![AltSmoke]::Visible([uint32]$main.Id) } 6000 }
function RefocusAfter($f){WaitFor {[AltSmoke]::GetForegroundWindow() -eq $f.Handle -and ![AltSmoke]::Visible([uint32]$main.Id)} 6000}
function Alive { $main -and !$main.HasExited }
function WriteConfig([bool]$enabled) {
 $s=$original
 $values=@{take_alt_tab=if($enabled){'1'}else{'0'};take_win_tab='1';enable_global_hook='1';group_windows='1';layout='tilt';language='en';idle_release_s='0'}
 if($HoverOnly -or $CloseOnly){$values.exclude_from_capture='0';$values.live='0';$values.own_pointer='0'}
 foreach($p in $values.GetEnumerator()){
   $rx='(?m)^\s*'+[regex]::Escape($p.Key)+'\s*=\s*[^\r\n]*'
   if($s -match $rx){$s=[regex]::Replace($s,$rx,$p.Key+' = '+$p.Value)}else{$s+="`r`n$($p.Key) = $($p.Value)"}
 }
 [IO.File]::WriteAllText($ini,$s,[Text.UTF8Encoding]::new($false))
}
function FocusCenter([switch]$Box) {
 $r=[Windows.Forms.Screen]::PrimaryScreen.Bounds
 $bmp=[Drawing.Bitmap]::new($r.Width,$r.Height,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
 $g=[Drawing.Graphics]::FromImage($bmp)
 try {
   $g.CopyFromScreen($r.Location,[Drawing.Point]::Empty,$bmp.Size)
   $d=$bmp.LockBits([Drawing.Rectangle]::new(0,0,$r.Width,$r.Height),[Drawing.Imaging.ImageLockMode]::ReadOnly,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
   try {
     if($d.Stride -le 0){throw 'Unexpected negative bitmap stride'}
     $buffer=[byte[]]::new($d.Stride*$r.Height)
     [Runtime.InteropServices.Marshal]::Copy($d.Scan0,$buffer,0,$buffer.Length)
     $xy=[AltSmoke]::FocusCenter($buffer,$r.Width,$r.Height,$d.Stride)
     if($xy[0] -lt 0){throw 'Did not detect the selected cyan frame'}
     if($Box){return [pscustomobject]@{Center=[Drawing.Point]::new($xy[0]+$r.Left,$xy[1]+$r.Top);Left=$xy[2]+$r.Left;Top=$xy[3]+$r.Top;Right=$xy[4]+$r.Left;Bottom=$xy[5]+$r.Top}}
     return [Drawing.Point]::new($xy[0]+$r.Left,$xy[1]+$r.Top)
   } finally {$bmp.UnlockBits($d)}
 } finally {$g.Dispose();$bmp.Dispose()}
}
function PixelAt([Drawing.Point]$point){
 $bitmap=[Drawing.Bitmap]::new(1,1);$graphics=[Drawing.Graphics]::FromImage($bitmap)
 try{$graphics.CopyFromScreen($point,[Drawing.Point]::Empty,$bitmap.Size);return $bitmap.GetPixel(0,0)}finally{$graphics.Dispose();$bitmap.Dispose()}
}
function AssertFixtureColor($point,$name){
 $p=PixelAt $point
 $ok=switch($name){'C'{$p.R -gt $p.G+15 -and $p.R -gt $p.B+10};'B'{$p.G -gt $p.R+20 -and $p.G -gt $p.B+20};'A'{$p.B -gt $p.R+10 -and $p.B -gt $p.G+5}}
 if(!$ok){throw "Fixture $name color not verified; refuse to click at $point. Pixel: $p"}
}
function MiddleClick($point,$name){
 if(![AltSmoke]::Visible([uint32]$main.Id)){throw 'Overlay hidden; refuse to click'}
 AssertFixtureColor $point $name
 [Windows.Forms.Cursor]::Position=$point;Pump 650
 $box=FocusCenter -Box
 if(!(SamePoint $box.Center $point)){throw 'Hover selection not expected fixture; refusing click'}
 AssertFixtureColor $box.Center $name
 $script:middleDown=$true;[AltSmoke]::Mouse(0x20);Pump 60;[AltSmoke]::Mouse(0x40);$script:middleDown=$false
}
function SamePoint($p,$q){[Math]::Abs($p.X-$q.X) -lt 25 -and [Math]::Abs($p.Y-$q.Y) -lt 25}
try {
 WriteConfig $true
 $a=Form A 80 90 LightBlue;$b=Form B 700 90 LightGreen;$c=Form C 1320 90 LightPink
 $main=Start-Process -FilePath $exe -WorkingDirectory $folder -PassThru
 $log=Join-Path $folder 'DesktopTilt.log'
 if(!(WaitFor { (Test-Path -LiteralPath $log) -and (@(Get-Content -LiteralPath $log -Encoding UTF8|Where-Object {$_ -match 'hotkey .*Alt\+Tab'}).Count -gt 0) } 6000)){throw 'Alt+Tab not registered in log'}
 Pump 2000
 if($CloseOnly){
   # Only run in a disposable VM. Static preview allows synthetic screenshot
   # checks, which verify the expected fixture color before real mouse input.
   Order $a $b $c;AltDown;[AltSmoke]::Tap(9)
   if(!(WaitOpen)){throw 'Close smoke could not open the custom switcher'}
   # Native first selection is B; reverse once to close C first.
   $shiftDown=$true;[AltSmoke]::Down(0xA0);[AltSmoke]::Tap(9);[AltSmoke]::Up(0xA0);$shiftDown=$false
   Pump 1500;$first=FocusCenter -Box
   AssertFixtureColor $first.Center C
   MiddleClick $first.Center C
   $gone=WaitFor {$c.IsDisposed} 3000;Pump 900
   $pass=$gone -and !$a.IsDisposed -and !$b.IsDisposed -and [AltSmoke]::Visible([uint32]$main.Id)
   AddResult 'Middle button closes only selected fixture and keeps overview' $pass 'C receives normal close; A and B survive'
   if(!$pass){throw 'Middle click close did not safely complete'}
   # Pointer has not moved, but cards have now had time to reflow. A repeat
   # middle click must not close whichever other fixture slid underneath.
   $middleDown=$true;[AltSmoke]::Mouse(0x20);Pump 60;[AltSmoke]::Mouse(0x40);$middleDown=$false
   Pump 800
   $noRepeat=!$a.IsDisposed -and !$b.IsDisposed -and [AltSmoke]::Visible([uint32]$main.Id)
   AddResult 'Stationary repeat after reflow never closes another window' $noRepeat 'C gone; A and B survive the repeated click at the old position'
   if(!$noRepeat){throw 'Stationary close rearm safety regression'}
   $neighbor=FocusCenter -Box;AssertFixtureColor $neighbor.Center B
   $saved=[Windows.Forms.Cursor]::Position
   [Windows.Forms.Cursor]::Position=[Drawing.Point]::new($saved.X+20,$saved.Y);Pump 150
   [Windows.Forms.Cursor]::Position=$neighbor.Center;Pump 1000
   $neighbor=FocusCenter -Box
   $s=[Windows.Forms.Screen]::PrimaryScreen.Bounds.Height/1440.0
   $cross=[Drawing.Point]::new([int]($neighbor.Right-25*$s),[int]($neighbor.Top-23*$s))
   [Windows.Forms.Cursor]::Position=$cross;Pump 800
   # The existing Face() draws a red backdrop on the close glyph's own hover.
   # Look for a red sample around the cursor, not just the estimated coordinate.
   $red=$false
   foreach($dx in @(-4,0,4)){foreach($dy in @(-4,0,4)){
     $p=PixelAt ([Drawing.Point]::new($cross.X+$dx,$cross.Y+$dy))
     if($p.R -gt $p.G+45 -and $p.R -gt $p.B+45){$red=$true}
   }}
   if(!$red -or ![AltSmoke]::Visible([uint32]$main.Id)){throw 'Cannot verify the actual red X button; refusing left click'}
   $leftDown=$true;[AltSmoke]::Mouse(0x2);Pump 60;[AltSmoke]::Mouse(0x4);$leftDown=$false
   $gone=WaitFor {$b.IsDisposed} 3000;Pump 900
   $pass=$gone -and !$a.IsDisposed -and [AltSmoke]::Visible([uint32]$main.Id)
   AddResult 'Hover X closes only requested fixture and retains overview' $pass 'B receives normal close; A survives'
   if(!$pass){throw 'X close did not safely complete'}
   $a.add_FormClosing({
      param($sender,$event)
      if(!$script:allowFixtureClose){
         $event.Cancel=$true
         if(!$script:modal -or $script:modal.IsDisposed){
             $script:modal=[Windows.Forms.Form]::new();$script:modal.Text='Disposable unsaved confirmation';$script:modal.Size=[Drawing.Size]::new(300,160)
             $script:modal.Show($sender);$sender.Enabled=$false
         }
      }
   })
   $last=FocusCenter -Box;AssertFixtureColor $last.Center A
   MiddleClick $last.Center A
   $opened=WaitFor {$script:modal -and $script:modal.Visible} 3000
   AltUp;$closed=WaitClosed
   $pass=$opened -and $closed -and !$a.IsDisposed -and $script:modal.Visible
   AddResult 'Close defers disabled-owner confirmation to application' $pass 'A remains open; dialog remains visible; no automated answer'
   if(!$pass){throw 'Owned confirmation fixture not preserved'}
   $allowFixtureClose=$true;$a.Enabled=$true;$modal.Close();$modal.Dispose()
   $q=Start-Process -FilePath $exe -WorkingDirectory $folder -ArgumentList '--quit' -WindowStyle Hidden -PassThru
   AddResult 'Close fixture graceful quit' ($q.WaitForExit(5000)-and $main.WaitForExit(8000)) 'test instance closed'
   return
 }
 if($HoverOnly){
   # Static preview only for this isolated visual verification; never changes installed capture settings.
   Order $a $b $c;AltDown;[AltSmoke]::Tap(9)
   if(!(WaitOpen)){throw 'Hover test could not open the custom view'}
   Pump 1000;$first=FocusCenter
   [AltSmoke]::Tap(9);Pump 700;$next=FocusCenter
   if(SamePoint $first $next){throw 'Cannot distinguish fixture highlight positions'}
   $shiftDown=$true;[AltSmoke]::Down(0xA0);[AltSmoke]::Tap(9);[AltSmoke]::Up(0xA0);$shiftDown=$false;Pump 700
   $back=FocusCenter
   if(!(SamePoint $first $back)){throw 'Visual detector did not track keyboard selection'}
   [Windows.Forms.Cursor]::Position=$next;Pump 750;$hover=FocusCenter
   $hoverPass=(SamePoint $hover $next) -and ([AltSmoke]::GetForegroundWindow() -eq $c.Handle)
   AddResult 'Mouse hover moves visible cyan focus without activation' $hoverPass 'C origin; keyboard establishes A frame location; moving cursor to A moves highlight'
   if(!$hoverPass){[AltSmoke]::Tap(27);AltUp;[void](WaitClosed);throw 'Hover did not select the expected frame'}
   $shiftDown=$true;[AltSmoke]::Down(0xA0);[AltSmoke]::Tap(9);[AltSmoke]::Up(0xA0);$shiftDown=$false;AltUp
   AddResult 'Keyboard navigation continues from mouse-hover selection' (RefocusAfter $b) 'hover selected A; reverse to B; Alt release confirms'
   $q=Start-Process -FilePath $exe -WorkingDirectory $folder -ArgumentList '--quit' -WindowStyle Hidden -PassThru
   AddResult 'Visual fixture graceful quit' ($q.WaitForExit(5000)-and $main.WaitForExit(8000)) 'test instance closed'
   return
 }
 Order $a $b $c;AltDown;[AltSmoke]::Tap(9);$up=WaitOpen
 if(!$up){AltUp;AddResult 'AltTab opens dedicated grid' $false 'no custom overview';throw 'Cannot proceed with real shortcut test'}
 AddResult 'AltTab opens dedicated grid' $true 'owned overlay visible'
 Pump 650
 [AltSmoke]::Tap(9);Pump 150;$shiftDown=$true;[AltSmoke]::Down(0xA0);[AltSmoke]::Tap(9);[AltSmoke]::Up(0xA0);$shiftDown=$false;Pump 150
 AltUp;AddResult 'Forward reverse release chooses B' (RefocusAfter $b) 'C origin, forward B/A then reverse B'
 if(!(Alive)){throw 'unexpected exit'}
 Order $a $b $c;AltDown;[AltSmoke]::Tap(9);$up=WaitOpen;[AltSmoke]::Tap(27);AltUp;AddResult 'Esc cancel preserves origin' ($up -and (RefocusAfter $c)) 'C must remain foreground'
 Order $a $b $c;AltDown;[AltSmoke]::Tap(9);AltUp;AddResult 'Quick AltTab tap selects previous' (RefocusAfter $b) 'rapid release before async cards ready'
 Order $a $b $c;AltDown;[AltSmoke]::Tap(9);[AltSmoke]::Tap(9);AltUp;AddResult 'Rapid two Tabs select A' (RefocusAfter $a) 'two distinct Tabs before release'
 Order $a $b $c;AltDown;[AltSmoke]::Tap(9);$up=WaitOpen;Pump 600
 AddResult 'Alt held retains view' ($up -and [AltSmoke]::Visible([uint32]$main.Id)) 'no timing threshold'
 AltUp;AddResult 'Alt release always commits' (RefocusAfter $b) 'B becomes foreground'
 Order $a $b $c;AltDown;[AltSmoke]::Tap(9);$up=WaitOpen;Pump 500;$b.Close();Pump 300;AltUp;AddResult 'Selected window disappears' ($up -and (WaitClosed) -and (Alive)) 'only own B closed while selecting'
 # Regression: single Win+Tab remains an overview, unlike Alt+Tab.
 Focus $c;if([AltSmoke]::ModDown()){throw 'user modifier down'}
 $winDown=$true;[AltSmoke]::Down(91);[AltSmoke]::Tap(9);[AltSmoke]::Up(91);$winDown=$false;$up=WaitOpen
 if($up){[AltSmoke]::Tap(27);$closed=WaitClosed}else{$closed=$false}
 AddResult 'WinTab still opens its separate overview' ($up -and $closed -and (Alive)) 'single Win+Tab keeps overview until Esc'
 # Turn new feature off in isolated INI; native shortcut must not open DesktopTilt.
 WriteConfig $false;Pump 1800
 Focus $a;Focus $c;AltDown;[AltSmoke]::Tap(9);Pump 350
 $native=![AltSmoke]::Visible([uint32]$main.Id);AltUp
 AddResult 'Disabled AltTab leaves native switching' ($native -and (WaitClosed) -and (Alive)) 'native focus may vary; custom overlay must remain hidden'
 $q=Start-Process -FilePath $exe -WorkingDirectory $folder -ArgumentList '--quit' -PassThru
 AddResult 'Graceful quit' ($q.WaitForExit(5000)-and $main.WaitForExit(8000)) 'user-controlled exit'
} catch {AddResult 'Harness/gesture exception' $false $_.Exception.Message}
finally {
 if($leftDown){[AltSmoke]::Mouse(0x4)};if($middleDown){[AltSmoke]::Mouse(0x40)}
 if($CloseOnly){$allowFixtureClose=$true;if($modal -and !$modal.IsDisposed){$modal.Close();$modal.Dispose()};if($a -and !$a.IsDisposed){$a.Enabled=$true}}
 if($HoverOnly -or $CloseOnly){[Windows.Forms.Cursor]::Position=$savedCursor}
 if($tabDown){[AltSmoke]::Up(9)}
 if($shiftDown){[AltSmoke]::Up(0xA0)};if($winDown){[AltSmoke]::Up(91)};AltUp
 foreach($p in @(Get-CimInstance Win32_Process -Filter "Name='DesktopTilt.exe'"|Where-Object {$_.ExecutablePath -eq $exe})){Stop-Process -Id $p.ProcessId -Force -ErrorAction SilentlyContinue}
 foreach($f in $forms){if(!$f.IsDisposed){$f.Close();$f.Dispose()}}
 [IO.File]::WriteAllText($ini,$original,[Text.UTF8Encoding]::new($false))
}
