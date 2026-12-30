# Where the installer puts the program, in the VM, from this PC: other drives and folders, moving, and what an ordinary program can
# do to the place. Needs bin\ built and obj\placeprobe.exe (build.ps1 placeprobe). Takes 600 MB from C: of the guest for a drive T:,
# and gives them back at the end.
#   -Do install,window,short,refuse,attack,fail,task     each part starts clean and can run in a VM of its own
param([string]$Do = 'install,window,short,refuse,attack,fail,task')
[Console]::OutputEncoding = [Text.Encoding]::UTF8; . $PSScriptRoot\vm.ps1; $root = "$PSScriptRoot\.."; $script:bad = 0; $parts = $Do -split '[,+]'
function Check($what, $ok, $more = '') { if ($ok) { "ok  : $what" } else { $script:bad++; "FAIL: $what   [$more]" } }
# In the guest, as an administrator.
$lib = @'
$pf = 'C:\Program Files\DesktopTilt'; $key = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\DesktopTilt'
function Setup($line) { (Start-Process C:\r\DesktopTiltSetup.exe "--silent $line" -PassThru -Wait).ExitCode }
function Lnk($n) { $f = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\$n.lnk"; if (Test-Path $f -PathType Leaf) { $l = (New-Object -ComObject WScript.Shell).CreateShortcut($f); "$($l.TargetPath);$($l.IconLocation)" } }
function Where-Is { $t = Get-ScheduledTask DesktopTilt -ea 0; $k = gi $key -ea 0; $p = @(gcim Win32_Process -Filter 'Name="DesktopTilt.exe"' | ? CommandLine -notmatch '--capture')
  "task=$($t.Actions[0].Execute);$($t.Actions[0].WorkingDirectory) entry=$(if ($k) { "$($k.GetValue('InstallLocation'));$($k.GetValue('UninstallString'))" }) links=$(Lnk DesktopTilt);$(Lnk 'DesktopTilt Settings') runs=$($p.Count);$($p[0].ExecutablePath)" }
function All-At($d) { "task=$d\DesktopTilt.exe;$d entry=$d;`"$d\DesktopTiltSetup.exe`" --uninstall links=C:\Windows\System32\schtasks.exe;$d\DesktopTilt.exe,0;$d\DesktopTiltSettings.exe;$d\DesktopTiltSettings.exe,0 runs=1;$d\DesktopTilt.exe" }
function Is-At($d) { $w = Where-Is; "at=$($w -eq (All-At $d))"; if ($w -ne (All-At $d)) { $w } }
# Owned by the group, and nobody but SYSTEM, the administrators and the installer of Windows may change it; the same for what is in it.
function Tight($d) { foreach ($p in @($d) + @(ls $d -Force | % FullName)) { $a = Get-Acl $p; if ($a.Owner -notin 'BUILTIN\Administrators', 'NT AUTHORITY\SYSTEM') { "owner of ${p}: $($a.Owner)" }
  foreach ($r in $a.Access) { if ($r.IdentityReference -notin 'BUILTIN\Administrators', 'NT AUTHORITY\SYSTEM', 'NT SERVICE\TrustedInstaller', 'CREATOR OWNER' -and ([int64]$r.FileSystemRights -band 0x500D0156)) { "${p}: $($r.IdentityReference) $($r.FileSystemRights)" } } }; 'tight-end' }
function Set-Mine($d) { $i = "$d\DesktopTilt.ini"; [IO.File]::WriteAllText($i, ([IO.File]::ReadAllText($i) -replace '(?m)^enter_ms = \S+', 'enter_ms = 345')) }
function Mine($d) { "mine=$([IO.File]::ReadAllText("$d\DesktopTilt.ini") -match '(?m)^enter_ms = 345')" }
'@
function Adm($body) { PSG "$lib`r`n$body" }
function Low($body) { PSG -I $body }   # an ordinary program of the same person, who is an administrator
function Clean { Adm 'gps DesktopTiltSetup,DesktopTiltSettings,placeprobe -ea 0 | spps -force; $null = Setup "--uninstall"; Start-Sleep 1; gps DesktopTilt -ea 0 | spps -force; Unregister-ScheduledTask DesktopTilt -Confirm:$false -ea 0; ri $key -recurse -ea 0; foreach ($d in $pf, "C:\DesktopTilt", "C:\r\my-ran.txt", "C:\r\go", "C:\r\grab.txt") { if (Test-Path $d) { ri $d -recurse -force } }; if (Test-Path T:\) { ls T:\ -Force | ? Name -notin "System Volume Information", "`$RECYCLE.BIN" | % { cmd /c "rd /s /q `"$($_.FullName)`" 2>nul & del /f /q `"$($_.FullName)`" 2>nul" } }' }
function Gone { Adm '$w = Where-Is; "gone=$($w -eq "task=; entry= links=; runs=0;" -and !(Test-Path $pf)) $w"' }

# The window, as a person uses it: it is not elevated, and the prompt is answered with the keyboard
$ui = @'
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes; $A = [Windows.Automation.AutomationElement]
Add-Type 'using System; using System.Runtime.InteropServices; public static class W { [DllImport("user32", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t); [DllImport("user32")] public static extern bool SetForegroundWindow(IntPtr h); }'
function All { for ($i = 0; $i -lt 50; $i++) { $h = [W]::FindWindow('DesktopTilt.setup', [NullString]::Value); if ($h -ne [IntPtr]::Zero) { $null = [W]::SetForegroundWindow($h); return $A::FromHandle($h).FindAll([Windows.Automation.TreeScope]::Descendants, [Windows.Automation.Condition]::TrueCondition) }; Start-Sleep -m 100 } }
function Look { (@(All | % { $_.Current.Name } | ? { $_ }) -join ' / ') + ' chosen=' + $(All | ? { $_.Current.ControlType.ProgrammaticName -match 'ComboBox' } | % { $_.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).Current.Value }) }
function Choose($d) { $c = All | ? { $_.Current.ControlType.ProgrammaticName -match 'ComboBox' } | select -First 1; $c.GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern).Expand(); Start-Sleep -m 500; All | ? { $_.Current.ControlType.ProgrammaticName -match 'ListItem' -and $_.Current.Name -match "\($d\:\)" } | select -First 1 | % { $_.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select() }; Start-Sleep -m 700 }
function Switch-It { All | % { $q = $null; if ($_.TryGetCurrentPattern([Windows.Automation.TogglePattern]::Pattern, [ref]$q)) { $q.Toggle() } }; Start-Sleep -m 500 }
function Click($n) { All | ? { $_.Current.Name -eq $n -and $_.Current.ControlType.ProgrammaticName -match 'Button' } | select -First 1 | % { $_.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke() } }
'@
function Key($hid, $mod = 0) { $null = & $cli $x MKS sendKeyEvent ('0x{0:X}' -f ($hid * 65536 + 7)) $mod 2>&1; Start-Sleep -m 60 }
function Press-Yes { for ($i = 0; $i -lt 12 -and (PSG '@(gps consent -ea 0).Count') -eq '0'; $i++) { Start-Sleep -m 300 }; Start-Sleep -m 1200; Key 80; Key 40; Start-Sleep 6 }
Put "$root\bin\DesktopTiltSetup.exe" C:\r\DesktopTiltSetup.exe; Put "$root\obj\placeprobe.exe" C:\r\placeprobe.exe
$short = PSG 'if (!(Test-Path T:\)) { "select volume C`r`nshrink desired=600 minimum=600`r`ncreate partition primary`r`nformat fs=ntfs quick`r`nassign letter=T" | sc C:\r\dp.txt; $null = diskpart /s C:\r\dp.txt; Start-Sleep 2 }; "drive=$(Test-Path T:\) $((Get-Partition -DriveLetter T | Get-Disk).BusType)"; $q = "$(fsutil 8dot3name query C:)"; "short names=$(if ($q -match "is enabled") { 0 } else { 1 })"; $null = fsutil 8dot3name set C: 0'
$t = $short; $short = if ($short -match 'short names=1') { 1 } else { 0 }
Check 'a second drive' ($t -match 'drive=True (NVMe|SATA|SAS|SCSI)') $t; Clean

if ($parts -contains 'install') {   # what a person does with it
  $t = Adm 'Setup "--dir T:\Apps\DesktopTilt"; Is-At T:\Apps\DesktopTilt; Tight T:\Apps; Tight T:\Apps\DesktopTilt; "packaged=$(@((Get-Acl T:\Apps\DesktopTilt).Access | ? IdentityReference -match "PACKAGES").Count)"'
  Check 'installed on another drive, in folders that were not there' ($t -match '(?s)^0\s+at=True\s+tight-end\s+tight-end\s+packaged=[12]') $t
  $t = Adm 'Set-Mine T:\Apps\DesktopTilt; Setup; Is-At T:\Apps\DesktopTilt; Mine T:\Apps\DesktopTilt; Tight T:\Apps\DesktopTilt'
  Check 'an update without a place stays there, with its settings' ($t -match '(?s)^0\s+at=True\s+mine=True\s+tight-end') $t
  $t = Adm 'cp C:\r\placeprobe.exe T:\My.exe; Setup "--dir `"T:\My Apps\DesktopTilt`""; Is-At "T:\My Apps\DesktopTilt"; Mine "T:\My Apps\DesktopTilt"; Tight "T:\My Apps\DesktopTilt"; "old=$(Test-Path T:\Apps\DesktopTilt)"; gps DesktopTilt | spps -force; Start-Sleep 1; $null = schtasks /run /tn DesktopTilt; Start-Sleep 4; Is-At "T:\My Apps\DesktopTilt"; "trap=$(Test-Path C:\r\my-ran.txt)"; Start-Process T:\My.exe -Wait; "trap works=$(Test-Path C:\r\my-ran.txt)"'
  Check 'moved to a path with a space, settings too, the old folder is gone' ($t -match '(?s)^0\s+at=True\s+mine=True\s+tight-end\s+old=False') $t
  Check 'the task starts it, not T:\My.exe' ($t -match '(?s)old=False.*at=True\s+trap=False\s+trap works=True') $t
  $t = Adm 'Setup "--dir `"$pf`""; Is-At $pf; Mine $pf; Tight $pf; "own rights=$((Get-Acl $pf).AreAccessRulesProtected)"; "old=$(Test-Path "T:\My Apps\DesktopTilt")"'
  Check 'moved to Program Files, with the rights from there' ($t -match '(?s)^0\s+at=True\s+mine=True\s+tight-end\s+own rights=False\s+old=False') $t
  $null = Low 'md T:\Chosen'; $t = Adm '(Get-Acl T:\Chosen).Owner; Setup "--dir T:\Chosen"; Is-At T:\Chosen; Mine T:\Chosen; Tight T:\Chosen'
  Check 'an empty folder that a person made is made anew' ($t -match '(?s)^\S*\\lab\s+0\s+at=True\s+mine=True\s+tight-end') $t
  $t = Adm '$null = sc T:\Chosen\note.txt x; Setup; Is-At T:\Chosen; $u = (gp $key).QuietUninstallString; $null = $u -match "^`"(.*?)`" (.*)$"; (Start-Process $Matches[1] $Matches[2] -PassThru -Wait).ExitCode; Start-Sleep 3; "left=$((ls T:\Chosen -Force | % Name) -join ",")"; "temp=$(@(ls C:\Windows\Temp, T:\ -Filter DesktopTilt-* -Force -ea 0).Count)"'
  Check 'a file of an administrator in there does not stop an update, and stays after uninstalling' ($t -match '(?s)^0\s+at=True\s+0\s+left=note.txt\s+temp=0') $t; $t = Gone; Check 'nothing else left' ($t -match 'gone=True') $t
}
if ($parts -contains 'window') {   # the drives that the window offers, and what comes of choosing one
  $tpf = 'T:\Program Files\DesktopTilt'
  $t = Adm 'subst S: C:\; C:\r\placeprobe.exe drives; subst S: /d; "end"'; Check 'the drives, each with its place; not the one of subst' ($t -match '(?s)^\S[^|]*\(C:\) \| C:\\Program Files\\DesktopTilt\s+\S[^|]*\(T:\) \| T:\\Program Files\\DesktopTilt\s+end$') $t
  # Program Files on that drive as Windows leaves it, with something in it; then one that ordinary programs can change
  $t = Adm "Setup '--dir `"$tpf`"'; Is-At '$tpf'; Tight 'T:\Program Files'; Tight '$tpf'; `$null = md 'T:\Program Files\Other'; Setup '--uninstall'; `"other=`$(Test-Path 'T:\Program Files\Other') tilt=`$(Test-Path '$tpf')`"; rd 'T:\Program Files\Other'; Setup '--dir `"$tpf`"'; Setup '--uninstall'; `"left=`$(Test-Path 'T:\Program Files')`""
  Check 'Program Files on the other drive: made tight, and goes with the last thing in it' ($t -match '(?s)^0\s+at=True\s+tight-end\s+tight-end\s+0\s+other=True tilt=False\s+0\s+0\s+left=False$') $t
  $null = Low "md 'T:\Program Files\Other'"; $t = Adm '$a = (Get-Acl "T:\Program Files").Sddl; C:\r\placeprobe.exe drives; Setup "--dir T:\DesktopTilt"; Is-At T:\DesktopTilt; Setup "--uninstall"; "same=$($a -eq (Get-Acl "T:\Program Files").Sddl) other=$(Test-Path "T:\Program Files\Other")"; ri "T:\Program Files" -recurse'
  Check 'one that ordinary programs can change stays as it is, and is not used' ($t -match '(?s)\(T:\) \| T:\\DesktopTilt\s+0\s+at=True\s+0\s+same=True other=True$') $t
  $null = Adm 'Setup; Set-Mine $pf'; $a = Low "$ui; Start-Process C:\r\DesktopTiltSetup.exe '--lang en'; Start-Sleep 2; Look"; $b = Low "$ui; Choose T; Look; Click Reinstall"; Press-Yes; $e = Low "$ui; Look; Click Done"; $t = Adm "Is-At '$tpf'; Mine '$tpf'; `"old=`$(Test-Path `$pf)`""
  Check 'the window starts with the drive where it is' ($a -match 'chosen=\S.*\(C:\)$') $a; Check 'and says what choosing another one does' ($b -match 'will be moved to this location.*chosen=\S.*\(T:\)') $b; Check 'moved there from the window, with the settings' ($t -match '(?s)^at=True\s+mine=True\s+old=False$') "$e $t"
}
if ($parts -contains 'short') {   # the same folder, written in another way
  $t = Adm 'Setup "--dir C:\DesktopTilt"; Set-Mine C:\DesktopTilt; $s = (New-Object -ComObject Scripting.FileSystemObject).GetFolder("C:\DesktopTilt").ShortPath; "short=$s"; Setup "--dir $s"; Is-At C:\DesktopTilt; Mine C:\DesktopTilt; subst S: C:\; Setup "--dir S:\DesktopTilt"; subst S: /d; Is-At C:\DesktopTilt; Mine C:\DesktopTilt; Setup "--dir c:/desktoptilt/"; Is-At C:\DesktopTilt; Mine C:\DesktopTilt'
  Check 'the short name of its folder: an update, nothing is lost' ($t -match '(?s)^0\s+short=C:\\DESKTO~\d\s+0\s+at=True\s+mine=True') $t
  Check 'through a drive of subst, and in small letters: the same' ($t -match '(?s)(at=True\s+mine=True\s+0\s+){2}at=True\s+mine=True$') $t
  $t = Adm 'Setup "--dir `"$pf`""; "old=$(Test-Path C:\DesktopTilt)"; Setup "--dir C:\PROGRA~1\DesktopTilt"; Is-At $pf; Mine $pf; Tight $pf'
  Check 'Program Files by its short name' ($t -match '(?s)^0\s+old=False\s+0\s+at=True\s+mine=True\s+tight-end') $t
}
if ($parts -contains 'refuse') {   # places it does not take. The installed copy stays as it is and goes on running
  $null = Low 'md T:\Loose, T:\Loose\in, T:\Files; sc T:\Files\a.txt x; md T:\Ours; sc T:\Ours\DesktopTilt.ini "enter_ms = 1"; md T:\Dll; sc T:\Dll\dwmapi.dll x'
  $null = Adm 'Setup; Set-Mine $pf; md T:\Real; cmd /c "mklink /J T:\link T:\Real"; sc T:\file x; $a = New-Object Security.AccessControl.DirectorySecurity; $a.SetSecurityDescriptorSddlForm("O:BAD:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)"); [IO.Directory]::CreateDirectory("T:\Admin", $a); [IO.Directory]::CreateDirectory("T:\Sub", $a); md T:\Sub\DesktopTilt.exe; [IO.Directory]::CreateDirectory("T:\Full", $a); sc T:\Full\a.txt x; "create vdisk file=C:\r\v.vhd maximum=100 type=expandable`r`nselect vdisk file=C:\r\v.vhd`r`nattach vdisk`r`ncreate partition primary`r`nformat fs=ntfs quick`r`nassign letter=V" | sc C:\r\dv.txt; $null = diskpart /s C:\r\dv.txt; Start-Sleep 2; ls V:\'; $t = Adm 'C:\r\placeprobe.exe drives'; Check 'a drive made from a file is not offered' ($t -match '\(T:\)' -and $t -notmatch '\(V:\)') $t
  $list = 'T:\Loose\DesktopTilt', 'T:\Files', 'T:\Ours', 'T:\Dll', 'T:\link', 'T:\link\DesktopTilt', 'T:\file\DesktopTilt', 'T:\Sub', 'T:\Full', 'V:\DesktopTilt', 'T:\a \DesktopTilt', 'C:\Users\lab\Apps\DesktopTilt', 'C:\Users\Public\Documents\x', 'T:\%x%\DesktopTilt', 'T:\x:y', '\\localhost\c$\DesktopTilt', '\\?\T:\DesktopTilt', 'Q:\DesktopTilt', ('T:\' + 'a' * 190)
  $t = Adm (($list | % { '"$(Setup ''--dir "{0}"'') $(@(C:\r\placeprobe.exe why ''{0}'')[0])"' -f $_ }) -join "`r`n"); $rows = @($t -split "`r?`n" | ? { $_ }); Check 'an answer for each' ($rows.Count -eq $list.Count) $t; $t = Adm '"v=$(Test-Path V:\)"; "select vdisk file=C:\r\v.vhd`r`ndetach vdisk" | sc C:\r\dv.txt; $null = diskpart /s C:\r\dv.txt; ri C:\r\dv.txt, C:\r\v.vhd -ea 0'; Check 'the drive made from a file was there' ($t -match 'v=True') $t
  for ($i = 0; $i -lt $list.Count; $i++) { $r = "$($rows[$i])"; $c = ($r -split ' ')[0]; Check "refused ($c): $($list[$i].Substring(0, [Math]::Min(40, $list[$i].Length)))" ($c -match '^\d+$' -and $c -ne '0' -and $r -match "^$c $c \| .* \| .+") $r }
  $t = Adm 'Is-At $pf; Mine $pf; "left=$((ls T:\ -Name | sort) -join ",") $((ls T:\Loose, T:\Ours, T:\Files, T:\Real | % Name) -join ",")"'
  Check 'and nothing has changed' ($t -match '(?s)^at=True\s+mine=True\s+left=Admin,Dll,file,Files,Full,link,Loose,Ours,Real,Sub in,DesktopTilt.ini,a.txt$') $t
  $t = Adm 'Setup "--dir T:\Admin\DesktopTilt"; Is-At T:\Admin\DesktopTilt; Mine T:\Admin\DesktopTilt; Tight T:\Admin\DesktopTilt'
  Check 'a folder of the administrators is fine' ($t -match '(?s)^0\s+at=True\s+mine=True\s+tight-end') $t
}
if ($parts -contains 'attack') {   # an ordinary program of the same person against the installed copy
  $try = 'whoami /groups | sls "S-1-16-8192" | % { "medium" }; $d = "{0}"; $null = icacls $d /grant "${env:USERNAME}:(OI)(CI)F" 2>&1; "grant=$LASTEXITCODE"; $null = icacls "$d\DesktopTilt.exe" /grant "${env:USERNAME}:F" 2>&1; "grant file=$LASTEXITCODE"; try { sc "$d\new.dll" x -ea Stop; "wrote" } catch { "write refused" }; try { ren $d other -ea Stop; "renamed" } catch { "rename refused" }; try { sc "$d\DesktopTilt.ini" x -ea Stop; "wrote ini" } catch { "ini refused" }'
  $safe = '(?s)^medium\s+grant=[1-9]\d*\s+grant file=[1-9]\d*\s+write refused\s+rename refused\s+ini refused$'
  foreach ($d in 'T:\DesktopTilt', 'T:\Program Files\DesktopTilt', 'C:\Program Files\DesktopTilt') { $null = Adm "Setup '--dir `"$d`"'"; $t = Low $try.Replace('{0}', $d); Check "it cannot change $d" ($t -match $safe) $t }
  # a folder that it opened before the installation, with the right to rename it
  $null = Low 'md T:\Held; Start-Process C:\r\placeprobe.exe "grab T:\Held C:\r\go" -WindowStyle Hidden -RedirectStandardOutput C:\r\grab.txt; Start-Sleep 1'
  $t = Adm '"$(gc C:\r\grab.txt)"; $c = Setup "--dir T:\Held"; "code=$c"; if ($c -eq 0) { Is-At T:\Held } else { Is-At $pf }; sc C:\r\go x; Start-Sleep 2; "$(gc C:\r\grab.txt)"; if ($c -eq 0) { Is-At T:\Held; "there=$(Test-Path T:\Held\DesktopTilt.exe)"; Tight T:\Held } else { Is-At $pf; "there=True"; "tight-end" }'
  Check 'an old handle to the folder does not get at the installed one' ($t -match '(?s)^opened\s+code=\d+\s+at=True\s+opened (renamed|refused \d+)\s+at=True\s+there=True\s+tight-end$') $t; "      $(($t -split "`r?`n") -join ' / ')"
  # the folder is empty, then not, then empty again, between the looks of the installer: in the order that matters, and as it comes
  $null = Low 'md T:\Race, T:\Flip'; $t = Adm 'C:\r\placeprobe.exe race T:\Race'; Check 'a folder that only looks empty again is refused' ($t -match '(?s)^empty: 0\s+prepared: 5\s+settled: 5$') $t
  $null = Low 'ri C:\r\go -force -ea 0; Start-Process C:\r\placeprobe.exe "flip T:\Flip C:\r\go" -WindowStyle Hidden -RedirectStandardOutput C:\r\grab.txt; Start-Sleep 1'
  $t = Adm '$n = 0; $bad = 0; for ($i = 0; $i -lt 12; $i++) { $c = Setup "--no-start --dir T:\Flip"; if ($c -eq 0) { $n++; $w = @(Tight T:\Flip); if ($w.Count -ne 1) { $bad++; $w[0] }; $null = Setup "--no-start --dir `"$pf`"" }; if (!(Test-Path T:\Flip)) { $null = md T:\Flip; $null = icacls T:\Flip /reset } }; sc C:\r\go x; Start-Sleep 1; "installed=$n loose=$bad flips=$(gc C:\r\grab.txt)"'
  Check 'nor does it get in by trying' ($t -match '(?m)^installed=\d+ loose=0 flips=[1-9]\d*') $t; "      $t"
  # a file of its own in Program Files, from a time when the folder was loose
  $null = Adm 'Setup "--dir `"$pf`""; $null = icacls $pf /grant "lab:(OI)(CI)M"'; $null = Low 'sc "C:\Program Files\DesktopTilt\dwmapi.dll" x'; $t = Adm '"planted=$(Test-Path $pf\dwmapi.dll)"; Setup; ri $pf\dwmapi.dll; Setup; Is-At $pf; Tight $pf'; Check 'what was put into a loose Program Files folder is not taken along' ($t -match '(?s)^planted=True\s+145\s+0\s+at=True\s+tight-end') $t
  # a copy whose folder belongs to the person, as the first version of this installer left it
  $null = Adm 'Setup "--dir `"$pf`""; ri T:\Held-taken -recurse -force -ea 0; $null = icacls $pf /setowner lab /t /q'; $t = Adm '(Get-Acl $pf).Owner; Setup; Is-At $pf; Tight $pf'
  Check 'an update takes Program Files back from the person' ($t -match '(?s)^\S*\\lab\s+0\s+at=True\s+tight-end') $t; $t = Low $try.Replace('{0}', 'C:\Program Files\DesktopTilt'); Check 'and then it cannot be changed' ($t -match $safe) $t
  $null = Adm 'Setup "--dir T:\Person"; $null = icacls T:\Person /setowner lab /q'; $t = Adm 'Setup; Is-At T:\Person; Setup "--dir `"$pf`""; Is-At $pf; "old=$(Test-Path T:\Person)"'
  Check 'elsewhere it is refused, and can be moved away' ($t -match '(?s)^5\s+at=True\s+0\s+at=True\s+old=False') $t
}
if ($parts -contains 'fail') {   # it ends in the middle
  $block = '$m = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\DesktopTilt.lnk"; ri $m -force -recurse -ea 0; $null = md $m; $null = sc "$m\x" x;'; $free = 'ri $m -force -recurse;'
  $t = Adm "$block Setup '--dir T:\New\DesktopTilt'; $free `"folder=`$(Test-Path T:\New)`""; $u = Gone
  Check 'a first installation that fails leaves nothing' ($t -match '(?s)^[1-9]\d*\s+folder=False' -and $u -match 'gone=True') "$t $u"
  $t = Adm "Setup; Set-Mine `$pf; $block Setup '--dir T:\New\DesktopTilt'; `"folder=`$(Test-Path T:\New)`"; $free Where-Is; Mine `$pf; Setup; Is-At `$pf"
  Check 'a move that fails: the old copy runs, nothing leads to the new place' ($t -match '(?s)^0\s+[1-9]\d*\s+folder=False\s+task=C:\\Program Files\\DesktopTilt\\DesktopTilt.exe;C:\\Program Files\\DesktopTilt entry=C:\\Program Files\\DesktopTilt;.* runs=1;C:\\Program Files\\DesktopTilt\\DesktopTilt.exe\s+mine=True\s+0\s+at=True') $t
  # Task Scheduler is off, which only SYSTEM can do: the task cannot be removed
  $sys = 'function As-System($c) { [IO.File]::WriteAllText("C:\r\sys.ps1", $c); $null = sc.exe create dtsys binPath= "cmd.exe /c powershell -NoProfile -ExecutionPolicy Bypass -File C:\r\sys.ps1"; $null = sc.exe start dtsys; Start-Sleep 1; $null = sc.exe delete dtsys; ri C:\r\sys.ps1 }; '
  $t = Adm ($sys + 'Setup "--dir T:\DesktopTilt"; As-System "sc.exe config Schedule start= disabled; sc.exe stop Schedule"; for ($i = 0; $i -lt 20 -and (gsv Schedule).Status -ne "Stopped"; $i++) { Start-Sleep -m 500 }; "down=$((gsv Schedule).Status)"; $c = Setup "--uninstall"; "code=$c still=$((gsv Schedule).Status) files=$(Test-Path T:\DesktopTilt\DesktopTilt.exe),$(Test-Path T:\DesktopTilt\DesktopTiltSetup.exe) entry=$(Test-Path $key)"; Tight T:\DesktopTilt; As-System "sc.exe config Schedule start= auto; sc.exe start Schedule"; Start-Sleep 2; "task=$(!!(Get-ScheduledTask DesktopTilt -ea 0))"; Setup "--uninstall"; "after=$(Test-Path T:\DesktopTilt)"'); $u = Gone
  Check 'the task cannot be removed: the program stays, in a tight folder' ($t -match '(?s)^0\s+down=Stopped\s+code=[1-9]\d* still=Stopped files=True,True entry=True\s+tight-end\s+task=True') $t; Check 'and goes when it is uninstalled again' ($t -match '(?s)task=True\s+0\s+after=False$' -and $u -match 'gone=True') "$t $u"
}
if ($parts -contains 'task') {   # Task Scheduler refuses the task (#11), staged by letting nobody add a file to the folder of the tasks
  $no = 'icacls C:\Windows\System32\Tasks /deny "*S-1-5-18:(WD,AD)" "*S-1-5-32-544:(WD,AD)" | Out-Null; '; $yes = 'icacls C:\Windows\System32\Tasks /remove:d "*S-1-5-18" "*S-1-5-32-544" | Out-Null; '
  $hand = '"hand=$((gi $key -ea 0).GetValue(''StartedByHand'')) task=$(!!(Get-ScheduledTask DesktopTilt -ea 0)) link=$(((Lnk DesktopTilt) -split '';'')[0]) runs=$(@(gps DesktopTilt -ea 0).Count -gt 0)"'
  $rights = '$p = @(gps DesktopTilt -ea 0)[0]; "runs=$(!!$p) ordinary=$(try { !!$p.MainModule.FileName } catch { $false })"'   # an ordinary program cannot look into one with more rights
  $tasks = Adm '(Get-Acl C:\Windows\System32\Tasks).Sddl'
  $t = Adm "$no Setup '--autostart'"; $u = Gone; Check 'to start at sign-in it needs the task: nothing is left' ($t -match '^5$' -and $u -match 'gone=True') "$t $u"
  $t = Adm "Setup '--no-autostart'; $hand; Tight `$pf"; Check 'without that it is installed, to be started by hand' ($t -match '(?s)^0\s+hand=1 task=False link=C:\\Program Files\\DesktopTilt\\DesktopTilt.exe runs=False\s+tight-end$') $t
  $t = Low 'Start-Process "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\DesktopTilt.lnk"; Start-Sleep 4'; $t = Low $rights; Check 'the Start menu starts it, with ordinary rights' ($t -eq 'runs=True ordinary=True') $t
  $null = Low 'Start-Process "C:\Program Files\DesktopTilt\DesktopTiltSettings.exe"'; $a = PSG 'Start-Sleep 2; @(gps consent -ea 0).Count'; Press-Yes; $t = Low '@(gps DesktopTiltSettings -ea 0).Count; try { !!(gps DesktopTiltSettings).MainModule.FileName } catch { $false }'; $null = Adm 'gps DesktopTiltSettings -ea 0 | spps -force'; Check 'its settings ask for the rights to save them' ($a -eq '1' -and $t -match '(?s)^1\s+False$') "$a $t"
  $null = Low "$ui; Start-Process C:\r\DesktopTiltSetup.exe '--lang en'; Start-Sleep 2; Click Reinstall"; Press-Yes; $a = Low "$ui; Look; Click Done"; $t = Low $rights; $u = Adm $hand
  Check 'an update while it runs: it runs again, still with ordinary rights' ($a -match 'standard user permissions' -and $t -eq 'runs=True ordinary=True' -and $u -match '^hand=1 task=False .* runs=True$') "$a $t $u"
  $t = Adm "Setup '--uninstall'"; $u = Gone; Check 'uninstalled' ($t -eq '0' -and $u -match 'gone=True') "$t $u"
  # in the window: refused, the switch off, again
  $null = Low "$ui; Start-Process C:\r\DesktopTiltSetup.exe '--lang en'; Start-Sleep 2; Click Install"; Press-Yes; $a = Low "$ui; Look; Switch-It; Click 'Try again'"; Press-Yes; $b = Low "$ui; Look; Click 'Start DesktopTilt'; Start-Sleep 5"; $t = Low $rights; $u = Adm $hand
  Check 'the window says how to go on' ($a -match 'could not be created.*turn off Start at sign-in') $a; Check 'and then installs it' ($b -match 'has been installed.*scheduled task is unavailable.*Start DesktopTilt') $b; Check 'started from there, with ordinary rights' ($t -eq 'runs=True ordinary=True' -and $u -match '^hand=1 task=False') "$t $u"
  # the task can be made again
  $t = Adm "$yes Setup; $hand; `"logon=`$((Get-ScheduledTask DesktopTilt).Triggers[0].Enabled)`""; Check 'an update makes the task as soon as it can; signing in still starts nothing' ($t -match '(?s)^0\s+hand=0 task=True link=C:\\Windows\\System32\\schtasks.exe runs=True\s+logon=False$') $t
  $t = Low $rights; Check 'through the task it has the rights of an administrator again' ($t -eq 'runs=True ordinary=False') $t
  # Switched on first: Task Scheduler does not write a task that is as before, and so does not refuse it either.
  $t = Adm "`$null = Setup '--autostart'; $no `$f = 'C:\Windows\System32\Tasks\DesktopTilt'; icacls `$f /deny '*S-1-5-18:(W,D)' '*S-1-5-32-544:(W,D)' | Out-Null; `$c = Setup '--no-autostart'; `"code=`$c`"; icacls `$f /remove:d '*S-1-5-18' '*S-1-5-32-544' | Out-Null; $yes Where-Is; $hand; `"logon=`$((Get-ScheduledTask DesktopTilt).Triggers[0].Enabled)`""; Check 'a task that is there and cannot be changed: the update fails, and the task goes on' ($t -match '(?s)^code=[1-9]\d*\s+task=C:\\Program Files\\DesktopTilt\\DesktopTilt.exe.*hand=0 task=True link=C:\\Windows\\System32\\schtasks.exe runs=True\s+logon=True$') $t; "      $(($t -split "`r?`n")[0])"
  $t = Adm "$yes (Get-Acl C:\Windows\System32\Tasks).Sddl"; Check 'the folder of the tasks is as it was' ($t -eq $tasks) $t
}
Clean; $t = Gone; Check 'clean again' ($t -match 'gone=True') $t
$t = PSG ('"select volume T`r`ndelete partition override`r`nselect volume C`r`nextend" | sc C:\r\dp.txt; $null = diskpart /s C:\r\dp.txt; $null = fsutil 8dot3name set C: {0}; ri C:\r\dp.txt, C:\r\placeprobe.exe, C:\r\my-ran.txt, C:\r\go, C:\r\grab.txt, C:\r\v.vhd -force -ea 0; "drive=$(Test-Path T:\)"' -f $short); Check 'the drive is C: again' ($t -match 'drive=False') $t
"$script:bad failed"
