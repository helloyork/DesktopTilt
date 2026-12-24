# Virtual desktop regression, inside the VM: three desktops with different windows on them.
# For pictures of the key moments add --deskshots <folder> (saving them stalls frames).
# Needs DesktopTilt.exe, DesktopTilt.ini and vdprobe.exe in C:\r.
cd C:\r
.\vdprobe.exe make 3
.\vdprobe.exe go 2; Start-Sleep -Milliseconds 700; Start-Process .\vdprobe.exe 'child G' -NoNewWindow; Start-Sleep 1
.\vdprobe.exe go 3; Start-Sleep -Milliseconds 700; Start-Process explorer.exe C:\Windows; Start-Sleep 3
.\vdprobe.exe go 1; Start-Sleep -Milliseconds 700; Start-Process .\vdprobe.exe 'child R' -NoNewWindow; Start-Sleep 1
Start-Process .\DesktopTilt.exe '--desks C:\r\desks.txt --force' -Wait; gc desks.txt; '--- log'; gc DesktopTilt.log
'--- interface unavailable'; Start-Process .\DesktopTilt.exe '--test-no-desks --desks C:\r\nodesks.txt --force' -Wait; gc nodesks.txt; gc DesktopTilt.log
'--- shell hangs during a switch'; Start-Process .\DesktopTilt.exe '--test-hang-desks --desks C:\r\hang.txt --force' -Wait; gc hang.txt
gps vdprobe -ea 0 | spps -force
