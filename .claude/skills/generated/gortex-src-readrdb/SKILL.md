---
name: gortex-src-readrdb
description: "Work in the src · readRdb area — 7 symbols across 1 files (88% cohesion)"
---

# src · readRdb

7 symbols | 1 files | 88% cohesion

## When to Use

Use this skill when working on files in:
- `src/amigardb.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/amigardb.cpp` | be32, RawPartition, checksumOk, readAt, readRdbs, ... |

## How to Explore

```
analyze(operation:"communities", id:"community-3")
explore(operation:"context", task:"understand src · readRdb", format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
