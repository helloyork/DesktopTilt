# The installer, in the VM, from this PC: everything a person can do with it, with the real prompts of
# Windows answered through the virtual keyboard. About six minutes. Needs bin\ built, and app\ or any
# folder with an older pair of programs for the update from install.ps1 (-Old).
param([string]$Old = "$PSScriptRoot\..\app", [string]$OldScript = '9a9c136:install.ps1', [string]$Shots)
[Console]::OutputEncoding = [Text.Encoding]::UTF8; . $PSScriptRoot\vm.ps1; $root = "$PSScriptRoot\.."; $script:bad = 0
function Check($what, $ok, $more = '') { if ($ok) { "ok  : $what" } else { $script:bad++; "FAIL: $what   $more" } }
function Key($hid, $mod = 0) { $null = & $cli $x MKS sendKeyEvent ('0x{0:X}' -f ($hid * 65536 + 7)) $mod 2>&1; Start-Sleep -m 60 }
function Prompt-Up { "$(PSG '@(gps consent -ea 0).Count')" -ne '0' }
function Answer([switch]$No, [string]$Password) {   # the prompt is on a desktop that no program in the guest can reach
  for ($i = 0; $i -lt 12 -and !(Prompt-Up); $i++) { Start-Sleep -m 300 }; Start-Sleep -m 1200; if ($Shots) { $null = Shot "$Shots\prompt.png" }
  if ($No) { Key 41 } elseif ($Password) { foreach ($c in $Password.ToCharArray()) { Key $(if ($c -eq '0') { 39 } else { 29 + [int]"$c" }) }; Key 40 } else { Key 80; Key 40 }   # Esc; digits and Enter; from No to Yes and Enter
  for ($i = 0; $i -lt 20 -and (Prompt-Up); $i++) { Start-Sleep -m 300 }; Start-Sleep -m 500   # vmrun starts nothing on the desktop meanwhile, and does not come back
}
# What is on the computer, as an administrator sees it.
$state = @'
$d = 'C:\Program Files\DesktopTilt'; $m = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs"; $t = Get-ScheduledTask DesktopTilt -ea 0; $k = gi 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\DesktopTilt' -ea 0; $p = @(gcim Win32_Process -Filter 'Name="DesktopTilt.exe"' | ? CommandLine -notmatch '--capture' | % { gps -Id $_.ProcessId -ea 0 })   # the program, not its helper of the same name
$who = ''; if ($t) { $who = ([xml](Export-ScheduledTask DesktopTilt)).Task.Principals.Principal.UserId }
'files=' + ((ls $d -Force -ea 0 | % Name | sort) -join ',')
'links=' + ((ls $m -Filter DesktopTilt*.lnk | % BaseName | sort) -join ',')
"task=$(if ($t) { "$who|$($t.Triggers[0].UserId)|$($t.Triggers[0].Enabled)|$($t.Principal.RunLevel)|$($t.Settings.Priority)|$($t.Settings.ExecutionTimeLimit)|$($t.Settings.DisallowStartIfOnBatteries)|$($t.Description)" })"
"entry=$(if ($k) { "$($k.GetValue('DisplayName'))|$($k.GetValue('DisplayVersion'))|$($k.GetValue('UninstallString'))|$($k.GetValue('QuietUninstallString'))|$($k.GetValue('EstimatedSize'))" })"
"runs=$($p.Count)|$(if ($p) { "$($p[0].SessionId)|$($p[0].Path)" })"
"temp=$(@(ls $env:SystemRoot\Temp -Filter DesktopTilt-* -Force -ea 0).Count)"
'@
function State { $h = @{}; foreach ($l in (PSG $state) -split "`r?`n") { $i = $l.IndexOf('='); if ($i -gt 0) { $h[$l.Substring(0, $i)] = $l.Substring($i + 1) } }; $h }
function Nothing-Left($what) { $s = State; Check $what (!$s.files -and !$s.links -and !$s.task -and !$s.entry -and $s.runs -eq '0|' -and $s.temp -eq '0') ($s.GetEnumerator() | % { "$($_.Key)=$($_.Value)" }) }
# The window, through UI Automation: Look reads all its texts, Click presses a button by name, with the window in front as it is
# for a person: a prompt asked for from behind only blinks in the taskbar.
$ui = @'
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes; $A = [Windows.Automation.AutomationElement]
Add-Type 'using System; using System.Runtime.InteropServices; public static class W { [DllImport("user32", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t); [DllImport("user32")] static extern bool SetForegroundWindow(IntPtr h); [DllImport("user32")] static extern void keybd_event(byte v, byte s, uint f, UIntPtr e); public static void Front(IntPtr h) { keybd_event(0x12, 0, 0, UIntPtr.Zero); SetForegroundWindow(h); keybd_event(0x12, 0, 2, UIntPtr.Zero); System.Threading.Thread.Sleep(300); } }'
function Win { for ($i = 0; $i -lt 50; $i++) { $h = [W]::FindWindow('DesktopTilt.setup', [NullString]::Value); if ($h -ne [IntPtr]::Zero) { return $A::FromHandle($h) }; Start-Sleep -m 100 } }
function All($w) { $w.FindAll([Windows.Automation.TreeScope]::Descendants, [Windows.Automation.Condition]::TrueCondition) }
function Look { $w = Win; (@($w.Current.Name) + @(All $w | % { $_.Current.Name + $(if (!$_.Current.IsEnabled) { ' (grey)' }) } | ? { $_ })) -join ' / ' }
function Click($n) { [W]::Front([IntPtr](Win).Current.NativeWindowHandle); All (Win) | ? { $_.Current.Name -eq $n -and $_.Current.ControlType.ProgrammaticName -match 'Button' } | select -First 1 | % { $_.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke() } }
function Wait-For($re, $s = 25) { for ($i = 0; $i -lt $s * 4; $i++) { $l = Look; if ($l -match $re) { return $l }; Start-Sleep -m 250 }; "TIMEOUT: $l" }
'@
function UI($body) { PSG -I "$ui`r`n$body" }
function Silent($line, $exe = 'C:\r\DesktopTiltSetup.exe') { PSG "(Start-Process '$exe' '$line' -PassThru -Wait).ExitCode" }   # as an administrator, from another session: how it is deployed
# On the desktop of the person with administrator rights and no prompt, as the tray does it.
function As-Admin($exe, $line = '') { $null = PSG "`$null = Register-ScheduledTask dtset -Force -Action (New-ScheduledTaskAction -Execute '$exe' $(if ($line) { "-Argument '$line'" })) -Principal (New-ScheduledTaskPrincipal -UserId lab -LogonType Interactive -RunLevel Highest); Start-ScheduledTask dtset; Start-Sleep 3; Unregister-ScheduledTask dtset -Confirm:`$false" }
function Settings-Window { As-Admin "$home1\DesktopTiltSettings.exe"; Check 'the settings window is open' ((PSG '@(gps DesktopTiltSettings -ea 0).Count') -eq '1') }
function Runs { (State).runs }
$sid = PSG '([Security.Principal.NTAccount]"lab").Translate([Security.Principal.SecurityIdentifier]).Value'; $home1 = 'C:\Program Files\DesktopTilt'
$full = 'DesktopTilt.exe,DesktopTilt.ini,DesktopTiltSettings.exe,DesktopTiltSetup.exe,licenses.txt'

