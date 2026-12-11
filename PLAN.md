# KorinaFM — Plan

A simple, keyboard-driven, dual-pane file manager for KDE Plasma, built on KDE KIO.
Inspired by the simplicity of the macOS app Marta.

## Goals

- Two panes, fully usable without a mouse.
- Every location KIO supports works the same as a local folder (`sftp://`, `smb://`,
  `fish://`, `trash:/`, `remote:/`, `kdeconnect://`, `tar:/`, `zip:/`, …).
- Fits into Plasma: Breeze theming, icons, configurable shortcuts, Plasma job notifications.
- Small and predictable: few features, each one done well.

## Non-goals (for now)

- Tabs, split views beyond two panes, plugin system, built-in terminal.
- Touch or mobile layouts.

## Technology

- **Language:** C++20
- **UI:** Qt 6 with QtWidgets (not QML/Kirigami). Dense list views with precise keyboard
  focus are easier to get right and fast with large directories.
- **Build:** CMake with Extra CMake Modules (ECM)
- **KDE Frameworks 6:**
  - `KIO`: `KDirLister`, `KDirModel`, `KDirSortFilterProxyModel`, `KFileItem`,
    `KIO::copy/move/del/mkdir`, `KIO::OpenUrlJob`, `KUrlNavigator`, `KFileItemActions`
  - `KCoreAddons`, `KConfig` (settings), `KXmlGui` (`KActionCollection`, shortcut editor)
  - `KI18n`, `KIconThemes`, `KJobWidgets` / `KUiServerJobTracker` (progress in Plasma)
- **Later, optional:** `KTextEditor` (F3 view / F4 edit), `KParts` (previews)

### Why C++

KIO is a C++ API. Python has no maintained KF6 bindings, and Rust (cxx-qt) has no KIO
bindings, so either one would still need a C++ shim. Writing it in C++ keeps full KIO
integration with no glue layer.

## Architecture (initial)

```
src/
  main.cpp              KAboutData, QApplication, MainWindow
  mainwindow.{h,cpp}    KXmlGuiWindow; owns two panes, actions, active-pane tracking
  pane.{h,cpp}          One side: KUrlNavigator + QTreeView + filter line
  dirview.{h,cpp}       QTreeView subclass: keyboard handling, selection model
  commandpalette.{h,cpp} Fuzzy-search popup over every QAction in KActionCollection
  fileops.{h,cpp}       Copy / move / delete / mkdir / rename wrappers over KIO jobs
  settings.kcfg         KConfigXT settings (hidden files, sort, last paths, bookmarks)
korinafmui.rc           XmlGui menus / toolbar
```

- Each `Pane` has its own `KDirModel` (via `KDirLister`) behind a `KDirSortFilterProxyModel`.
- `MainWindow` tracks the active and inactive pane. File operations default to
  "selection in the active pane → URL of the inactive pane".
- Every action is a `QAction` in the `KActionCollection`, so it can be rebound and shows up
  in the command palette automatically.

## Keyboard map (v1 defaults)

| Key            | Action                                   |
|----------------|------------------------------------------|
| Tab            | Switch active pane                       |
| ↑ / ↓, PgUp/Dn, Home/End | Move cursor                    |
| Enter          | Open folder / open file with default app |
| Ctrl+↓         | Step into an archive, disk image or document (docx…) |
| Ctrl+← / Ctrl+→ | Open the folder, archive or disk under the cursor in the left / right pane |
| Backspace      | Go to parent folder                      |
| Alt+← / Alt+→  | Back / forward history                   |
| Space / Insert | Toggle selection of the current item     |
| Ctrl+A         | Select all                               |
| Type letters   | Quick filter (Esc clears)                |
| F2             | Rename                                   |
| F5             | Copy to other pane                       |
| F6             | Move to other pane                       |
| F7             | New folder                               |
| F8 / Delete    | Move to trash (Shift: delete permanently)|
| Ctrl+L         | Edit path (KUrlNavigator)                |
| Ctrl+H         | Toggle hidden files                      |
| Ctrl+U         | Swap panes                               |
| Ctrl+=         | Make the other pane show the same folder |
| Ctrl+Shift+P   | Command palette                          |
| Ctrl+D         | Bookmark the current folder              |
| Ctrl+B         | Bookmarks / favorites list               |
| Ctrl+R         | Reload                                   |

(Final defaults may change. All of them can be rebound in the shortcut editor.)

## Status (2026-12-07)

Milestones 1–6 are implemented, plus most of 7 (context menu with Open With and service
menus, F3 viewer, F4 edit, drag and drop, archive browsing). Settings use plain `KConfig`
groups instead of KConfigXT. Not yet done: KParts previews.

