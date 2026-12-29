# The settings window, worked like a person would: UI Automation finds the controls, keys come from
# vdprobe-style input. In the VM, after "Deploy -Keys" and with DesktopTiltSettings.exe beside it.
cd C:\r; Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Drawing
# The program, not the helper it keeps for the pictures of the windows (capture.h), which has the same name.
function Tilt { @(gcim Win32_Process -Filter 'Name="DesktopTilt.exe"' | ? CommandLine -notmatch '--capture' | % { gps -Id $_.ProcessId -ea 0 }) }
Add-Type @'
using System; using System.Runtime.InteropServices; using System.Threading;
public static class N {
 [DllImport("user32")] static extern void keybd_event(byte v, byte s, uint f, UIntPtr e); [DllImport("user32", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t); [DllImport("user32")] public static extern bool IsWindowVisible(IntPtr h); [DllImport("user32")] public static extern IntPtr MonitorFromWindow(IntPtr h, uint f); [DllImport("user32")] public static extern IntPtr GetForegroundWindow(); [DllImport("user32")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
 [DllImport("user32")] static extern bool RegisterHotKey(IntPtr h, int i, uint m, uint v); [DllImport("user32")] static extern bool UnregisterHotKey(IntPtr h, int i); [DllImport("user32")] static extern bool SetProcessDPIAware();
 public static bool Free(uint m, uint v) { bool f = RegisterHotKey(IntPtr.Zero, 5, m, v); if (f) UnregisterHotKey(IntPtr.Zero, 5); return f; }
 public static void Keys(params byte[] k) { foreach (var b in k) { keybd_event(b, 0, (uint)(b == 0x5B ? 1 : 0), UIntPtr.Zero); Thread.Sleep(30); } for (int i = k.Length - 1; i >= 0; i--) { keybd_event(k[i], 0, (uint)(2 | (k[i] == 0x5B ? 1 : 0)), UIntPtr.Zero); Thread.Sleep(30); } }
 public struct R { public int l, t, r, b; } [DllImport("user32")] public static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32")] public static extern bool SetCursorPos(int x, int y);
 public static bool Up() { var h = FindWindow("DesktopTilt.overlay", null); return h != IntPtr.Zero && IsWindowVisible(h) && MonitorFromWindow(h, 0) != IntPtr.Zero; } public static IntPtr Win() { return FindWindow("DesktopTilt.settings", null); }
}
'@
$rec = (gc C:\r\DesktopTilt.ini -raw) -match '(?m)^record_fps'   # the special build; both pass
$script:bad = 0; $A = [Windows.Automation.AutomationElement]; $T = [Windows.Automation.TreeScope]
function Check($what, $ok, $more = '') { if ($ok) { "ok  : $what" } else { $script:bad++; "FAIL: $what $more" } }
function Ini($k) { if ((gc C:\r\DesktopTilt.ini -raw -Encoding UTF8) -match "(?m)^$k[ ]*=[ ]*([^#;\r\n]*?)[ ]*([#;].*)?\r?$") { $Matches[1] } else { '(none)' } }
function Open($page) { Start-Process .\DesktopTiltSettings.exe "--page $page"; for ($i = 0; $i -lt 50 -and [N]::Win() -eq [IntPtr]::Zero; $i++) { Start-Sleep -m 100 }; Start-Sleep -m 700; $script:w = $A::FromHandle([N]::Win()) }
function Close-It { $null = [N]::PostMessage([N]::Win(), 0x10, 0, 0); for ($i = 0; $i -lt 40 -and (gps DesktopTiltSettings -ea 0); $i++) { Start-Sleep -m 100 } }
function Item($name, $n = 0) { $all = @($w.FindAll($T::Descendants, (New-Object Windows.Automation.PropertyCondition($A::NameProperty, $name))) | ? { $_.Current.ControlType.ProgrammaticName -notmatch 'Text|Group' }); $all[$n] }
function Press($e) { $e.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke(); Start-Sleep -m 250 }
function Flip($e) { $e.GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern).Toggle() }
function Pick-One($e) { $e.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select(); Start-Sleep 1 }
function Slide($e, $v) { $e.GetCurrentPattern([Windows.Automation.RangeValuePattern]::Pattern).SetValue($v) }
function Names { @($w.FindAll($T::Descendants, [Windows.Automation.Condition]::TrueCondition) | % { $_.Current.Name } | ? { $_ }) }
function Pick($e, $down) { Press $e; Start-Sleep -m 300; for ($i = 0; $i -lt 3; $i++) { [N]::Keys(0x26) }; for ($i = 0; $i -lt $down; $i++) { [N]::Keys(0x28) }; [N]::Keys(0x0D); Start-Sleep 2 }   # opens the list, up to its top, down, Enter
# The tray menu is drawn by the program (tray_menu.h) and nothing can read its texts: these look whether it comes, take a picture of it, and work it with its keys.
function Tray-Window { $h = [N]::FindWindow('DesktopTilt.traymenu', [NullString]::Value); if ($h -ne [IntPtr]::Zero -and [N]::IsWindowVisible($h)) { $h } else { [IntPtr]::Zero } }
function Tray-Open { $null = [N]::SetCursorPos(700, 500); $null = [N]::PostMessage([N]::FindWindow('DesktopTilt.overlay', [NullString]::Value), 0x8002, [IntPtr]1, [IntPtr]0x205); Start-Sleep -m 900; Tray-Window }
function Tray-Key($h, $k) { $null = [N]::PostMessage($h, 0x100, [IntPtr]$k, [IntPtr]::Zero); Start-Sleep -m 400 }
function Tray-Menu($file) {   # its picture, without the shadow round it, as text; '' if it does not come or does not go with Esc
  $h = Tray-Open; if ($h -eq [IntPtr]::Zero) { return '' }; $r = New-Object N+R; $null = [N]::GetWindowRect($h, [ref]$r); $e = [int](($r.b - $r.t) / 5); $b = New-Object Drawing.Bitmap ($r.r - $r.l - 2 * $e), ($r.b - $r.t - 2 * $e)
  $g = [Drawing.Graphics]::FromImage($b); $g.CopyFromScreen($r.l + $e, $r.t + $e, 0, 0, $b.Size); $g.Dispose(); $m = New-Object IO.MemoryStream; $b.Save($m, [Drawing.Imaging.ImageFormat]::Png); [IO.File]::WriteAllBytes("C:\r\$file", $m.ToArray()); $b.Dispose()
  Tray-Key $h 0x1B; if ((Tray-Window) -ne [IntPtr]::Zero) { return '' }; [Convert]::ToBase64String($m.ToArray())
}
function Says($e) { $e.GetCurrentPattern([Windows.Automation.ValuePattern]::Pattern).Current.Value }
$first = gc DesktopTilt.ini -raw -Encoding UTF8; $keep = $first -replace '(?m)^language = auto', 'language = zh'; [IO.File]::WriteAllText('C:\r\DesktopTilt.ini', $keep)   # this Windows is English, the names below are not
try {
  Start-Process .\DesktopTiltSettings.exe '--check C:\r\check.txt' -Wait; gc check.txt -Encoding UTF8; Check 'tables, keys and file editing' ((gc check.txt -raw) -match '(?m)^0 failed')
  Start-Process .\DesktopTilt.exe; Start-Sleep 2; $id = (Tilt).Id
  if (!$rec) {   # what the released build must not do
    $films = @(ls "$env:USERPROFILE\Videos\DesktopTilt" -ea 0).Count; $c = (Start-Process .\DesktopTilt.exe --record -PassThru -Wait).ExitCode; $h = [N]::FindWindow('DesktopTilt.overlay', [NullString]::Value); foreach ($n in 11, 14, 15, 16) { $null = [N]::PostMessage($h, 0x8003, [IntPtr]$n, [IntPtr]::Zero) }; foreach ($m in 6, 7, 9) { $null = [N]::PostMessage($h, 0x8000 + $m, [IntPtr]1, [IntPtr]::Zero) }; Start-Sleep 2   # the numbers that meant recording, or mean it in the special build. Not 8: that is Alt+Tab now, and opens the view
    Check '--record and its messages do nothing' ($c -eq 2 -and (Tilt).Id -eq $id -and !([N]::Up()) -and !(gc DesktopTilt.log | sls record) -and @(ls "$env:USERPROFILE\Videos\DesktopTilt" -ea 0).Count -eq $films) "$c $((Tilt).Id) $id"
  }
  # ---- keys
  Open 0; $k = Item '打开或关闭概览'; Check 'shows the key' ((Says $k) -eq 'Win + Shift + Q') (Says $k)
  Press $k; [N]::Keys(0x11, 0x12, 0x47); Start-Sleep 1; Check 'a new key: saved' ((Ini hotkey) -eq 'Ctrl+Alt+G') (Ini hotkey); Check 'and works at once, the old one is free' ((![N]::Free(3, 0x47)) -and [N]::Free(12, 0x51))
  [N]::Keys(0x11, 0x12, 0x47); Start-Sleep 1; Check 'it opens the view' ([N]::Up()); [N]::Keys(0x1B); Start-Sleep 1
  Press $k; [N]::Keys(0x5B, 0x09); Start-Sleep -m 700; Check 'Win+Tab while waiting: neither view nor taken' (!([N]::Up()) -and (Ini hotkey) -eq 'Ctrl+Alt+G')
  Press $k; [N]::Keys(0x47); Start-Sleep -m 700; Check 'a bare letter is refused' ((Ini hotkey) -eq 'Ctrl+Alt+G') (Ini hotkey)
  Press $k; [N]::Keys(0x5B, 0x45); Start-Sleep 1; Check 'Win+E, taken by Windows, is refused' ((Ini hotkey) -eq 'Ctrl+Alt+G') (Ini hotkey)
  Press $k; [N]::Keys(0x1B); Start-Sleep -m 500; Check 'Esc cancels and the window stays' ((Ini hotkey) -eq 'Ctrl+Alt+G' -and (gps DesktopTiltSettings -ea 0))
  $u = Item '选择上一个窗口'; Press $u; [N]::Keys(0x53); Start-Sleep -m 700; Check 'a key in use is refused' ((Ini key_up) -eq 'W') (Ini key_up)
  Press $u; [N]::Keys(0x26); Start-Sleep -m 900; Check 'arrow up' ((Ini key_up) -eq 'Up') (Ini key_up)
  Check 'the widget layout is not offered' (!(Item '切换小组件布局') -and (Ini layout_key) -eq '(none)'); Press $u; [N]::Keys(0x10); Start-Sleep -m 700; Check 'a lone Shift is refused' ((Ini key_up) -eq 'Up') (Ini key_up)
  Press (Item '清除：备用快捷键'); Start-Sleep -m 900; Check 'a key not used' ((Ini hotkey_spare) -eq '') (Ini hotkey_spare)
  Flip (Item '使用 Win+Tab 打开概览'); Start-Sleep 1; Check 'Win+Tab off: saved' ((Ini take_win_tab) -eq '0'); [N]::Keys(0x5B, 0x09); Start-Sleep 1; Check 'and left to Windows' (!([N]::Up())); [N]::Keys(0x1B); Start-Sleep 1
  Check 'keys for Win kept down are greyed' (!(Item '选择下一个窗口' 1).Current.IsEnabled)
  Press (Item '清除：打开或关闭概览'); Start-Sleep -m 700; Check 'the last way in cannot be removed' ((Ini hotkey) -eq 'Ctrl+Alt+G') (Ini hotkey)
  Flip (Item '使用 Win+Tab 打开概览'); Start-Sleep 1; [N]::Keys(0x5B, 0x09); Start-Sleep 1; Check 'Win+Tab on again' ([N]::Up()); [N]::Keys(0x1B); Start-Sleep 1
  # ---- the two ways to use the keyboard: the keys chosen above stay as they are
  Pick-One (Item '搜索优先'); Check 'search: saved, the keys are kept' ((Ini keyboard) -eq 'search' -and (Ini key_up) -eq 'Up') "$(Ini keyboard) $(Ini key_up)"; Check 'and greyed, but not those of Win kept down' (!(Item '选择上一个窗口').Current.IsEnabled -and (Item '选择下一个窗口' 1).Current.IsEnabled)
  [N]::Keys(0x5B, 0x09); Start-Sleep 1; [N]::Keys(0x51); Start-Sleep -m 500; [N]::Keys(0x1B); Start-Sleep 1; Check 'Q is typed, Esc clears it' ([N]::Up()); [N]::Keys(0x1B); Start-Sleep 1; Check 'and goes back after that' (!([N]::Up()))
  Pick-One (Item '导航优先'); Check 'navigate again' ((Ini keyboard) -eq 'navigate' -and (Item '选择上一个窗口').Current.IsEnabled) (Ini keyboard); Pick-One (Item '搜索优先')   # the reset below takes it back
  # ---- written by somebody else meanwhile
  $new = (gc DesktopTilt.ini -raw -Encoding UTF8) -replace '(?m)^key_down = S', 'key_down = J'; [IO.File]::WriteAllText('C:\r\DesktopTilt.ini', $new); Start-Sleep 2; Check 'a change made in Notepad shows' ((Says (Item '选择下一个窗口')) -eq 'J')
  Press (Item '恢复默认设置'); Start-Sleep -m 500; Press (Item '恢复'); Start-Sleep 1; Check 'page back to the defaults' ("$(Ini hotkey) $(Ini hotkey_spare) $(Ini key_up) $(Ini key_down) $(Ini keyboard)" -eq 'Win+Shift+Q Ctrl+Alt+D W S navigate') "$(Ini hotkey) $(Ini hotkey_spare) $(Ini key_up) $(Ini key_down)"
  Close-It; Check 'closes' (!(gps DesktopTiltSettings -ea 0))
  # ---- looks: sizes that used to need a restart
  Open 1; Slide (Item '宽度') 600; Slide (Item '缩放比例') 0.5; Close-It; Check 'closing right after a change still saves it' ((Ini column_width) -eq '600' -and (Ini a_scale) -eq '0.5') "$(Ini column_width) $(Ini a_scale)"
  Open 1; Press (Item '预览'); Start-Sleep 2; Check 'the button opens the view' ([N]::Up()); 'SHOT'; Start-Sleep 5; [N]::Keys(0x1B); Start-Sleep 1; Check 'back to the settings window' ([N]::GetForegroundWindow() -eq [N]::Win())
  Start-Process .\DesktopTiltSettings.exe; Start-Sleep 1; Check 'only one window' (@(gps DesktopTiltSettings).Count -eq 1); Close-It
  Check 'the program was never restarted for this' ((Tilt).Id -eq $id)
  # ---- recording has no key until one is set
  if ($rec) { Open 3; $k = Item '开始或停止录制'; Check 'no recording key by default' ((Says $k) -eq '未设置' -and [N]::Free(3, 0x78)) (Says $k); Press $k; [N]::Keys(0x11, 0x12, 0x78); Start-Sleep 1; Check 'one can be set and is taken at once' ((Ini record_key) -eq 'Ctrl+Alt+F9' -and ![N]::Free(3, 0x78)) (Ini record_key); Press (Item '清除：开始或停止录制'); Start-Sleep 1; Check 'and cleared' ((Ini record_key) -eq '' -and [N]::Free(3, 0x78)) (Ini record_key); Close-It }
  # ---- the one that needs a restart
  Open (3 + $rec); Flip (Item '阻止第三方组件注入'); Start-Sleep 4; $n = @(Tilt); Check 'restarts itself for block_injected' ($n.Count -eq 1 -and $n[0].Id -ne $id); [N]::Keys(0x5B, 0x09); Start-Sleep 2; Check 'and works' ([N]::Up()); [N]::Keys(0x1B); Start-Sleep 1; Close-It
  Check 'no left-over file' (!(Test-Path DesktopTilt.ini.new)); $d = Compare-Object ($keep -split "`r?`n") ((gc DesktopTilt.ini -raw -Encoding UTF8) -split "`r?`n"); Check 'only the changed lines differ' (@($d | ? { $_.SideIndicator -eq '=>' }).Count -eq 3) ($d | Out-String)
  # ---- the other language, chosen in the window: both programs change where they stand
  $id = (Tilt).Id; $zh = Tray-Menu 'tray-zh.png'; Check 'the tray menu comes, and goes with Esc' ($zh -ne '')
  $h = Tray-Open; foreach ($i in 0..[int]$rec) { Tray-Key $h 0x28 }; Tray-Key $h 0x0D; for ($i = 0; $i -lt 50 -and [N]::Win() -eq [IntPtr]::Zero; $i++) { Start-Sleep -m 100 }; Start-Sleep -m 700; Check 'and opens the settings window' ([N]::Win() -ne [IntPtr]::Zero); Close-It
  Open (4 + $rec); $set = (gps DesktopTiltSettings).Id; Pick (Item '语言') 2; Check 'English: saved' ((Ini language) -eq 'en') (Ini language); $script:w = $A::FromHandle([N]::Win()); Check 'the window speaks it' ($w.Current.Name -eq 'DesktopTilt Settings' -and (Item 'Language')) $w.Current.Name
  $han = @(Names | ? { $_ -match '[\u4e00-\u9fff]' -and $_ -notmatch '^(简体中文|语言)$' }); Check 'nothing Chinese is left on the page' (!$han) ($han -join ' / '); Check 'no restart of either' ((Tilt).Id -eq $id -and (gps DesktopTiltSettings).Id -eq $set); $en = Tray-Menu 'tray-en.png'; Check 'the tray menu has changed with it' ($en -ne '' -and $en -ne $zh)
  Close-It; foreach ($p in 0..(4 + $rec)) { Open $p; $han = @(Names | ? { $_ -match '[\u4e00-\u9fff]' -and $_ -notmatch '^(简体中文|语言)$' }); Check "page $p is English" (!$han) ($han -join ' / '); if ($p -lt 4 + $rec) { Close-It } }
  $new = (gc DesktopTilt.ini -raw -Encoding UTF8) -replace '(?m)^language = en', 'language = zh'; [IO.File]::WriteAllText('C:\r\DesktopTilt.ini', $new); Start-Sleep 3; $script:w = $A::FromHandle([N]::Win()); Check 'changed in Notepad: back to Chinese' ($w.Current.Name -eq 'DesktopTilt 设置' -and (Item '语言')) $w.Current.Name
  Pick (Item '语言') 0; $script:w = $A::FromHandle([N]::Win()); Check 'as Windows: English here' ((Ini language) -eq 'auto' -and $w.Current.Name -eq 'DesktopTilt Settings') "$(Ini language) $($w.Current.Name)"; [N]::Keys(0x5B, 0x09); Start-Sleep 1; Check 'and the keys still work' ([N]::Up()); [N]::Keys(0x1B); Start-Sleep 1
} catch { $script:bad++; "FAIL: $_ $($_.InvocationInfo.ScriptLineNumber)" } finally { Close-It; Start-Process .\DesktopTilt.exe --quit -Wait; Start-Sleep 1; [IO.File]::WriteAllText('C:\r\DesktopTilt.ini', $first) }
"$script:bad failed"
