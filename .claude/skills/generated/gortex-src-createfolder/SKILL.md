---
name: gortex-src-createfolder
description: "Work in the src · createFolder area — 6 symbols across 3 files (67% cohesion)"
---

# src · createFolder

6 symbols | 3 files | 67% cohesion

## When to Use

Use this skill when working on files in:
- `src/fileops.cpp`
- `src/fileops.h`
- `src/pane.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/fileops.cpp` | prepareJob, track, childUrl, createFolder |
| `src/fileops.h` | KJob |
| `src/pane.cpp` | trackDrop |

## How to Explore

```
analyze(operation:"communities", id:"community-5")
explore(operation:"context", task:"understand src · createFolder", format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
