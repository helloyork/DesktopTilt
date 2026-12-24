# Which test leaves the VM painting the mouse into the desktop picture? ptrmode.ps1 <script>...
cd C:\r
function P($n) { Start-Process .\DesktopTilt.exe "--pointer C:\r\ptr.txt --ptrshots C:\r\ps --force" -Wait; "after ${n}: $((gc ptr.txt)[0])"; copy C:\r\ps\pointer.png "C:\r\ps_$n.png" -Force }
P 'start'
foreach ($t in $args) { $null = & "C:\r\$t.ps1"; P $t }
