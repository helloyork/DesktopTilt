![DesktopTilt: the desktop has stepped back, with the open windows beside it and the virtual desktops below](docs/overview.jpg)

# DesktopTilt

[简体中文](README.zh-CN.md)

Another Win+Tab for Windows. The whole desktop takes a step back and tilts aside, still live, and makes room for your open windows on the right and your virtual desktops below. Pick one, and the desktop comes forward again with it.

For 64-bit (x64) Windows 11, version 24H2 or later. In English or Simplified Chinese: the language Windows is displayed in, or the one chosen in Settings. [Download](https://github.com/helloyork/DesktopTilt/releases/latest)

## Features

- **Live**: the desktop goes on moving while it stands back, and so do the window cards. It starts and ends exactly on what is on your screen.
- **Windows**: a click on a card switches to that window, minimized ones included. The cross on a card closes the window; the pin keeps it in a column of its own, on every virtual desktop.
- **Virtual desktops**: a click on one below switches to it while the overview stays open. The plus adds a desktop; the cross on one removes it, and its windows move to the desktop beside it.
- **Win+Tab as with Alt+Tab**: keep Win down, press Tab until the window you want is chosen, and let go.
- **Keyboard**: W and S choose a window, A and D change desktops, Tab or Space switches, Esc goes back. Every key can be changed.
- **Yours to adjust**: size, position, angle, spacing and timing of everything on the screen, with a preview button beside them. Changes save themselves and need no restart.

## Keys

| Key | What it does |
|---|---|
| Win+Tab, or Win+Shift+Q | Opens and closes the overview |
| Win kept down, then Tab or Shift+Tab | Chooses the next or previous window; letting go of Win switches to it |
| W / S | Chooses the previous or next window |
| Space | Switches to the chosen window |
| Tab | Switches to the chosen window, or goes back if none is chosen |
| A / D | Switches to the desktop on the left or right |
| Esc, or a click on the big picture | Goes back |
| Mouse wheel | Scrolls the windows when there are many |

The single keys belong to DesktopTilt only while the overview is open. To have Windows' own Task View back on Win+Tab, turn off **Open the overview with Win+Tab** in Settings.

## Install

Download `DesktopTilt-Setup-…-x64.exe` from [Releases](https://github.com/helloyork/DesktopTilt/releases/latest). Run it, select **Install**, answer **Yes** when Windows asks for administrator permission, then select **Start DesktopTilt**. It has no main window, only an icon in the notification area at the right of the taskbar: right-click it for **Settings** and **Exit**.

- The installer isn't signed yet, so Windows may say **Windows protected your PC**: select **More info**, then **Run anyway**. The administrator prompt shows an unknown publisher for the same reason. `SHA256SUMS.txt` in each release has the checksum of the installer.
- The files go to `%ProgramFiles%\DesktopTilt`; DesktopTilt appears in the Start menu and in Settings > Apps.
- Once installed, it starts at sign-in with administrator rights and without a prompt, so that Win+Tab also works while an app that runs as administrator is in front. To keep it from starting with Windows, turn off **Start at sign-in** in the installer.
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
