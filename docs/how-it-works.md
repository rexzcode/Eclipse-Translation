---
title: How it works
nav_order: 2
---

# How it works

## The idea

Translated code is slower than native code, so the less there is to translate, the better. Apple's libraries come in Intel versions,
so only the program itself is translated, by [dynarmic](https://github.com/azahar-emu/dynarmic), and everything else runs natively.

| Code | How it runs |
| --- | --- |
| The program (ARM64) | translated to x86-64 while it runs |
| ARM C++ library, `libarm++.dylib` | translated, like the program |
| Apple's libraries and loader (Intel) | natively |
| Mac system calls | answered by mac-roblox-windows |

ARM and Intel code share the same memory at the same addresses, so pointers need no conversion.

## Loading an ARM program

Apple's Intel loader refuses ARM files. `arm_relabel` changes the processor type in the header to Intel, in memory only. The loader then
links the program as usual. ARM code ranges are recorded with `arm_add_code` and are never made executable.

## Intel code calls ARM code

1. Intel code jumps to an ARM address, for a callback, a block or an Objective-C method.
2. The page is not executable, so Windows raises an access violation.
3. `arm_handle_fault` recognises the address and sends the thread to `arm_entry` (`src/arm/arm_switch.S`).
4. `arm_entry` saves the arguments and calls `ArmThread::run`, which runs the translated code.
5. When the ARM function returns, the result goes back to the Intel caller.

## ARM code calls Intel code

When the translator is asked for an instruction outside the ARM ranges, the bridge gives it a made-up `svc` instruction. The
bridge then calls the Intel function at that address, without leaving the translator.

## Converting arguments

The two processors pass arguments differently. ARM has eight integer argument registers and Intel has six. Large structs, small
structs of floats and functions like `printf` also follow different rules.

- **Plain calls** copy registers directly and need no type information.
- **Objective-C methods and blocks** carry a text description of their types. `src/arm/abi.h` reads it and places each argument.
- **Known special functions** are listed in `arm_start`. Examples are `printf`, `dlsym`, `setjmp` and functions that take a
  `CGRect`.

A C function that takes or returns structs and is not on that list may get the wrong arguments. That is the first thing to suspect when a new
program misbehaves.

ARM Macs also pack small arguments on the stack, where Intel gives each 8 bytes. That only matters for functions with more than eight
arguments, such as `glBlitFramebuffer`. Those are on the list too.

## Why there is an ARM C++ library

`std::string` has a different layout on ARM and Intel Macs. An ARM program cannot use Apple's Intel C++ library, so `cxx/build.sh`
builds LLVM's libc++, libc++abi and libunwind for ARM. The library name is swapped in memory when a program is loaded.

A few error types would still be shared with Apple's libraries by name. `keep_types_private` renames them to prevent that.

## Blocks as methods

`imp_implementationWithBlock` needs Apple's `libobjc-trampolines.dylib`, which is not part of the shared library cache.
`src/mac/objc_trampolines.S` is a replacement. ARM compilers also leave out a mark that Intel code needs on blocks returning large structs,
so the bridge adds it.

## Translated code

All threads share one copy of the translated code. It is only ever added to, so threads can find finished blocks without a lock.

The blocks a program needed are listed in `translated-<program id>.bin` in the data folder. The next start translates them on spare
processors, so starting does not wait for them. A new version of the program starts a new list.

## Depth

Roblox stores depth from 1 (near) to 0 (far) in 32-bit floats. Apple's OpenGL squeezes that into 0.5 to 1, and distant surfaces flicker.
`far_depth.c` uses `glClipControl` to keep 0 to 1, and changes the shaders that undo Apple's range.

## Changes to the translator

`translator/dynarmic.patch` adds:

- atomic instructions: `CAS`, `CASP`, `SWP`, `LDADD` and relatives
- ordered loads and stores: `LDAPR`, `LDAPUR`, `STLUR` and relatives
- the `CNTVCT_EL0` clock register
- one shared code cache for all threads, and translating ahead

The added atomics only work when guest and host addresses are equal, as they are here.