Put "$root\bin\DesktopTiltSetup.exe" C:\r\DesktopTiltSetup.exe
$null = PSG 'gps DesktopTilt,DesktopTiltSettings,DesktopTiltSetup -ea 0 | spps -force'; if ((State).files) { $null = Silent '--silent --uninstall'; Start-Sleep 2 }; Nothing-Left 'a clean start'

# ---- the window: declined, installed, started
$t = UI "Start-Process C:\r\DesktopTiltSetup.exe; Wait-For 'Install /|Install$'; Click Install"; Check 'the window offers to install' ($t -match 'Install DesktopTilt.*Start at sign-in.*Install.*Cancel') $t
Answer -No; $t = UI "Wait-For 'Try again'"; Check 'prompt declined: says so' ($t -match 'Administrator permission is needed') $t; Nothing-Left 'and nothing was changed'
$null = UI "Click 'Try again'"; Answer; $t = UI "Wait-For 'has been installed|could not'"; Check 'installed' ($t -match 'has been installed.*Start DesktopTilt') $t; if ($Shots) { $null = Shot "$Shots\installed.png" }
$s = State; Check 'files' ($s.files -eq $full) $s.files; Check 'Start menu, English' ($s.links -eq 'DesktopTilt,DesktopTilt Settings') $s.links; Check 'task: for lab, highest, no limits, opt-in startup' ($s.task -match "^(lab|$sid)\|[^|]*\|False\|Highest\|4\|PT0S\|False\|DesktopTilt: starts at sign-in$") $s.task
Check 'installed-apps entry' ($s.entry -match '^DesktopTilt\|\d+\.\d+\.\d+(?:-stability\.\d+|-alt-tab\.preview\.\d+)?\|"C:\\Program Files\\DesktopTilt\\DesktopTiltSetup.exe" --uninstall\|.* --uninstall --silent\|\d{4}$') $s.entry; Check 'not started unasked' ($s.runs -eq '0|') $s.runs; Check 'settings file in English' ((PSG "(gc '$home1\DesktopTilt.ini' -raw) -match 'opens this program'") -eq 'True')
$null = UI "Click 'Start DesktopTilt'; Start-Sleep 3"; $s = State; Check 'Start starts it and closes the window' ($s.runs -eq "1|1|$home1\DesktopTilt.exe" -and (PSG '@(gps DesktopTiltSetup -ea 0).Count') -eq '0') $s.runs

