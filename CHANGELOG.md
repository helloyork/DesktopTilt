# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow [Semantic Versioning](https://semver.org/). Only changes people can notice are here; refactoring and tests are not.

## Unreleased

A find field, cards in the shape of their windows, a pinned window that is an ordinary card, and a lighter overview.

### Added

- A find field in the overview. Typing a letter keeps the windows whose name answers it and the rest step out of the column, which closes up around what is left; Enter opens the best of them, Backspace takes back a letter, and Esc takes them all back and leaves the overview open. A name answers by what it starts with, by the first letters of its words, by letters kept in order anywhere in it, and by the pinyin initials of a Chinese one, so 技术面 is found by "jsm" as well. Equally good answers are ordered by which window was used last. The field shows how many windows answer out of how many there are, and the desktop thumbnails below dim while something is typed.

### Changed

- The keys that choose are now the arrow keys: Up and Down choose a window, Left and Right choose a window in the grid layout and switch desktops in the tilt layout, and Ctrl+Left and Ctrl+Right switch desktops in both. W, A, S, D, Q and E are left free for typing, and a settings file that still has all six of them as they were gets the new keys when it is read. The settings that were W, A, S, D, Q and E keep their meaning for a file where they were changed, and any key can still be changed in Settings; a key set to a letter navigates and no longer types that letter.
- A card is made in the shape of the window it shows, so the picture fills it: no black bands down the sides of a window that is not as wide as the card, and nothing cut off either. The column is laid out by each card's own height, and a window that changes its shape gets a new card.
- A pinned window is an ordinary card at the top of the column, with a pin by its name, instead of a small card in a column of its own. It is still on every desktop, and the pin button on the card takes the mark off again.
- The name of a desktop stands above its thumbnail rather than under it, with room between the two, so it no longer runs into the find field at the bottom of the screen. The field itself sits a little lower.
- A window's picture is caught at the size the card draws it and shrunk on the graphics card in one pass, so a screen full of windows holds a third of the video memory it did and each frame copies a quarter as much. The swap chain keeps two buffers instead of three: same latency, one screen less memory held.
- The other desktops are drawn from pictures kept at half the screen, and given back when the overview closes; a still scene no longer redraws itself, since the overview's own frames come back from the desktop as changed pictures.
- The overview opens with the picture it kept from last time and takes the new one a frame later: key to first frame is 1.4 ms and key to the screen 4 ms, on a 2560x1600 screen at 240 Hz.

### Removed

- The settings `pin_x` and `pin_width`, and with them the separate pinned column.

### Fixed

- A window's picture is whole again in its card. The capture was asked for at a smaller size than the window, and Windows answers that by cutting the picture off at that corner rather than by shrinking the window into it, so every card showed the top left part of its window, larger than life, with the rest gone. The capture now always takes the window at its own size, and the smaller picture the card draws is made from the whole frame.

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
