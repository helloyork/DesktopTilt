$v='D:\Program\VMware Workstation Pro\vmrun.exe';$cli='D:\Program\VMware Workstation Pro\vmcli.exe';$x=if($env:DT_VMX){$env:DT_VMX}elseif($env:DT_VM -eq '10'){'D:\Program\VM\vmware\desktop-tilt-vmw10\desktop-tilt-vmw10.vmx'}else{'D:\tmp\desktop-recede-vm\recede.vmx'}   # $env:DT_VM='10' before any test script: the Windows 10 one; $env:DT_VMX=<path of a .vmx>: that one
function G{ & $v -T ws -gu lab -gp 1111 @args 2>&1 | %{"$_"} }
function Put($a,$b){G copyFileFromHostToGuest $x $a $b}
function Get-G($a,$b){G copyFileFromGuestToHost $x $a $b}
# run a powershell command line in the guest (as lab, session 0 unless -I) and print its output
function PSG([string]$body,[switch]$I){
 $id=[guid]::NewGuid().ToString('N').Substring(0,8);$p="$env:TEMP\rg-$id.ps1"
 [IO.File]::WriteAllText($p,"& {`r`n$body`r`n} *>&1 | Out-String -Width 300 | Set-Content -Encoding UTF8 C:\r\$id.txt",(New-Object Text.UTF8Encoding $true))
 $o=Put $p "C:\r\$id.ps1"; if($o){"put: $o"}
 $f=@();if($I){$f=@('-interactive','-activeWindow')}
 $o=G runProgramInGuest $x @f 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe' -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File "C:\r\$id.ps1"; if($o){"run: $o"}
 $o=Get-G "C:\r\$id.txt" "$env:TEMP\rg-$id.txt"; if($o){"get: $o"}else{[IO.File]::ReadAllText("$env:TEMP\rg-$id.txt").Trim()}
 ri $p,"$env:TEMP\rg-$id.txt" -ea 0
}
function Shot($n){& $cli $x MKS captureScreenshot $n 2>&1|out-null;if(Test-Path $n){"$n"}}
# The program and its settings file. The test scripts press Ctrl+Alt+D; "Deploy -Keys" keeps the shipped
# hotkeys. "-Recording" is the special build (build.ps1 recording), with its settings window.
# "-Groups" keeps windows of one program stacked, as shipped; without it every window has its own card, which the older tests
# count on (all their windows are of one program).
function Deploy([switch]$Keys,[switch]$Recording,[switch]$Groups){ $bin="$PSScriptRoot\..\$(if($Recording){'bin-recording'}else{'bin'})"; Put "$bin\DesktopTilt.exe" C:\r\DesktopTilt.exe; Put "$bin\DesktopTiltSettings.exe" C:\r\DesktopTiltSettings.exe
 $i="$env:TEMP\rg-tilt.ini"; $t=[IO.File]::ReadAllText("$bin\DesktopTilt.ini"); if(!$Keys){$t=$t -replace '(?m)^hotkey = [^#]*','hotkey = Ctrl+Alt+D, Ctrl+Alt+R, Ctrl+Shift+F9 ' -replace '(?m)^take_win_tab = 1','take_win_tab = 0'}; if(!$Groups){$t=$t -replace '(?m)^group_windows = 1','group_windows = 0'}; [IO.File]::WriteAllText($i,$t); Put $i C:\r\DesktopTilt.ini; ri $i }

# Runs a program of C:\r on the guest's desktop with a time limit, and prints what it wrote
function RunG([string]$exe,[string]$a='',[int]$sec=60){ PSG -I "`$p=Start-Process C:\r\$exe $(if($a){"'$a'"}) -PassThru -WindowStyle Hidden -RedirectStandardOutput C:\r\out.txt; if(!`$p.WaitForExit($($sec*1000))){'TIME LIMIT'; `$p.Kill()}; gc C:\r\out.txt" }
