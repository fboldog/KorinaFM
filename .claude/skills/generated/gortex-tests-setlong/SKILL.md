---
name: gortex-tests-setlong
description: "Work in the tests · setLong area — 12 symbols across 1 files (98% cohesion)"
---

# tests · setLong

12 symbols | 1 files | 98% cohesion

## When to Use

Use this skill when working on files in:
- `tests/amigadiskwriter.h`

## Key Files

| File | Symbols |
|------|---------|
| `tests/amigadiskwriter.h` | write, checksum, AmigaDiskWriter, addFile, setLong, ... |

## Entry Points

- `tests/amigadiskwriter.h::AmigaDiskWriter.addFile`

## How to Explore

```
analyze(operation:"communities", id:"community-14")
explore(operation:"context", task:"understand tests · setLong", format:"gcx")
relations(operation:"usages", target:{symbol:"tests/amigadiskwriter.h::AmigaDiskWriter.addFile"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
