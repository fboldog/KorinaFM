---
name: gortex-src-setupactions
description: "Work in the src · setupActions area — 59 symbols across 4 files (83% cohesion)"
---

# src · setupActions

59 symbols | 4 files | 83% cohesion

## When to Use

Use this skill when working on files in:
- `src/fileops.cpp`
- `src/mainwindow.cpp`
- `src/mainwindow.h`
- `src/pane.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/fileops.cpp` | showProperties, setWhenIdle, openTerminal, trashOrDelete |
| `src/mainwindow.cpp` | MainWindow, selectNone, restoreFocusAfterPopup, moveFiles, editLocation, ... |
| `src/mainwindow.h` | KFilePlacesModel, KToggleAction, QSplitter, MainWindow |
| `src/pane.cpp` | goBack, goHome, selectAll, stepIntoCurrent, editLocation, ... |

## Entry Points

- `src/mainwindow.cpp::MainWindow.MainWindow`
- `src/mainwindow.cpp::MainWindow.copyLocation`
- `src/mainwindow.cpp::MainWindow.showPlaces`
- `src/mainwindow.cpp::MainWindow.setupActions`
- `src/mainwindow.cpp::MainWindow.showContextMenu`

## Connected Communities

- **src · Pane** (10 cross-edges)
- **src · isDiskImage** (3 cross-edges)
- **src +1 dirs · mount** (2 cross-edges)
- **src +1 dirs · NewDiskDialog** (2 cross-edges)
- **src · CommandPalette** (2 cross-edges)
- **src · createFolder** (2 cross-edges)
- **src · group** (1 cross-edges)
- **src +1 dirs · view** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-7")
explore(operation:"context", task:"understand src · setupActions", format:"gcx")
relations(operation:"usages", target:{symbol:"src/mainwindow.cpp::MainWindow.MainWindow"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
