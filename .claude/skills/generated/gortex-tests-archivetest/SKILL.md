---
name: gortex-tests-archivetest
description: "Work in the tests · ArchiveTest area — 13 symbols across 1 files (74% cohesion)"
---

# tests · ArchiveTest

13 symbols | 1 files | 74% cohesion

## When to Use

Use this skill when working on files in:
- `tests/archivetest.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `tests/archivetest.cpp` | latin1Names, amigaDiskNames, amigaDisk_data, missingEntry, initTestCase, ... |

## Entry Points

- `tests/archivetest.cpp::ArchiveTest.initTestCase`
- `tests/archivetest.cpp::ArchiveTest.amigaDiskNames`
- `tests/archivetest.cpp::ArchiveTest.latin1Names`
- `tests/archivetest.cpp::ArchiveTest.lha`
- `tests/archivetest.cpp::ArchiveTest.amigaDisk`

## Connected Communities

- **src +1 dirs · mount** (4 cross-edges)
- **tests · write** (3 cross-edges)
- **tests · detect_data** (2 cross-edges)
- **tests · setLong** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-18")
explore(operation:"context", task:"understand tests · ArchiveTest", format:"gcx")
relations(operation:"usages", target:{symbol:"tests/archivetest.cpp::ArchiveTest.initTestCase"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
