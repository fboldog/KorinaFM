---
name: gortex-src-1-dirs-newdiskdialog
description: "Work in the src +1 dirs · NewDiskDialog area — 25 symbols across 8 files (77% cohesion)"
---

# src +1 dirs · NewDiskDialog

25 symbols | 8 files | 77% cohesion

## When to Use

Use this skill when working on files in:
- `src/amigasettings.cpp`
- `src/commandpalette.h`
- `src/fileops.cpp`
- `src/newdiskdialog.cpp`
- `src/newdiskdialog.h`
- `src/settingsdialog.cpp`
- `src/settingsdialog.h`
- `tests/archivetest.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/amigasettings.cpp` | xdftoolSetting, isExecutableFile, xdftool, resolveTool, resolveXdftool |
| `src/commandpalette.h` | QLineEdit |
| `src/fileops.cpp` | copyOrMove, describe |
| `src/newdiskdialog.cpp` | create, NewDiskDialog, validate, writeGzipped |
| `src/newdiskdialog.h` | QLabel, QDialogButtonBox, QComboBox, NewDiskDialog |
| `src/settingsdialog.cpp` | SettingsDialog, setupField, checkTool |
| `src/settingsdialog.h` | SettingsDialog, ToolField, QCheckBox, QProcess, KUrlRequester |
| `tests/archivetest.cpp` | xdftoolPath |

## Entry Points

- `src/newdiskdialog.cpp::NewDiskDialog.NewDiskDialog`
- `tests/archivetest.cpp::ArchiveTest.xdftoolPath`
- `src/settingsdialog.cpp::SettingsDialog.SettingsDialog`
- `src/newdiskdialog.cpp::NewDiskDialog.create`
- `src/fileops.cpp::FileOps.copyOrMove`

## Connected Communities

- **src · group** (3 cross-edges)
- **src · createFolder** (1 cross-edges)
- **src · isDiskImage** (1 cross-edges)
- **src +1 dirs · mount** (1 cross-edges)
- **tests · write** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-9")
explore(operation:"context", task:"understand src +1 dirs · NewDiskDialog", format:"gcx")
relations(operation:"usages", target:{symbol:"src/newdiskdialog.cpp::NewDiskDialog.NewDiskDialog"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
