---
name: gortex-tests-write
description: "Work in the tests · write area — 6 symbols across 1 files (72% cohesion)"
---

# tests · write

6 symbols | 1 files | 72% cohesion

## When to Use

Use this skill when working on files in:
- `tests/amigardbwriter.h`

## Key Files

| File | Symbols |
|------|---------|
| `tests/amigardbwriter.h` | checksum, write, putLe, put, Part, ... |

## How to Explore

```
analyze(operation:"communities", id:"community-16")
explore(operation:"context", task:"understand tests · write", format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
