# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow [Semantic Versioning](https://semver.org/). Only changes people can notice are here; refactoring and tests are not.

## Unreleased

### Added

- Virtual desktops can be added and removed in the overview: the plus after the last one adds a desktop, and the cross on a desktop removes it. Its windows move to the desktop on its left, or to the next one if it was the first. The last desktop has no cross.

### Changed

- With eight virtual desktops or more, their pictures are a little smaller, to make room for the plus.

### Fixed

- The card of a minimized window said so in Chinese when the interface was in English.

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
