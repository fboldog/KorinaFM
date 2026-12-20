---
name: gortex-src-viewerloader
description: "Work in the src · ViewerLoader area — 11 symbols across 6 files (63% cohesion)"
---

# src · ViewerLoader

11 symbols | 6 files | 63% cohesion

## When to Use

Use this skill when working on files in:
- `src/main.cpp`
- `src/mainwindow.cpp`
- `src/mainwindow.h`
- `src/pane.h`
- `src/viewerloader.cpp`
- `src/viewerloader.h`

## Key Files

| File | Symbols |
|------|---------|
| `src/main.cpp` | main |
| `src/mainwindow.cpp` | viewFile |
| `src/mainwindow.h` | QTimer |
| `src/pane.h` | view |
| `src/viewerloader.cpp` | ViewerLoader, viewer, preload, instance |
| `src/viewerloader.h` | ViewerLoader, QThread, ViewerPlugin |

## Entry Points

- `src/main.cpp::main`
- `src/mainwindow.cpp::MainWindow.viewFile`

## Connected Communities

- **src · setupActions** (3 cross-edges)
- **src · Pane** (1 cross-edges)
- **src · isDiskImage** (1 cross-edges)
- **src +1 dirs · NewDiskDialog** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-12")
explore(operation:"context", task:"understand src · ViewerLoader", format:"gcx")
relations(operation:"usages", target:{symbol:"src/main.cpp::main"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
