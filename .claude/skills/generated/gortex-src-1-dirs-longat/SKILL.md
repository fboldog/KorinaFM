---
name: gortex-src-1-dirs-longat
description: "Work in the src +1 dirs · longAt area — 19 symbols across 3 files (89% cohesion)"
---

# src +1 dirs · longAt

19 symbols | 3 files | 89% cohesion

## When to Use

Use this skill when working on files in:
- `src/amigadisk.cpp`
- `src/amigadisk.h`
- `src/kioworker/libarchiveworker.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/amigadisk.cpp` | longAt, entries, timeOf, volumeTime, isValidBlock, ... |
| `src/amigadisk.h` | Type, Entry, AmigaDisk |
| `src/kioworker/libarchiveworker.cpp` | readDiskTree |

## Connected Communities

- **kioworker** (2 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-0")
explore(operation:"context", task:"understand src +1 dirs · longAt", format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