# ---- the environment: what any program may write into HKCU must not lead the elevated one to a DLL of its own
$t = PSG @"
`$k = 'Registry::HKEY_USERS\$sid\Environment'; `$x = @(gps DesktopTilt -ea 0); `$x | spps -force; Start-Sleep 1
foreach (`$n in 'windir', 'SystemRoot') { Set-ItemProperty `$k `$n 'C:\r\fake' }
Start-ScheduledTask DesktopTilt; Start-Sleep 5; "runs: `$(@(gcim Win32_Process -Filter 'Name="DesktopTilt.exe"' | ? CommandLine -notmatch '--capture').Count)"; `$l = gc '$home1\DesktopTilt.log' -raw -Encoding UTF8; "desktops: `$(`$l -notmatch 'unavailable 0x|initialized|failed')"
foreach (`$n in 'windir', 'SystemRoot') { Remove-ItemProperty `$k `$n }
"@; Check 'a false windir in HKCU changes nothing' ($t -match 'runs: 1' -and $t -match 'desktops: True') $t

# ---- commands: only from programs with the same rights
$post = 'Add-Type ''using System; using System.Runtime.InteropServices; public static class P { [DllImport("user32", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t); [DllImport("user32")] public static extern bool IsWindowVisible(IntPtr h); [DllImport("user32")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l); }''; $h = [P]::FindWindow("DesktopTilt.overlay", [NullString]::Value); foreach ($n in 1, 3, 8, 11, 14) { [P]::PostMessage($h, 0x8003, [IntPtr]$n, [IntPtr]::Zero) }; Start-Sleep 2; [P]::IsWindowVisible($h)'
$t = PSG -I $post; Check 'a normal program cannot open the view or end it' (($t -split '\s+') -notcontains 'True' -and (Runs) -eq "1|1|$home1\DesktopTilt.exe") $t
$null = PSG -I "Start-Process '$home1\DesktopTilt.exe'; Start-Sleep 1"; Check 'started again with normal rights: nothing happens' ((Runs) -eq "1|1|$home1\DesktopTilt.exe" -and !(Prompt-Up))
$null = PSG -I "Start-Process '$home1\DesktopTilt.exe' '--quit'"; Answer; Start-Sleep 2; Check '--quit with normal rights asks, and then works' ((Runs) -eq '0|') (Runs)
$null = PSG 'schtasks /run /tn DesktopTilt; Start-Sleep 3'; $a = Runs; As-Admin "$home1\DesktopTilt.exe" '--quit'; Check '--quit with the same rights works' ($a -match '^1\|1\|' -and (Runs) -eq '0|') "$a $(Runs)"
# ---- A different executable or a held mutex is not a verified peer.
foreach ($f in 'DesktopTilt.exe', 'DesktopTilt.ini') { Put "$root\bin\$f" "C:\r\$f" }
$null = PSG -I 'Start-Process C:\r\DesktopTilt.exe -WorkingDirectory C:\r; Start-Sleep 2'; $a = Runs
$null = PSG 'schtasks /run /tn DesktopTilt; Start-Sleep 5'; Check 'the installed one does not take over a different path' ($a -eq '1|1|C:\r\DesktopTilt.exe' -and (Runs) -eq $a) "$a $(Runs)"
$null = PSG -I 'Start-Process C:\r\DesktopTilt.exe --quit -Wait; Start-Sleep 3'; $null = PSG 'schtasks /run /tn DesktopTilt; Start-Sleep 5'; Check 'starts after the other copy exits' ((Runs) -eq "1|1|$home1\DesktopTilt.exe") (Runs)
As-Admin "$home1\DesktopTilt.exe" '--quit'; $null = PSG -I 'Start-Process powershell "-NoProfile -WindowStyle Hidden -Command `$m = New-Object Threading.Mutex(`$true, ''Local\DesktopTilt''); Start-Sleep 12"; Start-Sleep 2'; $null = PSG 'schtasks /run /tn DesktopTilt; Start-Sleep 4'; Check 'held name cannot cause a duplicate hook process' ((Runs) -eq '0|') (Runs)
Start-Sleep 10; $null = PSG 'schtasks /run /tn DesktopTilt; Start-Sleep 5'; Check 'starts when held name is released' ((Runs) -eq "1|1|$home1\DesktopTilt.exe") (Runs)
As-Admin "$home1\DesktopTilt.exe" '--quit'; $null = PSG -I 'Start-Process C:\r\DesktopTilt.exe -WorkingDirectory C:\r; Start-Sleep 2'; $a = Runs; $c = Silent '--silent'; Check 'updating refuses to close a foreign portable copy' ($a -eq '1|1|C:\r\DesktopTilt.exe' -and $c -ne '0' -and (Runs) -eq $a) "$a $c $(Runs)"
$null = PSG -I 'Start-Process C:\r\DesktopTilt.exe --quit -Wait; Start-Sleep 3'; $c = Silent '--silent'; Check 'update works after portable exits' ($c -eq '0' -and (Runs) -eq "1|1|$home1\DesktopTilt.exe") "$c $(Runs)"

