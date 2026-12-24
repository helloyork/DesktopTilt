# Clicking cards with the real mouse, inside the VM. Needs DesktopTilt.exe, DesktopTilt.ini and
# vdprobe.exe in C:\r, 2560x1440.
# The second round runs the tester, and so its windows, as administrator while DesktopTilt is not:
#   1. PSG 'cd C:\r; Start-Process .\DesktopTilt.exe' -I     2. PSG 'C:\r\cards.ps1 -Admin'  (no -I: elevated)
param([switch]$Admin)
cd C:\r
if ($Admin) {
  Remove-Item cards-admin.txt -ea 0
  schtasks /create /f /tn vdcards /tr 'cmd /c C:\r\vdprobe.exe cards > C:\r\cards-admin.txt 2>&1' /sc once /st 00:00 /rl highest /it /ru lab 2>&1 | Out-Null
  schtasks /run /tn vdcards | Out-Null
  for ($i = 0; $i -lt 90 -and !((Test-Path cards-admin.txt) -and (gc cards-admin.txt | sls ' failed')); $i++) { Start-Sleep -Milliseconds 500 }
  gc cards-admin.txt; schtasks /delete /f /tn vdcards | Out-Null
} else {
  .\vdprobe.exe make 3; Start-Process .\DesktopTilt.exe; Start-Sleep 2
  .\vdprobe.exe cards; Start-Process .\DesktopTilt.exe --quit -Wait
}
gc DesktopTilt.log | sls 'front|failed|unavailable'; gps vdprobe -ea 0 | spps -force
