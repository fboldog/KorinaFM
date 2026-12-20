---
name: gortex-src-1-dirs-mount
description: "Work in the src +1 dirs · mount area — 33 symbols across 7 files (84% cohesion)"
---

# src +1 dirs · mount

33 symbols | 7 files | 84% cohesion

## When to Use

Use this skill when working on files in:
- `src/amigamounts.cpp`
- `src/amigamounts.h`
- `src/amigasettings.cpp`
- `src/fileops.cpp`
- `src/mainwindow.cpp`
- `src/pane.cpp`
- `tests/amifusetest.cpp`

## Key Files

| File | Symbols |
|------|---------|
| `src/amigamounts.cpp` | runTool, unmount, mounts, mountOf, writeSource, ... |
| `src/amigamounts.h` | Mount |
| `src/amigasettings.cpp` | resolveAmifuse, amifuseSetting, amifuse |
| `src/fileops.cpp` | busy |
| `src/mainwindow.cpp` | unmountDisks, queryClose |
| `src/pane.cpp` | showsMount |
| `tests/amifusetest.cpp` | partitionsMatchRdbtool, initTestCase, url, listNames, run, ... |

## Entry Points

- `tests/amifusetest.cpp::AmifuseTest.mountWriteUnmount`
- `tests/amifusetest.cpp::AmifuseTest.initTestCase`
- `tests/amifusetest.cpp::AmifuseTest.unknownFileSystem`
- `tests/amifusetest.cpp::AmifuseTest.partitionsMatchRdbtool`

## Connected Communities

- **src · group** (3 cross-edges)
- **src · isDiskImage** (2 cross-edges)
- **tests · write** (2 cross-edges)
- **src · setupActions** (2 cross-edges)
- **src +1 dirs · NewDiskDialog** (1 cross-edges)
- **src +1 dirs · partitions** (1 cross-edges)

## How to Explore

```
analyze(operation:"communities", id:"community-2")
explore(operation:"context", task:"understand src +1 dirs · mount", format:"gcx")
relations(operation:"usages", target:{symbol:"tests/amifusetest.cpp::AmifuseTest.mountWriteUnmount"}, format:"gcx")
```

_`format: "gcx"` returns the [GCX1 compact wire format](../../docs/wire-format.md) — round-trippable, ~27% fewer tokens than JSON. Drop it for JSON output; agents using `@gortex/wire` or the Go `github.com/gortexhq/gcx-go` package decode either._
