---
name: gortex-tests-detect-data
description: "Work in the tests · detect_data area — 13 symbols across 3 files (86% cohesion)"
---

# tests · detect_data

13 symbols | 3 files | 86% cohesion

## When to Use

Use this skill when working on files in:
- `tests/amigadiskwriter.h`
- `tests/amigalha.h`
- `tests/detectiontest.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `tests/amigadiskwriter.h` | gzipped |
| `tests/amigalha.h` | amigaLha |
| `tests/detectiontest.cpp` | protocolOf, writeFile, initTestCase, lhaWithLatin1Names, detect, ... |

## Entry Points

- `tests/detectiontest.cpp::DetectionTest.detect_data`
- `tests/detectiontest.cpp::DetectionTest.detect`
- `tests/detectiontest.cpp::DetectionTest.initTestCase`
- `tests/detectiontest.cpp::DetectionTest.lhaWithAnyName`

## Connected Communities

- **tests · write** (4 cross-edges)
- **src +1 dirs · partitions** (2 cross-edges)
- **tests · setLong** (1 cross-edges)
- **src +1 dirs · normalized** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-19")
explore(operation:"context", task:"understand tests · detect_data", format:"gcx")
relations(operation:"usages", target:{symbol:"tests/detectiontest.cpp::DetectionTest.detect_data"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
