---
name: gortex-src-pane
description: "Work in the src · Pane area — 50 symbols across 8 files (77% cohesion)"
---

# src · Pane

50 symbols | 8 files | 77% cohesion

## When to Use

Use this skill when working on files in:
- `src/commandpalette.cpp`
- `src/dirview.cpp`
- `src/dirview.h`
- `src/mainwindow.cpp`
- `src/mainwindow.h`
- `src/pane.cpp`
- `src/pane.h`
- `src/viewerplugin.h`

## Key Files

| File | Symbols |
|------|---------|
| `src/commandpalette.cpp` | EntryDelegate, paint |
| `src/dirview.cpp` | moveCursorBy, contextMenuEvent, dragMoveEvent, dragEnterEvent, focusInEvent, ... |
| `src/dirview.h` | DirView, isActivePane |
| `src/mainwindow.cpp` | swapPanes, createFolder, toggleHiddenFiles |
| `src/mainwindow.h` | Pane |
| `src/pane.cpp` | isActive, stepInto, openItem, isUntrustedDesktopFile, selectUrlWhenListed, ... |
| `src/pane.h` | KDirModel, KUrlNavigator, KDirSortFilterProxyModel, Pane |
| `src/viewerplugin.h` | KFileItem |

## Entry Points

- `src/pane.cpp::Pane.Pane`
- `src/dirview.cpp::DirView.contextMenuEvent`
- `src/pane.cpp::Pane.handleDrop`
- `src/dirview.cpp::DirView.drawRow`
- `src/dirview.cpp::DirView.invertSelection`

## Connected Communities

- **src · setupActions** (12 cross-edges)
- **src · createFolder** (3 cross-edges)
- **src +1 dirs · partitions** (3 cross-edges)
- **src +1 dirs · normalized** (3 cross-edges)
- **src +1 dirs · mount** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-10")
explore(operation:"context", task:"understand src · Pane", format:"gcx")
relations(operation:"usages", target:{symbol:"src/pane.cpp::Pane.Pane"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
