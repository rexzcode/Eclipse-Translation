---
title: Testing and debugging
nav_order: 4
---

# Testing and debugging

## Test programs

Both are small ARM Mac programs. Build them into the Mac root, then run them like any other program.

```sh
sh tests/arm/build.sh <mac root>
sh tests/arm/build_cxx.sh <zig folder> <mac root>
```

| Program | Checks |
| --- | --- |
| `/hello_arm` | 26: C functions, threads, `setjmp`, Objective-C, structs, blocks as methods, atomics and the clock |
| `/hello_cxx` | 19: the ARM C++ library, including errors thrown and caught in ARM code |

Each prints `ok` or `FAILED` per check, then a total. Build `cxx/build.sh` before the C++ test.

## Finding instructions the translator lacks

`tools/coverage.cpp` reads an ARM Mac program without running it and lists the instructions dynarmic cannot translate. Compile it with
the same include folders and libraries as `build_arm.sh`, then:

```sh
coverage.exe <program> <output file>
```

Not everything it lists matters. Programs often contain code for newer processors that they only use after checking for support.

## Reading a crash

- `instruction the translator does not know` is followed by the instruction's number and the ARM call list.
- `ARM code was active at` means Intel code crashed while ARM code was calling it. The last Intel call and ARM registers follow.
- `ROBLOX_ARM_TRACE=1` logs Objective-C messages and calls out of ARM code. It is very slow.
