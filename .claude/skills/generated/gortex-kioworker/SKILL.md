---
name: gortex-kioworker
description: "Work in the kioworker area — 28 symbols across 1 files (90% cohesion)"
---

# kioworker

28 symbols | 1 files | 90% cohesion

## When to Use

Use this skill when working on files in:
- `src/kioworker/libarchiveworker.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/kioworker/libarchiveworker.cpp` | Node, load, udsEntry, charsetOptions, get, ... |

## Entry Points

- `src/kioworker/libarchiveworker.cpp::LibArchiveWorker.put`
- `src/kioworker/libarchiveworker.cpp::LibArchiveWorker.rename`
- `src/kioworker/libarchiveworker.cpp::LibArchiveWorker.listDir`
- `src/kioworker/libarchiveworker.cpp::LibArchiveWorker.readTree`

## Connected Communities

- **src +1 dirs · longAt** (3 cross-edges)
- **src +1 dirs · normalized** (2 cross-edges)
- **src +1 dirs · NewDiskDialog** (1 cross-edges)
- **src +1 dirs · mount** (1 cross-edges)
- **src +1 dirs · partitions** (1 cross-edges)
- **src · isDiskImage** (1 cross-edges)
- **tests · write** (1 cross-edges)
- **src · group** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-6")
explore(operation:"context", task:"understand kioworker", format:"gcx")
relations(operation:"usages", target:{symbol:"src/kioworker/libarchiveworker.cpp::LibArchiveWorker.put"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
