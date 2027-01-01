![DesktopTilt: the desktop has stepped back, with the open windows beside it, windows of one app in a stack, a pinned window with its number key, and the virtual desktops below](docs/overview.jpg)

# DesktopTilt

[简体中文](README.zh-CN.md)

Another Win+Tab for Windows. The whole desktop takes a step back and tilts aside, still live, and makes room for your open windows on the right and your virtual desktops below. Pick one, and the desktop comes forward again with it. Or have the windows themselves fly out of their places and line up in front of a desktop that steps back and blurs.

For 64-bit (x64) Windows 11, version 24H2 or later, and Windows 10, version 2004 or later (tried on 22H2). In English or Simplified Chinese: the language Windows is displayed in, or the one chosen in Settings. [Download](https://github.com/helloyork/DesktopTilt/releases/latest)

## Features

<table>
<tr>
<td width="50%" valign="top"><img src="docs/grid.jpg" alt="The grid layout: every window lined up in front of the blurred desktop"><br><b>Grid layout</b>, in rows: Win+Shift changes to it and back</td>
<td width="50%" valign="top"><img src="docs/grid-by-place.jpg" alt="The grid layout by place: the windows spread out over the screen, each about where it is on the desktop, none covering another"><br><b>Grid layout, by place</b>: each window stays about where it was, when chosen in Settings (here without stacks)</td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/stack.jpg" alt="A stack of three File Explorer windows, spread out sideways under the mouse pointer"><br><b>Windows of one app</b> are stacked and spread out under the mouse</td>
<td width="50%" valign="top"><img src="docs/drag.jpg" alt="A window dragged from the column at the right onto the third virtual desktop below"><br><b>Drag a window</b> onto a desktop to move it there</td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/search.jpg" alt="A search field at the top with &quot;file&quot; typed in it, and the three windows that were found"><br><b>Search</b>: type to find a window, when turned on in Settings</td>
<td width="50%" valign="top"><img src="docs/alt-tab.jpg" alt="Alt+Tab with live pictures of the windows, the third one chosen"><br><b>Alt+Tab</b> with live pictures, when turned on in Settings</td>
</tr>
</table>

- **Live**: the desktop goes on moving while it stands back, and so do the window cards. It starts and ends exactly on what is on your screen.
- **Windows**: a click on a card switches to that window, minimized ones included. In the tilt layout a card has the shape of its window and shows all of it. The cross on a card closes the window; the pin keeps it in a column of its own, on every virtual desktop.
- **Virtual desktops**: a click on one below switches to it while the overview stays open. The plus adds a desktop; the cross on one removes it, and its windows move to the desktop beside it. Drag a window onto a desktop to move it there, or onto the plus to give it a new one.
- **Two layouts**: in the tilt layout the desktop turns aside and the windows are cards in a column. In the grid layout every window leaves its place on the desktop and they line up in front, as large as they fit or, if you choose so in Settings, each about where it was, while the desktop steps straight back, blurred and dimmed; on the way back each one flies home. Win+Shift, pressed by themselves in the overview, changes between the two, and it opens in the one used last. Settings can have them spread out by place instead, each about where it is on the desktop.
- **Windows of one app together**: they are stacked, with their number on the front one. In the tilt layout, point at a stack and it spreads out sideways, each card partly over the next; in the grid layout, click it and its windows line up by themselves in front of everything else, which goes out of focus. This can be turned off in Settings.
- **Number keys for pinned windows**: pinned windows keep their order, and the first ten show their key, 1 to 9 and 0. Press it in the overview, or straight after Win+Tab with Win still down.
- **Win+Tab as with Alt+Tab**: keep Win down, press Tab until the window you want is chosen, and let go.
- **Alt+Tab, if you like**: turned on in Settings, Alt+Tab switches between the windows of the current desktop, on all displays and in the order they were last used, with live pictures. It is off at first, and Alt+Tab stays the one of Windows.
- **Keyboard**: W, A, S and D move among the windows, Q and E change desktops, Tab or Space switches, Esc or Win goes back. Every key can be changed. Or set it to search, and type to find a window.
- **Yours to adjust**: size, position, angle, spacing and timing of everything on the screen, and the maximum frame rate of the animations, with a preview button beside them. Changes save themselves and need no restart.

## Keys

| Key | What it does |
|---|---|
| Win+Tab, or Win+Shift+Q | Opens and closes the overview |
| Win kept down, then Tab or Shift+Tab | Chooses the next or previous window; letting go of Win switches to it |
| Alt+Tab, Alt+Shift+Tab (off at first) | Chooses the next or previous window, last used first; letting go of Alt switches to it. The arrow keys and the mouse choose, too, Space or Enter switches at once, Esc cancels |
| W / S | Chooses the window above or below; a stack counts as one |
| A / D | Chooses the window on the left or right; in the tilt layout, also within a stack that is spread out |
| Q / E | Switches to the desktop on the left or right, in both layouts |
| Ctrl + Win + ← / → | Switches to the desktop on the left or right, like Q / E; while the overview is closed, Windows does this itself |
| 1 to 9, 0 | Switches to the pinned window with that number, with or without Win kept down |
| Space | Switches to the chosen window; in the grid layout, opens a stack |
| Tab | Switches to the chosen window, or goes back if none is chosen |
| Right mouse button, Esc, or Win by itself | Goes back one step: from an open stack in the grid layout to all windows, otherwise to the desktop |
| Shift kept down, then the right mouse button on a window | Opens its menu: Minimize, Close window, Close all windows of a stack, End task |
| A click on the desktop | Goes back |
| A window dragged onto a desktop below, or onto the plus | Moves it to that desktop, or to a new one; Esc or the right mouse button while dragging puts it back |
| Win+Shift, by themselves | Changes between the tilt layout and the grid layout |
| Mouse wheel | Scrolls the windows when there are many; in the grid layout, through the rows that do not fit |

### Search

In **Settings**, **Shortcuts**, **Keyboard** can be changed from **Navigate** (as shipped, the table above) to **Search**. Then you type in the open overview to find a window, and a field at the top of the screen shows what you have typed. The single keys do this instead, and everything else stays as above:

| Key | What it does |
|---|---|
| Letters, digits, Space, signs | Type the name of a window, in capitals or not. The first letters of its words are enough, and for a Chinese name those of its pinyin: jdbb for 季度报表 |
| Arrow keys | Choose among the windows that were found, or among all of them while nothing is typed |
| Enter | Switches to the chosen window |
| Backspace | Takes the last character back |
| [ and ] | Switch to the desktop on the left or right; what was typed stays |
| Esc | Clears what was typed; once more goes back |
| Win kept down, then 1 to 9, 0 | Switches to the pinned window with that number |

Keys you have changed for **Navigate** are kept for when you change back.

The single keys belong to DesktopTilt only while the overview is open. To have Windows' own Task View back on Win+Tab, turn off **Open the overview with Win+Tab** in Settings. Alt+Tab is left to Windows unless you turn on **Switch windows with Alt+Tab** there; its entrance animation, and the blurred and dimmed desktop behind it, can be turned off separately.

## Install

Download `DesktopTilt-Setup-…-x64.exe` from [Releases](https://github.com/helloyork/DesktopTilt/releases/latest). Run it, select **Install**, answer **Yes** when Windows asks for administrator permission, then select **Start DesktopTilt**. It has no main window, only an icon in the notification area at the right of the taskbar: right-click it for **Settings** and **Exit**.

- The installer isn't signed yet, so Windows may say **Windows protected your PC**: select **More info**, then **Run anyway**. The administrator prompt shows an unknown publisher for the same reason. `SHA256SUMS.txt` in each release has the checksum of the installer.
- By default the files go to `%ProgramFiles%\DesktopTilt`. You can select another internal drive in the installer window; the files then go to `Program Files\DesktopTilt` on that drive. The drive can also be changed during an update; the program and its settings are moved. DesktopTilt appears in the Start menu and in Settings > Apps.
- Once installed, it starts at sign-in with administrator rights and without a prompt, so that Win+Tab also works while an app that runs as administrator is in front. To keep it from starting with Windows, turn off **Start at sign-in** in the installer.
- If the installer reports that the scheduled task could not be created, turn off **Start at sign-in** to install without it. DesktopTilt then runs with standard user permissions and is started from the Start menu; while an app that runs as administrator is in front, use Win+Shift+Q.
- Update: run the installer of the new version and select **Update**. Your settings stay.
- Uninstall: in Settings > Apps. This also removes the settings.

## Good to know

- With several displays the overview is on one of them: the one with the mouse pointer, or always the main one if you choose so in Settings. The other displays stay as they are, and change desktops without an animation.
- A game in exclusive full screen keeps Windows' own Win+Tab and Alt+Tab, because nothing can be shown over it.
- Screenshots and screen recordings by other programs don't show the overview. It hides itself from them, or it would see itself in the live picture.
- Windows has no public way to switch virtual desktops, to add and remove them, or to move windows between them, so DesktopTilt uses an internal one. If an update of Windows changes it, only the current desktop is shown below until there is a new version; everything else goes on working.
- DesktopTilt doesn't use the network.

## Build

Needs the C++ build tools of Visual Studio 2022 or later, with the Windows SDK, and nothing else.

```
powershell -ExecutionPolicy Bypass -File build.ps1
```

This makes `bin\DesktopTilt.exe`, `bin\DesktopTiltSettings.exe` and the installer `bin\DesktopTiltSetup.exe` that contains both. How it works and how it is tested is in the [development notes](docs/development.md) (in Chinese); what changed in each version is in [CHANGELOG.md](CHANGELOG.md).

## License

[Mozilla Public License 2.0](LICENSE). The settings window and the installer are made with [Micula](https://github.com/Tianming-Wu/micula) (MIT).