# ---- again over itself, with the program and its settings window open
Check 'only one window' ((UI "Start-Process C:\r\DesktopTiltSetup.exe; `$null = Win; Start-Process C:\r\DesktopTiltSetup.exe; Start-Sleep 1; @(gps DesktopTiltSetup).Count; Wait-For 'Reinstall'") -match '(?s)^1\s.*already installed.*Uninstall.*Reinstall')
Settings-Window; $null = UI 'Click Reinstall'; Answer; $t = UI "Wait-For 'has been installed|has been updated|could not'"; Check 'reinstalled while everything is open' ($t -match 'has been .*running again.*Done') $t
$s = State; Check 'running again, settings window closed' ($s.runs -eq "1|1|$home1\DesktopTilt.exe" -and (PSG '@(gps DesktopTiltSettings -ea 0).Count') -eq '0' -and ($s.files -replace ',DesktopTilt(\.prev)?\.log') -eq $full) "$($s.runs) $($s.files)"; $null = UI 'Click Done'

# ---- removed the way "Installed apps" does it
$null = UI "`$u = (gp 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\DesktopTilt').UninstallString; `$null = `$u -match '^`"(.*?)`" (.*)`$'; Start-Process `$Matches[1] `$Matches[2]; `$null = Wait-For 'will be removed'; Click Uninstall"; Answer; $t = UI "Wait-For 'has been uninstalled|could not'"; Check 'uninstalled from the list of apps' ($t -match 'has been uninstalled') $t
$null = UI 'Click Done'; Start-Sleep 3; Nothing-Left 'nothing left behind'

