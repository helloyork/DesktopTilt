# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow [Semantic Versioning](https://semver.org/). Only changes people can notice are here; refactoring and tests are not.

## 0.6.0 - 2026-12-31

### Added

- DesktopTilt can be installed on another internal drive, selected in the installer window. Selecting another drive during an update moves the program and its settings (#27).

### Fixed

- DesktopTilt can be installed on a PC where Task Scheduler refuses the task that starts it: turn off "Start at sign-in" in the installer. It then runs with standard user permissions and is started from the Start menu. An app that runs as administrator keeps Win+Tab for itself in that case; Win+Shift+Q works there, too (#11).
- The window of a Store app, such as Settings or Calculator, on another desktop is shown once in the picture of that desktop and in its list of windows. Until now it appeared a second time, in the top left corner, even while it was minimized.
- The mouse pointer in the overview is as large as everywhere else in Windows. It was larger at display scales such as 125% and 175%, and a change of its size or style in Windows Settings showed only after DesktopTilt was started again (#29).

## 0.5.0 - 2026-12-29

### Added

- Type to find a window, if you want the keyboard for that: "Keyboard" in Settings, Shortcuts, has two ways to use it. **Navigate** is as before and stays the default. With **Search**, what you type in the open overview goes into a field at the top of the screen and is looked for in the titles of the windows, also by the first letters of their words and by the pinyin initials of Chinese names (jdbb for 季度报表). The windows that have it stay and close up, each by itself also where they were stacked, and the best one is chosen: Enter switches to it, the arrow keys choose another one, Backspace takes a character back, Esc clears first and goes back after that. [ and ] change the desktop, and the digits go to pinned windows while Win is kept down (`keyboard`, #16).
- Hold Shift and right-click a window in the overview to open its menu: Minimize, Close window, Close all windows of a stack, and End task, which ends the app at once, as the same command on the taskbar does, also when it does not respond. End task is unavailable for File Explorer, Windows' own processes and Store apps. The right mouse button by itself goes back one step, as before (#22).
- A maximum frame rate for the animations, in Settings, Animation. The default, 0, follows the display's refresh rate.
- Alt+Tab can switch windows with live pictures, as an option: it is off, and Alt+Tab stays with Windows, until you turn on "Switch windows with Alt+Tab" in Settings, Shortcuts. It shows the windows of the current desktop on all displays, the one used last first. Letting go of Alt switches to the chosen window; Shift goes backwards, the arrow keys or the mouse choose, too, and Esc leaves everything as it was. Two more switches there take away its entrance animation, and the blurred and dimmed desktop behind it. Win+Tab is as before (#9).

### Changed

- In the tilt layout the cards have the shape of their windows and show all of them: nothing is cut off at the sides any more, and windows are larger to look at. A stack has the shape of the window in front. On a screen that is taller than it is wide, a window taller than 16:9 is shown whole in a card of that shape, so that it does not fill the column. The next card that does not fit shows, faded, at the end of the column, and the mouse wheel brings up the others (#18).
- In the tilt layout the overview takes less graphics memory: pictures of windows are kept only as large as their cards need them (#18).
- The menu of the tray icon has a new, dark design.
- Switching to another desktop in the overview is smoother. The desktop slides over as a picture, Windows switches while it does, and the live picture comes back a moment after the slide has ended (#26).
- Ctrl+Win+Left and Ctrl+Win+Right slide to the next desktop while the overview is open, as Q and E do. Until now the overview jumped there (#26).

### Fixed

- The tilt layout fits a screen that is taller than it is wide, such as a monitor on its side: the cards, the pinned windows and the desktops along the bottom stay inside it, and the desktop keeps its own room on the left. Stacks and the search field keep inside, too.
- A program that does not respond is listed once in the overview, not twice.
- On Windows 10, the animations no longer drop to about 30 frames per second when Windows limits the frame rate of the overview. The overview takes the keyboard focus while that lasts and returns it when it closes.
- No second mouse pointer appears in the desktop preview any more while a window or a file is dragged onto the overview from another display, or while the overview is opened in the middle of such a drag. It happened on PCs where Windows paints the pointer into the desktop picture (#17).
- The pictures of the other desktops at the bottom of the overview no longer turn black when the file of their wallpaper has been deleted or is just being written, as programs that change the wallpaper by themselves do. They keep the picture they had, or show the common wallpaper (#22).
- In virtual machines whose display driver ends most new captures of the screen at once, as seen with QEMU/KVM and a virtual display driver, Win+Tab opens the overview every time. Without a live picture of the desktop it opens on a still one and turns live as soon as a capture lasts; that capture is then kept while the overview is closed, so that the next opening is live at once. PCs on which captures work are not affected. `vm_standby` in the settings file turns this off, or on for every PC (#24).
- In the settings window, names, descriptions and the choices of drop-down lists are no longer cut off. A text that is too long goes on in the next line.
- The icons on the taskbar no longer jump when you switch to another desktop in the overview and turn back halfway (#26).
- On Windows 11, version 23H2, the desktop in the overview no longer turns black from the second time the overview is opened (#27).

## 0.4.0 - 2026-12-26

### Added

- The grid layout can arrange the windows by place instead of in rows: they spread out over the screen, each about where it is on the desktop, and none covers another. "Arrangement in the grid layout" in Settings, Appearance, changes between the two; rows are the default. Minimized windows have a row of their own at the bottom. With so many windows that they would become too small, they are in rows all the same (#13).
- Drag a window from the overview onto another desktop in the row below to move it there, in both layouts; you stay on the desktop you are on. Dropped on the plus, it gets a new desktop of its own. In the grid layout a closed stack moves as a whole; click it first to move one of its windows. Letting go anywhere else, Esc or the right mouse button puts the window back (#12).

### Changed

- With several displays the overview opens on the one with the mouse pointer, and lists the windows of that display, as Task View does. Pinned windows are listed on every display. "Show the overview on" in Settings, Advanced keeps it on the main display (#5).

### Fixed

- The overview is no longer too dark on displays where Windows manages colors by itself while HDR is off ("Automatically manage color for apps" in Settings, System, Display, Color profile). Turning HDR off on such a display made the overview dark, and turning it on again helped (#7).
- The taskbar no longer comes back in front of the overview after switching away from a desktop with a full-screen window (#6).
- The overview is no longer turned and out of place on a display that is set to portrait or upside down.
- The animations are no longer too fast on a display that refreshes more slowly than another one connected to the PC.
- Win+Tab, Tab goes to the window used before also when a window has opened behind the others, as that of a program that is slow to start while you go on in another window. Such a window counted as used when it opened, and not when you first went to it.
- When Windows does not accept the scheduled task, Setup shows the error code it gave, also when that is the unspecific 0x80004005, and tells that apart from a Task Scheduler service that cannot be reached (#11).

## 0.3.0 - 2026-12-25

### Added

- Windows of the same app are stacked, with their number on the front one. In the tilt layout a stack spreads out towards the middle of the screen when the mouse is on it or one of its windows is chosen with the keys; the cards lie partly over one another, the more the more there are. In the grid layout a click on a stack, or Space, lines its windows up on a level of their own while everything else goes out of focus; the right mouse button, Esc or a click beside them goes back to all windows. Win+Tab, Tab still goes through the windows one by one. "Group windows of the same app" in Settings turns this off.
- The first ten pinned windows have a key, 1 to 9 and 0, shown on their cards. It works while the overview is open, and with Win still kept down after Win+Tab. "Switch to pinned windows with the number keys" in Settings turns this off.
- The right mouse button goes back one step, anywhere in the overview, as Esc does.
- Windows 10, version 2004 or later: live window pictures, and virtual desktops that can be switched, added and removed, as on Windows 11. Windows keep the square corners they have there.

### Changed

- A and D choose the window on the left or right in the tilt layout, too: within a stack that is spread out, and between the column of windows and the pinned ones. They no longer change the desktop there: Q and E do, in both layouts. If you have set other keys for left and right, they stay, with the new meaning. If those were Q and E, they are A and D again.
- Only one window is highlighted at a time, by what you used last: the keys, or the mouse once it is moved onto a card. The keys go on from the window the mouse is on.
- In the grid layout a window has one thin line around it, not two, and its corners are clean.
- The title of a card makes way for the pin and the close button instead of being covered by them.

### Fixed

- Settings, Calculator and other store apps have their own icons, not the one for programs without any.

## 0.2.2 - 2026-12-24

### Fixed

- The mouse wheel scrolls the window list, and the rows of the grid layout, whatever Windows is set to do with the wheel. With "Scroll inactive windows when hovering over them" turned off in Settings (Bluetooth & devices, Mouse), Windows sends the wheel to the window that was active before the overview opened: the overview did not scroll, and that window did.

## 0.2.1 - 2026-12-24

### Fixed

- Graphics memory no longer grows every time the overview is opened. Windows keeps a buffer for each picture of a window that was ever taken, until the program that asked for it ends; with a dozen windows at 2560×1440 that was about 100 MB an opening, and after some dozens of openings other programs became slow to open their windows. The pictures of the windows are now taken by a helper process that is ended whenever the overview closes, which gives the memory back each time. Task Manager shows two DesktopTilt processes because of this.

## 0.2.0 - 2026-12-24

### Added

- A second layout, the grid. Every window leaves its place on the desktop and they line up in front, each as large as fits, with its icon and name above it; the desktop steps straight back behind them, blurred and dimmed, and keeps its icons. On the way back each window flies home. Pinned windows come first and show their pin; minimized ones rise into their place. With more windows than fit at a readable size, the rows scroll with the mouse wheel, and choosing a window with the keys brings its row into view. Win+Shift, pressed by themselves while the overview is open, changes between the tilt layout and the grid layout. It opens in the one used last, which can also be chosen in Settings, with the size, brightness and blur of the desktop behind, the brightness of the background around it, the spacing of the windows and their smallest height.
- In the grid layout W, A, S and D choose the window above, on the left, below and on the right. Q and E switch to the desktop on the left and right, in both layouts.
- While the overview is open, Win pressed by itself goes back, as Esc does. The Start menu stays closed.
- Virtual desktops can be added and removed in the overview: the plus after the last one adds a desktop, and the cross on a desktop removes it. Its windows move to the desktop on its left, or to the next one if it was the first. The last desktop has no cross.

### Changed

- With eight virtual desktops or more, their pictures are a little smaller, to make room for the plus.
- The desktop no longer has a light line around it in the overview.
- Up to 40 windows of a desktop are shown, instead of 24.

### Fixed

- The card of a minimized window said so in Chinese when the interface was in English.
- When the main display moves to another graphics adapter while the program runs (a laptop that changes adapters, a dock, another monitor made the main one), the overview opens again without the program being started anew.

## 0.1.0 - 2026-12-24

The first release; everything below is new.

### Overview

- Win+Tab, or Win+Shift+Q, opens it: the desktop steps back and tilts aside, live, with the open windows on the right and the virtual desktops below. The same key, Esc or a click on the desktop brings it back. Pressed again halfway, it turns round.
- A window card shows its window live. A click switches to it, and restores it first if it is minimized.
- The cross on a card asks the window to close. The card goes when the window has gone; if the window is still there after a while, for instance because it asks about unsaved work, the card gets an orange outline.
- The pin on a card moves it to a column of its own beside the desktop, where it stays on every virtual desktop until DesktopTilt exits.
- A click on a virtual desktop switches to it, and the overview stays open.
- Win kept down after Win+Tab: Tab and Shift+Tab choose a window, and letting go of Win switches to it.
- W and S choose a window, Space switches to it, A and D change desktops. Tab switches to the chosen window, or goes back if none is chosen.
- If DesktopTilt ever hangs while the overview is open, it ends itself within seconds, so the screen is never blocked for long.

### Settings

- A settings window, opened from the tray icon or the Start menu, for the keys, the looks, the animations and the rest. Changes save themselves and need no restart.
- Keys are changed by pressing the new ones. A key that is taken, or that would be pressed by accident while typing, is refused with the reason.
- English and Simplified Chinese, following Windows or chosen under About.
- Everything is also in `DesktopTilt.ini`, with a comment for each entry.

### Installer

- One file that installs, updates and uninstalls, with silent switches: `--silent`, and `--silent --uninstall`.
- DesktopTilt starts at sign-in with administrator rights and without a prompt, unless that is turned off in the installer.
