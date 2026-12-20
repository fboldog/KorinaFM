---
name: gortex-src-commandpalette
description: "Work in the src · CommandPalette area — 12 symbols across 3 files (78% cohesion)"
---

# src · CommandPalette

12 symbols | 3 files | 78% cohesion

## When to Use

Use this skill when working on files in:
- `src/commandpalette.cpp`
- `src/commandpalette.h`
- `src/mainwindow.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/commandpalette.cpp` | refilter, popup, fitHeight, isWordStart, fuzzyScore, ... |
| `src/commandpalette.h` | CommandPalette, QListWidget, PaletteEntry |
| `src/mainwindow.cpp` | showCommandPalette |

## Entry Points

- `src/mainwindow.cpp::MainWindow.showCommandPalette`
- `src/commandpalette.cpp::CommandPalette.CommandPalette`

## Connected Communities

- **src · setupActions** (1 cross-edges)
- **src · Pane** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-4")
explore(operation:"context", task:"understand src · CommandPalette", format:"gcx")
relations(operation:"usages", target:{symbol:"src/mainwindow.cpp::MainWindow.showCommandPalette"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
