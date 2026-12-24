# 安装 / 更新：install.ps1      卸载：install.ps1 -Uninstall
# 装到 Program Files，登录时以管理员权限自动启动（任务计划程序里的任务 DesktopTilt）。
param([switch]$Uninstall, [string]$User, [switch]$Quiet)
$ErrorActionPreference = 'Stop'
$me = [Security.Principal.WindowsIdentity]::GetCurrent(); if (!$User) { $User = $me.Name }
if (!([Security.Principal.WindowsPrincipal]$me).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
  # The user is passed on: the administrator who confirms may be someone else.
  $a = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -User `"$User`""; if ($Uninstall) { $a += ' -Uninstall' }; if ($Quiet) { $a += ' -Quiet' }
  try { $p = Start-Process powershell -Verb RunAs -ArgumentList $a -PassThru -Wait; exit $p.ExitCode } catch { Write-Host '没有得到管理员确认，什么都没改。'; exit 1 }
}
$dir = Join-Path $(if ($env:ProgramW6432) { $env:ProgramW6432 } else { $env:ProgramFiles }) 'DesktopTilt'; $exe = "$dir\DesktopTilt.exe"; $src = "$PSScriptRoot\bin"; $task = 'DesktopTilt'; $menu = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\DesktopTilt.lnk"; $menuSet = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\DesktopTilt 设置.lnk"
function Stop-Running {   # any copy: only one can run
  $w = @(Get-Process DesktopTiltSettings -ErrorAction SilentlyContinue); foreach ($p in $w) { $null = $p.CloseMainWindow() }   # it saves what is waiting
  foreach ($p in $w) { if (!$p.WaitForExit(3000)) { $p | Stop-Process -Force; Start-Sleep -Milliseconds 300 } }
  $quit = if (Test-Path $exe) { $exe } elseif (Test-Path "$src\DesktopTilt.exe") { "$src\DesktopTilt.exe" }
  if (!(Get-Process DesktopTilt -ErrorAction SilentlyContinue)) { return }
  if ($quit) { $null = Start-Process $quit --quit -PassThru }
  for ($i = 0; $i -lt 50 -and (Get-Process DesktopTilt -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Milliseconds 200 }   # it may be finishing a recording
  Get-Process DesktopTilt -ErrorAction SilentlyContinue | Stop-Process -Force
  Start-Sleep -Milliseconds 300
}
# The new settings file, with its comments and new entries, and the values the old one had.
function Merge-Settings($old, $new) {
  $have = @{}; foreach ($l in $old -split "`r?`n") { if ($l -match '^\s*([a-z_0-9]+)\s*=\s*([^#;]*?)\s*([#;].*)?$') { $have[$Matches[1]] = $Matches[2] } }
  if ("$($have['hotkey'])" -match ',') {   # it used to be a list, with Win+Tab in it
    $k = @($have['hotkey'] -split ',' | ForEach-Object { $_.Trim() }); if (!$have.ContainsKey('take_win_tab')) { $have['take_win_tab'] = "$([int]($k -contains 'Win+Tab'))" }
    $k = @($k | Where-Object { $_ -and $_ -ne 'Win+Tab' }); $have['hotkey'] = "$($k[0])"; $have['hotkey_spare'] = "$($k[1])"
  }
  if ($have.ContainsKey('layout_key') -and "$($have['record_key'])" -eq 'Ctrl+Alt+F9') { $have.Remove('record_key') }   # the default of the versions that had a layout_key; none is set now
  ($new -split "`r?`n" | ForEach-Object {
    if ($_ -match '^([a-z_0-9]+)(\s*=\s*)([^#;]*?)(\s*)([#;].*)?$' -and $have.ContainsKey($Matches[1]) -and $have[$Matches[1]] -ne $Matches[3]) { $Matches[1] + $Matches[2] + $have[$Matches[1]] + $(if ($Matches[5]) { '    ' + $Matches[5] }) } else { $_ }
  }) -join "`r`n"
}
$code = 0
try {
  if ($Uninstall) {
    Stop-Running
    if (Get-ScheduledTask $task -ErrorAction SilentlyContinue) { Unregister-ScheduledTask $task -Confirm:$false }
    foreach ($f in 'DesktopTilt.exe', 'DesktopTiltSettings.exe', 'DesktopTilt.ini', 'DesktopTilt.ini.bak', 'DesktopTilt.log', 'DesktopTilt.prev.log') { if (Test-Path "$dir\$f") { Remove-Item "$dir\$f" -Force } }
    foreach ($m in $menu, $menuSet) { if (Test-Path $m) { Remove-Item $m } }
    if ((Test-Path $dir) -and !(Get-ChildItem $dir -Force)) { Remove-Item $dir }
    Write-Host '已卸载。录制的视频没有动。'
  } else {
    foreach ($f in 'DesktopTilt.exe', 'DesktopTiltSettings.exe') { if (!(Test-Path "$src\$f")) { throw "找不到 $src\$f，先运行 build.ps1。" } }
    Stop-Running; $null = New-Item -ItemType Directory $dir -Force; Copy-Item "$src\DesktopTilt.exe" $exe -Force; Copy-Item "$src\DesktopTiltSettings.exe" $dir -Force
    $ini = "$dir\DesktopTilt.ini"
    if (Test-Path $ini) {
      $was = [IO.File]::ReadAllText($ini); $now = Merge-Settings $was ([IO.File]::ReadAllText("$src\DesktopTilt.ini"))
      if ($now -ne $was) { Copy-Item $ini "$ini.bak" -Force; [IO.File]::WriteAllText($ini, $now) }
    } else { Copy-Item "$src\DesktopTilt.ini" $dir }
    $s = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero) -Priority 4 -MultipleInstances IgnoreNew   # the defaults: stopped after three days, low priority, not on battery
    $null = Register-ScheduledTask $task -Force -Description '桌面后退：登录时启动' -Action (New-ScheduledTaskAction -Execute $exe -WorkingDirectory $dir) -Trigger (New-ScheduledTaskTrigger -AtLogOn -User $User) -Principal (New-ScheduledTaskPrincipal -UserId $User -LogonType Interactive -RunLevel Highest) -Settings $s
    $l = (New-Object -ComObject WScript.Shell).CreateShortcut($menu)   # to start it again after leaving it: through the task, so without a prompt
    $l.TargetPath = "$env:SystemRoot\System32\schtasks.exe"; $l.Arguments = "/run /tn $task"; $l.IconLocation = "$exe,0"; $l.WindowStyle = 7; $l.Save()
    $l = (New-Object -ComObject WScript.Shell).CreateShortcut("$dir\settings.lnk"); $l.TargetPath = "$dir\DesktopTiltSettings.exe"; $l.WorkingDirectory = $dir; $l.Save(); Move-Item "$dir\settings.lnk" $menuSet -Force   # not under its own name: that fails where the system's code page has no Chinese
    Start-ScheduledTask $task; for ($i = 0; $i -lt 25 -and !(Get-Process DesktopTilt -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Milliseconds 200 }
    if (!(Get-Process DesktopTilt -ErrorAction SilentlyContinue)) { throw '装好了，但没有启动起来。看看任务计划程序里的 DesktopTilt。' }
    Write-Host "已安装到 $dir 并启动，以后登录时自动启动。从托盘退出后，可以在开始菜单里再打开。右键点托盘图标可以打开设置。"
  }
} catch { Write-Host "失败：$_"; $code = 1 }
if (!$Quiet) { $null = Read-Host '按回车关闭' }
exit $code
