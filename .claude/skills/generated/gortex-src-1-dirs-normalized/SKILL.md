---
name: gortex-src-1-dirs-normalized
description: "Work in the src +1 dirs · normalized area — 5 symbols across 2 files (63% cohesion)"
---

# src +1 dirs · normalized

5 symbols | 2 files | 63% cohesion

## When to Use

Use this skill when working on files in:
- `src/archives.cpp`
- `tests/detectiontest.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/archives.cpp` | normalized, isOwnProtocol, isArchiveRoot, archiveFileIn |
| `tests/detectiontest.cpp` | normalized |

## Entry Points

- `tests/detectiontest.cpp::DetectionTest.normalized`

## Connected Communities

- **tests · detect_data** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-20")
explore(operation:"context", task:"understand src +1 dirs · normalized", format:"gcx")
relations(operation:"usages", target:{symbol:"tests/detectiontest.cpp::DetectionTest.normalized"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
