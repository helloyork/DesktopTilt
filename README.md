![DesktopTilt: the desktop has stepped back, with the open windows beside it and the virtual desktops below](docs/overview.jpg)

# DesktopTilt

> **Unofficial contribution preview.** This branch contains proposed changes to upstream DesktopTilt. Release links still refer to the original project, not these changes. No new binaries are published here.

[简体中文](README.zh-CN.md)

Another Win+Tab for Windows. The whole desktop takes a step back and tilts aside, still live, and makes room for your open windows on the right and your virtual desktops below. Pick one, and the desktop comes forward again with it. Or have the windows themselves fly out of their places and line up in front of a desktop that steps back and blurs.

For 64-bit (x64) Windows 11, version 24H2 or later, and Windows 10, version 2004 or later (tried on 22H2). In English or Simplified Chinese: the language Windows is displayed in, or the one chosen in Settings. [Download](https://github.com/helloyork/DesktopTilt/releases/latest)

## Features

- Optional Alt+Tab window picker: enable **Alt+Tab** in Settings. Press and hold Alt, cycle with Tab / Shift+Tab, and release Alt to switch. Esc cancels; hover selects a card; its × or middle click requests a normal close. Ctrl+Alt+Tab stays with Windows. Alt+Tab interception is off by default.

- **Live**: the desktop goes on moving while it stands back, and so do the window cards. It starts and ends exactly on what is on your screen.
- **Windows**: a click on a card switches to that window, minimized ones included. The cross on a card closes the window; the pin keeps it in a column of its own, on every virtual desktop.
- **Virtual desktops**: a click on one below switches to it while the overview stays open. The plus adds a desktop; the cross on one removes it, and its windows move to the desktop beside it.
- **Two layouts**: in the tilt layout the desktop turns aside and the windows are cards in a column. In the grid layout every window leaves its place on the desktop and they line up in front, as large as they fit, while the desktop steps straight back, blurred and dimmed; on the way back each one flies home. Win+Shift, pressed by themselves in the overview, changes between the two, and it opens in the one used last.
- **Windows of one app together**: they are stacked, with their number on the front one. In the tilt layout, point at a stack and it spreads out sideways, each card partly over the next; in the grid layout, click it and its windows line up by themselves in front of everything else, which goes out of focus. This can be turned off in Settings.
- **Number keys for pinned windows**: pinned windows keep their order, and the first ten show their key, 1 to 9 and 0. Press it in the overview, or straight after Win+Tab with Win still down.
- **Win+Tab as with Alt+Tab**: keep Win down, press Tab until the window you want is chosen, and let go.
- **Keyboard**: W, A, S and D move among the windows, Q and E change desktops, Tab or Space switches, Esc or Win goes back. Every key can be changed.
- **Yours to adjust**: size, position, angle, spacing and timing of everything on the screen, with a preview button beside them. Changes save themselves and need no restart.

## Keys

| Key | What it does |
|---|---|
| Win+Tab, or Win+Shift+Q | Opens and closes the overview |
| Win kept down, then Tab or Shift+Tab | Chooses the next or previous window; letting go of Win switches to it |
| W / S | Chooses the window above or below; a stack counts as one |
| A / D | Chooses the window on the left or right; in the tilt layout, also within a stack that is spread out |
| Q / E | Switches to the desktop on the left or right, in both layouts |
| 1 to 9, 0 | Switches to the pinned window with that number, with or without Win kept down |
| Space | Switches to the chosen window; in the grid layout, opens a stack |
| Tab | Switches to the chosen window, or goes back if none is chosen |
| Right mouse button, Esc, or Win by itself | Goes back one step: from an open stack in the grid layout to all windows, otherwise to the desktop |
| A click on the desktop | Goes back |
| Win+Shift, by themselves | Changes between the tilt layout and the grid layout |
| Mouse wheel | Scrolls the windows when there are many; in the grid layout, through the rows that do not fit |

The single keys belong to DesktopTilt only while the overview is open. To have Windows' own Task View back on Win+Tab, turn off **Open the overview with Win+Tab** in Settings.

## Install

Download `DesktopTilt-Setup-…-x64.exe` from [Releases](https://github.com/helloyork/DesktopTilt/releases/latest). Run it, select **Install**, answer **Yes** when Windows asks for administrator permission, then select **Start DesktopTilt**. It has no main window, only an icon in the notification area at the right of the taskbar: right-click it for **Settings** and **Exit**.

- The installer isn't signed yet, so Windows may say **Windows protected your PC**: select **More info**, then **Run anyway**. The administrator prompt shows an unknown publisher for the same reason. `SHA256SUMS.txt` in each release has the checksum of the installer.
- The files go to `%ProgramFiles%\DesktopTilt`; DesktopTilt appears in the Start menu and in Settings > Apps.
- The installer registers an on-demand task with the highest available privilege. Start at sign-in is **off by default** for a fresh install; an update preserves the existing choice. The portable program can be run as an ordinary user without installing a task.
- Update: run the installer of the new version and select **Update**. Your settings stay.
- Uninstall: in Settings > Apps. This also removes the settings.

## Good to know

- The overview is shown on the main display only.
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
