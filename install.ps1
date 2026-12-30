# 开发用：安装 / 更新 bin 里刚编译的版本：install.ps1      卸载：install.ps1 -Uninstall
# 只是不带窗口地运行 bin\DesktopTiltSetup.exe，规则都在那里（src\install.h），这里没有第二份。
param([switch]$Uninstall, [string]$User, [switch]$Quiet, [string]$Lang, [string]$Dir)
$ErrorActionPreference = 'Stop'
$setup = "$PSScriptRoot\bin\DesktopTiltSetup.exe"
if (!(Test-Path $setup)) { Write-Host "找不到 $setup，先运行 build.ps1。"; exit 1 }
foreach ($f in 'DesktopTilt.exe', 'DesktopTiltSettings.exe', 'DesktopTilt.ini', 'DesktopTilt.en.ini') {   # it carries these; an older one would install older ones
  if (!$Uninstall -and (Test-Path "$PSScriptRoot\bin\$f") -and (Get-Item "$PSScriptRoot\bin\$f").LastWriteTime -gt (Get-Item $setup).LastWriteTime) { Write-Host "$f 比安装程序新，先运行 build.ps1。"; exit 1 }
}
$a = @('--silent'); if ($Uninstall) { $a += '--uninstall' }; if ($Lang) { $a += '--lang', $Lang }; if ($Dir) { $Dir = $Dir.TrimEnd('\'); $a += '--dir'; $a += '"' + $Dir + '"' }   # Start-Process joins the array as it is: spaces need quotes of their own, and a trailing backslash would escape the closing one
if ($User) { $a += '--user', ([Security.Principal.NTAccount]$User).Translate([Security.Principal.SecurityIdentifier]).Value }
$code = (Start-Process $setup $a -PassThru -Wait).ExitCode
$at = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\DesktopTilt' -ErrorAction SilentlyContinue).InstallLocation
Write-Host $(if ($code -eq 0) { if ($Uninstall) { '已卸载。' } else { "已安装到 $at 并启动，以后登录时自动启动。右键点托盘图标可以打开设置。" } } elseif ($code -eq 1223) { '没有得到管理员确认，什么都没改。' } else { "失败（代码 $code）：$(([ComponentModel.Win32Exception]$code).Message)" })
if (!$Quiet) { $null = Read-Host '按回车关闭' }
exit $code
