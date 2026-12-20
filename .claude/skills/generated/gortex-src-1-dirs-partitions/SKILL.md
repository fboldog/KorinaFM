---
name: gortex-src-1-dirs-partitions
description: "Work in the src +1 dirs · partitions area — 26 symbols across 5 files (82% cohesion)"
---

# src +1 dirs · partitions

26 symbols | 5 files | 82% cohesion

## When to Use

Use this skill when working on files in:
- `src/amigardb.cpp`
- `src/amigardb.h`
- `src/archives.cpp`
- `tests/amigardbtest.cpp`
- `tests/amigardbwriter.h`

## Key Files

| File | Symbols |
|------|---------|
| `src/amigardb.cpp` | partitions, isForeignFloppy, dosTypeName, isMountableImage, uniqueName |
| `src/amigardb.h` | AmigaRdb, Partition |
| `src/archives.cpp` | containerTypes, kdeProtocolFor, protocolFor, browseProtocolFor, cannotBeArchive, ... |
| `tests/amigardbtest.cpp` | names, writeFile, partitions, foreignFloppy, repeatedNames, ... |
| `tests/amigardbwriter.h` | AmigaRdbWriter, corrupt |

## Entry Points

- `tests/amigardbtest.cpp::AmigaRdbTest.foreignFloppy`
- `tests/amigardbtest.cpp::AmigaRdbTest.partitions`
- `tests/amigardbtest.cpp::AmigaRdbTest.notADisk`

## Connected Communities

- **tests · write** (6 cross-edges)
- **src · readRdb** (5 cross-edges)
- **src · isDiskImage** (4 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-15")
explore(operation:"context", task:"understand src +1 dirs · partitions", format:"gcx")
relations(operation:"usages", target:{symbol:"tests/amigardbtest.cpp::AmigaRdbTest.foreignFloppy"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
