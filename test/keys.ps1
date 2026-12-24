# Are the keys really settings? In the VM, after "Deploy -Keys". Puts the ini back.
cd C:\r
$ini = gc DesktopTilt.ini -raw -Encoding UTF8
function Try-Ini($what, [hashtable]$set, [scriptblock]$do) {
  "--- $what"; $t = $ini; foreach ($k in $set.Keys) { $t = $t -replace "(?m)^$k = ?[^#\r\n]*", "$k = $($set[$k]) " }; $t | Set-Content DesktopTilt.ini -Encoding UTF8
  Start-Process .\DesktopTilt.exe; Start-Sleep 2; & $do | sls -NotMatch connected; Start-Process .\DesktopTilt.exe --quit -Wait; Start-Sleep 1; gc DesktopTilt.log | sls 'hotkey|understood|taken'
}
try {
  Try-Ini 'Win+Tab left to Windows' @{ take_win_tab = '0' } { .\vdprobe.exe tab; .\vdprobe.exe tab; .\vdprobe.exe q; .\vdprobe.exe q }
  Try-Ini 'other keys: J K H L Enter, hold with Win+Down and Win+Up' @{ key_up = 'K'; key_down = 'J'; key_left = 'H'; key_right = 'L'; key_choose = 'Enter'; hold_next = 'Down'; hold_prev = 'Up'; layout_key = ''; key_leave = '' } { .\vdprobe.exe other }
  Try-Ini 'nonsense in one of them' @{ key_up = 'Foo+Bar' } { .\vdprobe.exe tab; .\vdprobe.exe tab }
} finally { $ini | Set-Content DesktopTilt.ini -Encoding UTF8 }
