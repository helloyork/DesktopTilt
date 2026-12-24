# Records a tour of the program inside the VM: C:\r\video\*.mp4. Deploy with the shipped hotkeys
# of the special build (build.ps1 recording, Deploy -Keys -Recording) and put vdprobe.exe in C:\r.
cd C:\r
if (!((gc DesktopTilt.ini -raw) -match '(?m)^record_folder')) { 'FAIL: needs the special build: build.ps1 recording, Deploy -Keys -Recording'; exit 1 }
Remove-Item video -Recurse -ea 0; New-Item -ItemType Directory video | Out-Null
$ini = gc DesktopTilt.ini -raw -Encoding UTF8; ($ini -replace '(?m)^record_folder =[^\r\n#]*', 'record_folder = C:\r\video ') | Set-Content DesktopTilt.ini -Encoding UTF8
.\vdprobe.exe make 3 | Out-Null
.\vdprobe.exe go 2; Start-Sleep 1; Start-Process explorer.exe C:\Windows\Web; Start-Sleep 3
.\vdprobe.exe go 3; Start-Sleep 1; Start-Process msedge.exe '--no-first-run --new-window edge://version'; Start-Sleep 4
.\vdprobe.exe go 1; Start-Sleep 1; Start-Process explorer.exe C:\Users; Start-Sleep 2; Start-Process notepad.exe; Start-Sleep 3
$p = Start-Process .\DesktopTilt.exe -PassThru; $null = $p.Handle; Start-Sleep 2
.\vdprobe.exe keys
Start-Process .\DesktopTilt.exe --record -Wait; Start-Sleep 1
.\vdprobe.exe demo
Start-Process .\DesktopTilt.exe --record -Wait
for ($i = 0; $i -lt 40 -and !(gc DesktopTilt.log | sls 'recording finished'); $i++) { Start-Sleep -Milliseconds 500 }
"alive: $(!$p.HasExited)"; if ($p.HasExited) { "exit code $($p.ExitCode)" } else { Start-Process .\DesktopTilt.exe --quit; Start-Sleep 1 }
gc DesktopTilt.log; ls video | select Name,Length | ft -auto; $ini | Set-Content DesktopTilt.ini -Encoding UTF8
