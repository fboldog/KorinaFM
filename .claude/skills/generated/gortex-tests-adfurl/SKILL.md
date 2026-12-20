---
name: gortex-tests-adfurl
description: "Work in the tests · adfUrl area — 4 symbols across 1 files (69% cohesion)"
---

# tests · adfUrl

4 symbols | 1 files | 69% cohesion

## When to Use

Use this skill when working on files in:
- `tests/archivetest.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `tests/archivetest.cpp` | amigaDiskWriting, amigaDiskLongNames, adfUrl, listNames |

## Entry Points

- `tests/archivetest.cpp::ArchiveTest.amigaDiskWriting`
- `tests/archivetest.cpp::ArchiveTest.amigaDiskLongNames`

## Connected Communities

- **src +1 dirs · longAt** (3 cross-edges)
- **src · isDiskImage** (2 cross-edges)
- **src +1 dirs · NewDiskDialog** (2 cross-edges)
- **tests · setLong** (1 cross-edges)
- **tests · ArchiveTest** (1 cross-edges)
- **tests · write** (1 cross-edges)
- **kioworker** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-17")
explore(operation:"context", task:"understand tests · adfUrl", format:"gcx")
relations(operation:"usages", target:{symbol:"tests/archivetest.cpp::ArchiveTest.amigaDiskWriting"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
