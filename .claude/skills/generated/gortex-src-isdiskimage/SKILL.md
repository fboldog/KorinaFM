---
name: gortex-src-isdiskimage
description: "Work in the src · isDiskImage area — 9 symbols across 2 files (63% cohesion)"
---

# src · isDiskImage

9 symbols | 2 files | 63% cohesion

## When to Use

Use this skill when working on files in:
- `src/amigadisk.cpp`
- `src/fileops.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/amigadisk.cpp` | isDiskImage, readImage, hasDosType, open, uncompressedImage, ... |
| `src/fileops.cpp` | rename |

## Connected Communities

- **src +1 dirs · longAt** (2 cross-edges)
- **src · Pane** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-1")
explore(operation:"context", task:"understand src · isDiskImage", format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