# ---- over a copy from the old install.ps1, with settings of its own, both programs running
$tmp = "$env:TEMP\dt-old"; $null = md $tmp -Force; cmd /c "git -C `"$root`" show $OldScript > `"$tmp\install.ps1`""; $null = PSG "ri C:\r\old -recurse -force -ea 0; md C:\r\old\bin"; Put "$tmp\install.ps1" C:\r\old\install.ps1; foreach ($f in 'DesktopTilt.exe', 'DesktopTiltSettings.exe', 'DesktopTilt.ini') { Put "$Old\$f" "C:\r\old\bin\$f" }; ri $tmp -recurse -force
$t = PSG "powershell -NoProfile -ExecutionPolicy Bypass -File C:\r\old\install.ps1 -Quiet; `$i = '$home1\DesktopTilt.ini'; `$c = [IO.File]::ReadAllText(`$i) -replace '(?m)^enter_ms = \S+', 'enter_ms = 345' -replace '(?m)^key_up = \S+', 'key_up = I' -replace '(?m)^key_left = \S+', 'key_left = Q' -replace '(?m)^record_key =', 'record_key = Ctrl+Alt+F10'; [IO.File]::WriteAllText(`$i, `$c)"; $s = State; Check 'a copy from install.ps1' ($s.task -and !$s.entry -and $s.runs -match '^1\|') "$t $($s.runs)"
Settings-Window; $c = Silent '--silent'; Check 'silent update: 0' ($c -eq '0') $c
$s = State; Check 'files, and the old settings beside' (($s.files -replace ',DesktopTilt(\.prev)?\.log') -eq 'DesktopTilt.exe,DesktopTilt.ini,DesktopTilt.ini.bak,DesktopTiltSettings.exe,DesktopTiltSetup.exe,licenses.txt' ) $s.files; Check 'running again, in the session of the person' ($s.runs -eq "1|1|$home1\DesktopTilt.exe") $s.runs; Check 'one name for the settings in the Start menu' ($s.links -eq 'DesktopTilt,DesktopTilt Settings') $s.links; Check 'task still for lab' ($s.task -match "^(lab|$sid)\|.*\|True\|Highest\|4\|PT0S\|False") $s.task
$t = PSG "gc '$home1\DesktopTilt.ini' | sls '^(enter_ms|key_up|key_left|record_\w+|language|hotkey) '"; Check 'left was on the key that is now for the desktops: its usual one' ($t -match 'key_left = A') $t; Check 'settings kept, those for recording gone' ($t -match 'enter_ms = 345' -and $t -match 'key_up = I' -and $t -notmatch 'record_' -and $t -match 'language = auto' -and $t -match 'hotkey = Win\+Shift\+Q') $t

