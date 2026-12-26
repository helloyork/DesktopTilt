![DesktopTilt: the desktop has stepped back, with the open windows beside it and the virtual desktops below](docs/overview.jpg)

# DesktopTilt

[简体中文](README.zh-CN.md)

Another Win+Tab for Windows. The whole desktop takes a step back and tilts aside, still live, and makes room for your open windows on the right and your virtual desktops below. Pick one, and the desktop comes forward again with it. Or have the windows themselves fly out of their places and line up in front of a desktop that steps back and blurs.

For 64-bit (x64) Windows 11, version 24H2 or later, and Windows 10, version 2004 or later (tried on 22H2). In English or Simplified Chinese: the language Windows is displayed in, or the one chosen in Settings. [Download](https://github.com/helloyork/DesktopTilt/releases/latest)

## Features

- **Live**: the desktop goes on moving while it stands back, and so do the window cards. It starts and ends exactly on what is on your screen.
- **Windows**: a click on a card switches to that window, minimized ones included. The cross on a card closes the window; the pin keeps it at the top of the column, on every virtual desktop, marked with a pin by its name.
- **Virtual desktops**: a click on one below switches to it while the overview stays open. The plus adds a desktop; the cross on one removes it, and its windows move to the desktop beside it.
- **Two layouts**: in the tilt layout the desktop turns aside and the windows are cards in a column. In the grid layout every window leaves its place on the desktop and they line up in front, as large as they fit, while the desktop steps straight back, blurred and dimmed; on the way back each one flies home. Win+Shift, pressed by themselves in the overview, changes between the two, and it opens in the one used last.
- **Windows of one app together**: they are stacked, with their number on the front one. In the tilt layout, point at a stack and it spreads out sideways, each card partly over the next; in the grid layout, click it and its windows line up by themselves in front of everything else, which goes out of focus. This can be turned off in Settings.
- **Number keys for pinned windows**: pinned windows keep their order, and the first ten show their key, 1 to 9 and 0. Press it in the overview, or straight after Win+Tab with Win still down.
- **Win+Tab as with Alt+Tab**: keep Win down, press Tab until the window you want is chosen, and let go.
- **Typing finds a window**: with the overview open, just start typing. The windows whose name holds what you type stay, and the rest step out of the column as the letters come. A name is taken by what it starts with, by the first letters of its words, by letters kept in order anywhere in it, and by the pinyin initials of a Chinese one, so "技术面" is found by "jsm" as well. Enter opens the best of them.
- What is typed reaches the find field through a keyboard hook, so it is the letters themselves that are read: an input method cannot open in the overview, and nothing is pasted. For a Chinese name, type its pinyin initials ("jsm" for 技术面) or its first letters.
- **Keyboard**: the arrow keys choose a window, Ctrl+Left and Ctrl+Right change desktops, Tab or Space switches, Esc or Win goes back. In the grid layout the arrow keys move among the windows. Every key can be changed.
- **Yours to adjust**: size, position, angle, spacing and timing of everything on the screen, with a preview button beside them. Changes save themselves and need no restart.

## Keys

| Key | What it does |
|---|---|
| Win+Tab, or Win+Shift+Q | Opens and closes the overview |
| Win kept down, then Tab or Shift+Tab | Chooses the next or previous window; letting go of Win switches to it |
| Up / Down, or Left / Right | Chooses the window before, after, above or below |
| Ctrl+Left / Ctrl+Right | Switches to the desktop on the left or right, in both layouts |
| 1 to 9, 0 | Switches to the pinned window with that number, with or without Win kept down |
| Letters, digits, and the common punctuation | Finds the windows whose name holds what is typed |
| Backspace | Takes back the last letter |
| Enter | Switches to the window that best answers what is typed |
| Space | Switches to the chosen window; in the grid layout, opens a stack |
| Tab | Switches to the chosen window, or goes back if none is chosen |
| Right mouse button, Esc, Win by itself, or a click on the desktop | Goes back; with something typed, Esc first takes it back |
| Win+Shift, by themselves | Changes between the tilt layout and the grid layout |
| Mouse wheel | Scrolls the windows when there are many; in the grid layout, through the rows that do not fit |

The single keys belong to DesktopTilt only while the overview is open, and while it is open a letter that no key of its own holds goes to the find field rather than to the window behind. To have Windows' own Task View back on Win+Tab, turn off **Open the overview with Win+Tab** in Settings.

## Install

Download `DesktopTilt-Setup-…-x64.exe` from [Releases](https://github.com/helloyork/DesktopTilt/releases/latest). Run it, select **Install**, answer **Yes** when Windows asks for administrator permission, then select **Start DesktopTilt**. It has no main window, only an icon in the notification area at the right of the taskbar: right-click it for **Settings** and **Exit**.

- The installer isn't signed yet, so Windows may say **Windows protected your PC**: select **More info**, then **Run anyway**. The administrator prompt shows an unknown publisher for the same reason. `SHA256SUMS.txt` in each release has the checksum of the installer.
- The files go to `%ProgramFiles%\DesktopTilt`; DesktopTilt appears in the Start menu and in Settings > Apps.
- Once installed, it starts at sign-in with administrator rights and without a prompt, so that Win+Tab also works while an app that runs as administrator is in front. To keep it from starting with Windows, turn off **Start at sign-in** in the installer.
- Update: run the installer of the new version and select **Update**. Your settings stay.
- Uninstall: in Settings > Apps. This also removes the settings.

## Good to know

- The overview is shown on the main display only.
- What is typed reaches the find field through a keyboard hook, so it is the letters themselves that are read. Windows asks nothing of a hook while an app that runs as administrator is in front, so the keys are left to that app until the overview is opened from a normal one.
- A game in exclusive full screen keeps Windows' own Win+Tab, because nothing can be shown over it.
- Screenshots and screen recordings by other programs don't show the overview. It hides itself from them, or it would see itself in the live picture.
- Windows has no public way to switch virtual desktops, or to add and remove them, so DesktopTilt uses an internal one. If an update of Windows changes it, only the current desktop is shown below until there is a new version; everything else goes on working.
- DesktopTilt doesn't use the network.

## Build

Needs the C++ build tools of Visual Studio 2022 or later, with the Windows SDK, and nothing else.

```
powershell -ExecutionPolicy Bypass -File build.ps1
```

This makes `bin\DesktopTilt.exe`, `bin\DesktopTiltSettings.exe` and the installer `bin\DesktopTiltSetup.exe` that contains both. How it works and how it is tested is in the [development notes](docs/development.md) (in Chinese); what changed in each version is in [CHANGELOG.md](CHANGELOG.md).

## License

[Mozilla Public License 2.0](LICENSE). The settings window and the installer are made with [Micula](https://github.com/Tianming-Wu/micula) (MIT).
