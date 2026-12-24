# Elevated, in the VM (PSG without -I): runs "vdprobe <args>" as administrator on the user's desktop.
param([string]$What, [int]$Wait = 30)
Remove-Item C:\r\adm.txt -ea 0
schtasks /create /f /tn vdadm /tr "cmd /c C:\r\vdprobe.exe $What > C:\r\adm.tmp 2>&1 & move /y C:\r\adm.tmp C:\r\adm.txt" /sc once /st 00:00 /rl highest /it /ru lab 2>&1 | Out-Null
schtasks /run /tn vdadm | Out-Null
for ($i = 0; $i -lt $Wait * 4 -and !(Test-Path C:\r\adm.txt); $i++) { Start-Sleep -Milliseconds 250 }
gc C:\r\adm.txt; schtasks /delete /f /tn vdadm | Out-Null