# ---- choices that an update has to leave alone, and the other language
$c = Silent '--silent --no-autostart --lang zh'; $s = State; Check 'no start at sign-in, Chinese' ($c -eq '0' -and $s.task -match '\|False\|Highest.*登录时启动$' -and $s.links -eq 'DesktopTilt,DesktopTilt 设置') "$c $($s.task) $($s.links)"; Check 'and said in the settings' ((PSG "gc '$home1\DesktopTilt.ini' -Encoding UTF8 | sls '^language|归本程序'") -match '(?s)language = zh.*归本程序')
$null = Silent '--silent'; $s = State; Check 'the next update keeps both' ($s.task -match '\|False\|Highest.*登录时启动$' -and $s.links -match '设置') "$($s.task) $($s.links)"

# ---- a file that cannot be replaced: everything stays as it was
$t = PSG "`$f = [IO.File]::Open('$home1\DesktopTiltSettings.exe', 'Open', 'Read', 'Read'); `$a = (Get-FileHash '$home1\DesktopTilt.exe').Hash; `$w = (gi '$home1\DesktopTilt.exe').LastWriteTime; (Start-Process C:\r\DesktopTiltSetup.exe '--silent' -PassThru -Wait).ExitCode; `$f.Close(); (gi '$home1\DesktopTilt.exe').LastWriteTime -eq `$w; ls '$home1' | ? Name -match 'new|old'"; $s = State; Check 'a locked file: error 32, the old files stay, the program runs' ($t -match '(?s)^(32|5)\s+True\s*$' -and $s.runs -match '^1\|') "$t $($s.runs)"

# ---- silent removal; what is not ours stays
$null = PSG "sc '$home1\mine.txt' x"; $c = PSG "`$u = (gp 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\DesktopTilt').QuietUninstallString; `$null = `$u -match '^`"(.*?)`" (.*)`$'; (Start-Process `$Matches[1] `$Matches[2] -PassThru -Wait).ExitCode; Start-Sleep 3"; $s = State; Check 'silent uninstall: 0, a file of somebody else stays' ($c -eq '0' -and $s.files -eq 'mine.txt' -and !$s.task -and !$s.links -and !$s.entry -and $s.temp -eq '0') "$c $($s.files) $($s.links) $($s.temp)"; $null = PSG "ri '$home1' -recurse -force"
$c = Silent '--silent --uninstall'; Check 'nothing to remove: 0' ($c -eq '0') $c; Nothing-Left 'and still nothing'

# ---- somebody without administrator rights, and an administrator's password
$pw = "Aa-$([guid]::NewGuid().ToString('N').Substring(0, 11))"; $t = PSG "net user dtstd $pw /add"   # only for this test, removed below; net asks about more than 14 letters
try {
  $std = PSG '([Security.Principal.NTAccount]"dtstd").Translate([Security.Principal.SecurityIdentifier]).Value'
  $null = PSG "icacls C:\r /grant dtstd:RX"; $null = PSG -I "`$c = New-Object Management.Automation.PSCredential('dtstd', (ConvertTo-SecureString '$pw' -AsPlainText -Force)); Start-Process C:\r\DesktopTiltSetup.exe '--silent --no-start' -Credential `$c -WorkingDirectory C:\r"
  Answer -Password '1111'; for ($i = 0; $i -lt 20 -and (PSG '@(gps DesktopTiltSetup -ea 0).Count') -ne '0'; $i++) { Start-Sleep -m 500 }
  $s = State; Check 'the task is for the person, not for the administrator' ($s.files -eq $full -and $s.task -match "^(dtstd|$std)\|") "$($s.files) $($s.task)"
} finally { $null = PSG 'gps DesktopTiltSetup -ea 0 | spps -force'; $null = Silent '--silent --uninstall'; $null = PSG 'icacls C:\r /remove dtstd; $p = gcim Win32_UserProfile | ? LocalPath -eq C:\Users\dtstd; net user dtstd /delete; if ($p) { $p | rcim }; ri C:\r\old -recurse -force -ea 0' }
Start-Sleep 1; Nothing-Left 'and all gone again'
"$script:bad failed"
