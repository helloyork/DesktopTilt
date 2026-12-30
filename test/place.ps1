# Where the installer puts the program, in the VM, from this PC: other drives and folders, moving, and what an ordinary program can
# do to the place. Needs bin\ built and obj\placeprobe.exe (build.ps1 placeprobe). Makes a drive T: from a file in the guest.
#   -Do install,short,refuse,attack,fail     each part starts clean and can run in a VM of its own
param([string]$Do = 'install,short,refuse,attack,fail')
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

Put "$root\bin\DesktopTiltSetup.exe" C:\r\DesktopTiltSetup.exe; Put "$root\obj\placeprobe.exe" C:\r\placeprobe.exe
$t = PSG 'if (!(Test-Path T:\)) { ri C:\r\t.vhd -ea 0; "create vdisk file=C:\r\t.vhd maximum=400 type=expandable`r`nselect vdisk file=C:\r\t.vhd`r`nattach vdisk`r`ncreate partition primary`r`nformat fs=ntfs quick`r`nassign letter=T" | sc C:\r\dp.txt; $null = diskpart /s C:\r\dp.txt; Start-Sleep 2 }; Test-Path T:\; $null = fsutil 8dot3name set C: 0'
Check 'a second drive' ($t -match 'True') $t; Clean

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
if ($parts -contains 'short') {   # the same folder, written in another way
  $t = Adm 'Setup "--dir C:\DesktopTilt"; Set-Mine C:\DesktopTilt; $s = (New-Object -ComObject Scripting.FileSystemObject).GetFolder("C:\DesktopTilt").ShortPath; "short=$s"; Setup "--dir $s"; Is-At C:\DesktopTilt; Mine C:\DesktopTilt; subst S: C:\; Setup "--dir S:\DesktopTilt"; subst S: /d; Is-At C:\DesktopTilt; Mine C:\DesktopTilt; Setup "--dir c:/desktoptilt/"; Is-At C:\DesktopTilt; Mine C:\DesktopTilt'
  Check 'the short name of its folder: an update, nothing is lost' ($t -match '(?s)^0\s+short=C:\\DESKTO~\d\s+0\s+at=True\s+mine=True') $t
  Check 'through a drive of subst, and in small letters: the same' ($t -match '(?s)(at=True\s+mine=True\s+0\s+){2}at=True\s+mine=True$') $t
  $t = Adm 'Setup "--dir `"$pf`""; "old=$(Test-Path C:\DesktopTilt)"; Setup "--dir C:\PROGRA~1\DesktopTilt"; Is-At $pf; Mine $pf; Tight $pf'
  Check 'Program Files by its short name' ($t -match '(?s)^0\s+old=False\s+0\s+at=True\s+mine=True\s+tight-end') $t
}
if ($parts -contains 'refuse') {   # places it does not take. The installed copy stays as it is and goes on running
  $null = Low 'md T:\Loose, T:\Loose\in, T:\Files; sc T:\Files\a.txt x; md T:\Ours; sc T:\Ours\DesktopTilt.ini "enter_ms = 1"; md T:\Dll; sc T:\Dll\dwmapi.dll x'
  $null = Adm 'Setup; Set-Mine $pf; md T:\Real; cmd /c "mklink /J T:\link T:\Real"; sc T:\file x; $a = New-Object Security.AccessControl.DirectorySecurity; $a.SetSecurityDescriptorSddlForm("O:BAD:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)"); [IO.Directory]::CreateDirectory("T:\Admin", $a); [IO.Directory]::CreateDirectory("T:\Sub", $a); md T:\Sub\DesktopTilt.exe'
  $list = 'T:\Loose\DesktopTilt', 'T:\Files', 'T:\Ours', 'T:\Dll', 'T:\link', 'T:\link\DesktopTilt', 'T:\file\DesktopTilt', 'T:\Sub', 'C:\Users\lab\Apps\DesktopTilt', 'C:\Users\Public\Documents\x', 'T:\%x%\DesktopTilt', 'T:\x:y', '\\localhost\c$\DesktopTilt', '\\?\T:\DesktopTilt', 'Q:\DesktopTilt', ('T:\' + 'a' * 190)
  $t = Adm (($list | % { '"$(Setup ''--dir {0}'') $(@(C:\r\placeprobe.exe why ''{0}'')[0])"' -f $_ }) -join "`r`n"); $rows = @($t -split "`r?`n" | ? { $_ }); Check 'an answer for each' ($rows.Count -eq $list.Count) $t
  for ($i = 0; $i -lt $list.Count; $i++) { $r = "$($rows[$i])"; $c = ($r -split ' ')[0]; Check "refused ($c): $($list[$i].Substring(0, [Math]::Min(40, $list[$i].Length)))" ($c -match '^\d+$' -and $c -ne '0' -and $r -match "^$c $c \| .* \| .+") $r }
  $t = Adm 'Is-At $pf; Mine $pf; "left=$((ls T:\ -Name | sort) -join ",") $((ls T:\Loose, T:\Ours, T:\Files, T:\Real | % Name) -join ",")"'
  Check 'and nothing has changed' ($t -match '(?s)^at=True\s+mine=True\s+left=Admin,Dll,file,Files,link,Loose,Ours,Real,Sub in,DesktopTilt.ini,a.txt$') $t
  $t = Adm 'Setup "--dir T:\Admin\DesktopTilt"; Is-At T:\Admin\DesktopTilt; Mine T:\Admin\DesktopTilt; Tight T:\Admin\DesktopTilt'
  Check 'a folder of the administrators is fine' ($t -match '(?s)^0\s+at=True\s+mine=True\s+tight-end') $t
}
if ($parts -contains 'attack') {   # an ordinary program of the same person against the installed copy
  $try = 'whoami /groups | sls "S-1-16-8192" | % { "medium" }; $d = "{0}"; $null = icacls $d /grant "${env:USERNAME}:(OI)(CI)F" 2>&1; "grant=$LASTEXITCODE"; $null = icacls "$d\DesktopTilt.exe" /grant "${env:USERNAME}:F" 2>&1; "grant file=$LASTEXITCODE"; try { sc "$d\new.dll" x -ea Stop; "wrote" } catch { "write refused" }; try { ren $d other -ea Stop; "renamed" } catch { "rename refused" }; try { sc "$d\DesktopTilt.ini" x -ea Stop; "wrote ini" } catch { "ini refused" }'
  $safe = '(?s)^medium\s+grant=[1-9]\d*\s+grant file=[1-9]\d*\s+write refused\s+rename refused\s+ini refused$'
  foreach ($d in 'T:\DesktopTilt', 'C:\Program Files\DesktopTilt') { $null = Adm "Setup '--dir `"$d`"'"; $t = Low $try.Replace('{0}', $d); Check "it cannot change $d" ($t -match $safe) $t }
  # a folder that it opened before the installation, with the right to rename it
  $null = Low 'md T:\Held; Start-Process C:\r\placeprobe.exe "grab T:\Held C:\r\go" -WindowStyle Hidden -RedirectStandardOutput C:\r\grab.txt; Start-Sleep 1'
  $t = Adm '"$(gc C:\r\grab.txt)"; $c = Setup "--dir T:\Held"; "code=$c"; if ($c -eq 0) { Is-At T:\Held } else { Is-At $pf }; sc C:\r\go x; Start-Sleep 2; "$(gc C:\r\grab.txt)"; if ($c -eq 0) { Is-At T:\Held; "there=$(Test-Path T:\Held\DesktopTilt.exe)"; Tight T:\Held } else { Is-At $pf; "there=True"; "tight-end" }'
  Check 'an old handle to the folder does not get at the installed one' ($t -match '(?s)^opened\s+code=\d+\s+at=True\s+opened (renamed|refused \d+)\s+at=True\s+there=True\s+tight-end$') $t; "      $(($t -split "`r?`n") -join ' / ')"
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
  # Task Scheduler does not answer: its process is ended, and Windows starts it again only after a minute
  $t = Adm 'Setup "--dir T:\DesktopTilt"; $id = (gcim Win32_Service -Filter "Name=''Schedule''").ProcessId; "alone=$(@(gcim Win32_Service -Filter "ProcessId=$id").Count)"; spps -Id $id -Force; Start-Sleep 1; "down=$((gsv Schedule).Status)"; $c = Setup "--uninstall"; "code=$c still=$((gsv Schedule).Status) files=$(Test-Path T:\DesktopTilt\DesktopTilt.exe),$(Test-Path T:\DesktopTilt\DesktopTiltSetup.exe) entry=$(Test-Path $key)"; Tight T:\DesktopTilt; sasv Schedule; Start-Sleep 2; "task=$(!!(Get-ScheduledTask DesktopTilt -ea 0))"; Setup "--uninstall"; "after=$(Test-Path T:\DesktopTilt)"'; $u = Gone
  Check 'the task cannot be removed: the program stays, in a tight folder' ($t -match '(?s)^0\s+alone=1\s+down=Stopped\s+code=[1-9]\d* still=Stopped files=True,True entry=True\s+tight-end\s+task=True') $t; Check 'and goes when it is uninstalled again' ($t -match '(?s)task=True\s+0\s+after=False$' -and $u -match 'gone=True') "$t $u"
}
Clean; $t = Gone; Check 'clean again' ($t -match 'gone=True') $t
$null = PSG '"select vdisk file=C:\r\t.vhd`r`ndetach vdisk" | sc C:\r\dp.txt; $null = diskpart /s C:\r\dp.txt; ri C:\r\t.vhd, C:\r\dp.txt, C:\r\placeprobe.exe, C:\r\my-ran.txt, C:\r\go, C:\r\grab.txt -force -ea 0'
"$script:bad failed"
