---
title: Testing and debugging
nav_order: 4
---

# Testing and debugging

## Test programs

They are small ARM Mac programs. Build them into the Mac root, then run them like any other program.

```sh
sh tests/arm/build.sh <mac root>
sh tests/arm/build_cxx.sh <zig folder> <mac root>
sh tests/arm/build_gl.sh <mac root>
sh tests/arm/build_bench.sh <mac root>
```

| Program | Checks |
| --- | --- |
| `/hello_arm` | 27: C functions, threads, locks, `setjmp`, Objective-C, structs, blocks as methods, atomics and the clock |
| `/hello_cxx` | 19: the ARM C++ library, including errors thrown and caught in ARM code |
| `/hello_gl` | 11: OpenGL functions with many arguments, and depth |
| `/bench` | none, it prints timings |

The first three print `ok` or `FAILED` per check, then a total. Build `cxx/build.sh` before the C++ test, and run `build.sh` before
`build_gl.sh`.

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

## Finding what is slow

`ROBLOX_ARM_STATS=1` writes to the log every 5 seconds: what the main thread was doing, which calls it made most, system calls, and how
many blocks something had to wait for. `slow frame` lines say what happened in each frame longer than 60 ms.

| Setting | Switches off |
| --- | --- |
| `ROBLOX_NO_TRANSLATE_AHEAD=1` | translating ahead |
| `ROBLOX_NO_FAR_DEPTH=1` | full depth precision |
| `ROBLOX_NO_ALLOCATOR_FIX=1` | the faster processor number in Apple's allocator |
