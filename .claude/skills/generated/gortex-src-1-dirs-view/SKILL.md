---
name: gortex-src-1-dirs-view
description: "Work in the src +1 dirs · view area — 11 symbols across 6 files (55% cohesion)"
---

# src +1 dirs · view

11 symbols | 6 files | 55% cohesion

## When to Use

Use this skill when working on files in:
- `src/dirview.cpp`
- `src/fileops.cpp`
- `src/fileops.h`
- `src/viewer/viewerdialog.cpp`
- `src/viewer/viewerdialog.h`
- `src/viewer/viewerplugin.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/dirview.cpp` | DirView |
| `src/fileops.cpp` | edit |
| `src/fileops.h` | QWidget |
| `src/viewer/viewerdialog.cpp` | view, isImage, isText, ViewerDialog |
| `src/viewer/viewerdialog.h` | Document, ViewerDialog |
| `src/viewer/viewerplugin.cpp` | KorinaViewerPlugin, view |

## Entry Points

- `src/viewer/viewerdialog.cpp::ViewerDialog.ViewerDialog`
- `src/dirview.cpp::DirView.DirView`

## Connected Communities

- **src · ViewerLoader** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-11")
explore(operation:"context", task:"understand src +1 dirs · view", format:"gcx")
relations(operation:"usages", target:{symbol:"src/viewer/viewerdialog.cpp::ViewerDialog.ViewerDialog"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
