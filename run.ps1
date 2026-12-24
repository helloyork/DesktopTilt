# Runs the copy in app\ until Ctrl+C. The program itself lives in the tray and has no console, so
# Ctrl+C is turned into a normal "--quit" here.
$exe = "$PSScriptRoot\app\DesktopTilt.exe"
if (!(Test-Path $exe)) { Write-Host "找不到 $exe，先把 bin 里的 DesktopTilt.exe 和 DesktopTilt.ini 复制过去。"; exit 1 }
function Stop-Tilt($p) { $null = [Diagnostics.Process]::Start($exe, '--quit').WaitForExit(2000); if ($p -and !$p.WaitForExit(8000)) { $p.Kill() } }
$old = Get-Process DesktopTilt -ErrorAction SilentlyContinue
if ($old -and $old[0].Path -notlike "$PSScriptRoot\*") { Write-Host '已安装的 DesktopTilt 正在运行，同时只能开一个。先从托盘菜单退出它，再运行这个脚本。'; exit 1 }
if ($old) { Stop-Tilt $old[0] }   # only one can run
$p = [Diagnostics.Process]::Start($exe)
Write-Host 'DesktopTilt 已启动。Win+Tab（或 Win+Shift+Q）后退 / 返回，Ctrl+Alt+F9 开始 / 停止录制，Esc 返回，W / S 选窗口，Tab 切过去或返回，Shift 换小组件布局。在这里按 Ctrl+C 退出。'
try { while (!$p.HasExited) { Start-Sleep -Milliseconds 200 }; Write-Host "程序已退出（代码 $($p.ExitCode)）。" }
finally { if (!$p.HasExited) { Stop-Tilt $p } }
