---
name: gortex-src-group
description: "Work in the src · group area — 11 symbols across 5 files (75% cohesion)"
---

# src · group

11 symbols | 5 files | 75% cohesion

## When to Use

Use this skill when working on files in:
- `src/amigasettings.cpp`
- `src/mainwindow.cpp`
- `src/pane.cpp`
- `src/pane.h`
- `src/settingsdialog.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/amigasettings.cpp` | group, setAmifuseSetting, setXdftoolSetting, writingAllowed, setWritingAllowed |
| `src/mainwindow.cpp` | saveSettings, readSettings |
| `src/pane.cpp` | saveState, restoreState |
| `src/pane.h` | KConfigGroup |
| `src/settingsdialog.cpp` | accept |

## Connected Communities

- **src · Pane** (4 cross-edges)
- **src +1 dirs · mount** (2 cross-edges)
- **src · setupActions** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-8")
explore(operation:"context", task:"understand src · group", format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
