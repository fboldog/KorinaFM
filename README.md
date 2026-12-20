# KorinaFM

Keyboard-driven, dual-pane file manager for KDE Plasma, built on KDE KIO.

![KorinaFM: home folder on the left, an Amiga floppy image browsed on the right](docs/screenshot.png)

## Features

### Panes and navigation
- Dual pane, fully usable without a mouse.
- Any KIO location works like a local folder: `sftp://`, `smb://`, `fish://`, `trash:/`, `remote:/`, `kdeconnect://`, etc.
- Path bar, Ctrl+L to type a path.
- Back / forward history, parent folder, home.
- Quick filter: type to filter the list, Esc clears it.
- Swap panes, or show the same folder in both.
- Open the item under the cursor in the left or right pane (Ctrl+← / Ctrl+→).
- Places list and bookmarks (Ctrl+B, Ctrl+D).
- Show or hide hidden files.
- Remembers folders, column widths and sort order between runs.

### File operations
- Standard file operations (copy, move, rename, new folder, delete, trash, undo).
- Progress in Plasma notifications, KIO conflict dialogs.
- Drag and drop.
- Context menu with Open With and service menus, etc.
- Open a terminal in the current folder.

### Viewer and editor
- F3 viewer (KTextEditor)
- F4 opens the file in an editor.

### Archives
- Browse archives like folders: zip, tar, 7z, ar, lha/lzh, rar, iso, cab, cpio, deb, rpm, xar.
- Archives are detected by content, not only by file name.
- Enter browses plain archives. Ctrl+↓ steps into documents built on zip (docx, odt, epub, jar).

### Amiga specific features
- Viewer (F3) supports AmigaOS `.info` icons: classic, GlowIcons and OS 4 PNG icons, with their tool types.
- Browse ADF / ADZ floppy images (DD and HD, OFS and FFS, DOS\0 to DOS\7), read natively.
- Write to floppy images (copy, delete, rename, new folder) through `xdftool` from amitools. Off by default.
- Create blank Amiga disk images.
- Open hard disk images (.hdf with RDB, Emu68 card images) and PFS / SFS disks through [AmiFUSE](https://github.com/reinauer/AmiFUSE). Partitions are mounted on demand and unmounted when no longer shown.
- Partition hardfiles without an RDB.
- CF / SD cards with an RDB, listed under "Amiga Disks".

### Keyboard and commands
- Command palette with fuzzy search over every action (Ctrl+Shift+P).
- Every shortcut can be changed in the shortcut editor.

## Keys

| Key | Action |
|-----|--------|
| Tab | Switch pane |
| Enter | Open folder or file |
| Ctrl+↓ | Step into archive, disk image or document |
| Ctrl+← / Ctrl+→ | Open item in left / right pane |
| Backspace | Parent folder |
| Alt+← / Alt+→ | Back / forward |
| Space / Insert | Select item |
| Ctrl+A | Select all |
| F2 | Rename |
| F3 / F4 | View / edit |
| F5 / F6 | Copy / move to other pane |
| F7 | New folder |
| F8 / Delete | Move to trash (Shift: delete) |
| Ctrl+L | Edit path |
| Ctrl+H | Hidden files |
| Ctrl+U | Swap panes |
| Ctrl+= | Same folder in other pane |
| Ctrl+B / Ctrl+D | Places / add place |
| Ctrl+R | Reload |
| Ctrl+Shift+P | Command palette |

## Build

Requirements: CMake, Extra CMake Modules, Qt 6.6+, KDE Frameworks 6.10+ (KIO, KXmlGui, KConfig, KI18n, KIconThemes, KCoreAddons, KJobWidgets, KWidgetsAddons, KTextEditor), libarchive.

Arch Linux:

```sh
pacman -S cmake ninja extra-cmake-modules qt6-base kio kxmlgui kconfig ki18n \
  kiconthemes kcoreaddons kjobwidgets kwidgetsaddons ktexteditor libarchive kio-extras
```

Build and run:

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/bin/korinafm
```

Install for the current user:

```sh
cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$HOME/.local
cmake --build build-release
cmake --install build-release
```

macOS: see `macos/build.sh`.

Tests:

```sh
ctest --test-dir build
```

### Optional tools
- [amitools](https://github.com/cnvogelg/amitools) (`xdftool`): write to Amiga floppy images.
- [AmiFUSE](https://github.com/reinauer/AmiFUSE): open Amiga hard disk images. Needs FUSE.

Set their paths in Settings → Configure KorinaFM.

## License

GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL (KDE's standard app license). See [LICENSES](LICENSES/).