**Archives:** Enter on an archive browses it like a folder; Backspace/Left at its root goes
back out with the cursor on the archive. Detection (`src/archives.cpp`): zip, tar, 7z and ar
go to KDE's own `archive` KIO worker. Anything else is recognised by letting libarchive
read the first bytes of the file, so an LHA archive is found whatever its name or registered
type (Amiberry claims `*.lha` as "WHDLoad Amiga Package"). Those are listed by our own
read-only `libarchive:/` worker in `src/kioworker/` (lha/lzh, rar, iso, cab, cpio, deb, rpm,
xar, tar with any compression). LHA entry names are read as Latin-1 (Amiga), except in
`.lzh` files, which keep libarchive's Shift-JIS default; if a read fails, the other charset is
tried. As in Total Commander, Enter only browses plain archives: documents that are zips
inside (odt, docx, epub, jar) and Amiga disk images open in their application, and Ctrl+↓
(Go → Step Into, `Archives::browseProtocolFor`) browses them instead. Shift+Enter always
opens in the application. A file path typed in the path bar is browsed if it can be;
another file is shown in its folder with the cursor on it. Tests: `tests/archivetest.cpp` (listing
and reading through KIO) and `tests/detectiontest.cpp`; run with `ctest --test-dir build`.
**Amiga disks:** floppy images (.adf, gzip-compressed .adz, DD and HD) with an AmigaDOS
file system, DOS\0 to DOS\7 (OFS, FFS, international, dir cache, AmigaOS 3.2 long names),
open as `adf:/` URLs with Ctrl+↓ (Enter starts the emulator). They are recognised by content and read natively by
`src/amigadisk.cpp` in the same worker; names match case-insensitively as on the Amiga, and
dates are local time as the Amiga keeps them. Disks without a file system (trackloader games
and demos) can't be stepped into.
Changing disks (copy in, delete, rename, new folder) and File → New Amiga Disk Image use
`xdftool` from amitools, which the user installs (system-wide or in a Python venv) and can
point to in Settings → Configure KorinaFM (`src/amigasettings.cpp`). Writing is off until
the user turns it on there, as it changes images in place. Writes to one image are
serialised with a lock file; KIO falls back to copy + delete for moves between disks.

**Amiga hard disks:** hard disk images (.hdf with an RDB, Emu68 card images whose MBR holds
RDBs in 0x76 partitions) and floppies with other file systems (PFS, SFS) are opened with
AmiFUSE (https://github.com/reinauer/AmiFUSE), which runs the real Amiga file system
handlers under emulation; the user installs it (`pip install amifuse` in a venv, or a
source checkout with its `.venv`) and points to it in Settings → Configure KorinaFM.
Enter opens such an image in its program (an emulator); Ctrl+↓ lists its partitions
(`amifuse:/path/disk.hdf`, read natively by `src/amigardb.cpp` and named as AmiFUSE names
them: `DH0`, a repeated one `DH0.1`). Entering a partition mounts it under
`$XDG_RUNTIME_DIR/korinafm/amifuse/` (`src/amigamounts.cpp`, done by the worker, which
redirects there), so its files are plain local files for every operation and program.
Backspace at the top of a partition goes back to the partition list. A partition is
unmounted about 2 s after neither pane shows it, unless a file operation is running, and
on quit; one still in use stays mounted and is reused. Writing follows "Allow changes to
disk images" (`amifuse mount --write`). Deleting there skips the trash, which would land on
the Amiga disk itself. A pane inside a partition is saved as its `amifuse:/` place, so the
next start mounts it again. Needs FUSE (fuse2 for AmiFUSE's fusepy, fuse3's fusermount).
Not yet: archives inside archives (an .adf inside a .zip), physical drives (CF/SD cards), DMS.

**Startup:** the F3 viewer is a plugin (`src/viewer/`, loaded by `src/viewerloader.cpp`), so
KTextEditor and the ~20 libraries behind it (QML, spell checking, text-to-speech with an
audio stack) are not loaded at startup. A background thread loads them 500 ms after the
window is shown; the first F3 then only waits for KTextEditor's one-time setup (~50 ms).

Extra keys beyond the table below: Left / Right go up / enter a folder, Shift+Enter opens
a folder or archive in its default app, Shift+arrows mark while moving, Ctrl+Z undoes the
last file operation, Ctrl+Shift+C copies the location of the selected items.

Dev aids (in `main.cpp`): `KORINAFM_KEYS="Down,Space,Tab"` sends key presses (`Wait`
pauses a second, e.g. for a mount) and `KORINAFM_GRAB=/tmp/shot.png` saves a picture of the
window and quits. Run them with `XDG_CONFIG_HOME`, `XDG_STATE_HOME` and `XDG_DATA_HOME`
pointing at a scratch folder, or they change your own settings and saved state.
`KORINAFM_AMIFUSE` and `KORINAFM_MOUNT_DIR` set AmiFUSE and the mount folder for tests.

## Milestones

1. **Skeleton.** CMake/ECM project, `MainWindow` with two panes listing local folders,
   Tab switches panes, Enter/Backspace navigate.
2. **KIO navigation.** `KUrlNavigator` path bar, remote URLs, history, open files via
   `OpenUrlJob`, hidden files toggle, sorting.
3. **File operations.** Copy, move, trash/delete, mkdir, rename through KIO jobs with Plasma
   progress, and conflict dialogs from KIO.
4. **Keyboard polish.** Selection model (Space/Insert), quick filter, swap and sync panes,
   restore focus and cursor after operations.
5. **Command palette.** Fuzzy search over all actions, showing their shortcuts.
6. **Persistence.** Last paths, column widths, sort order, bookmarks (KConfig).
7. **Extras.** Context menu with "Open With" and service menus (`KFileItemActions`),
   F3/F4 viewer and editor, drag and drop, archive browsing.

## Build (target)

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/bin/korinafm
```

Install for the current user (no root; `~/.local/bin` must be on PATH). The program finds
its plugins next to itself, and the menu entry lets the desktop portal recognise the app:

```sh
cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$HOME/.local
cmake --build build-release
cmake --install build-release
```

Arch packages: `extra-cmake-modules qt6-base kio kxmlgui kconfig ki18n kiconthemes kcoreaddons`.
