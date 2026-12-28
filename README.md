# Eclipse-Translation

Macos roblox on windows? ARM?! Yes.

Eclipse-Translation is the layer that lets **ARM64 (Apple Silicon) Mac programs run on an ordinary x86-64 Windows PC**.
Only the program's own ARM code is translated. Apple's system libraries have Intel versions, so those run natively, and the
layer moves calls back and forth between the two.

**[Read the documentation](https://rexzcode.github.io/Eclipse-Translation/)**

> [!IMPORTANT]
> This repository holds the translation layer only. It is not an app you can download and run. It plugs into
> [mac-roblox-windows](https://github.com/rexzcode/mac-roblox-windows), which loads Mac programs on Windows.
> No Roblox or Apple files are included.

## Status

Early and experimental. As of 28 December 2026:

| | |
| --- | --- |
| Works | ARM Roblox starts, signs in, joins games and plays sound; mouse and keyboard work |
| Speed | about 60 fps in a 9 minute game session on one PC (Core i5-12500, RTX 3060); joining a game still freezes for a moment |
| Memory | about 1.2 GB on the home screen |
| Test programs | 27 of 27 checks (C and Objective-C), 19 of 19 (C++) and 11 of 11 (graphics) |
| Not tested | other PCs and graphics cards, other Mac programs |

See [what does not work yet](docs/status.md).

## How it works

```mermaid
flowchart LR
    A[ARM program code] -->|translated by dynarmic| B[Eclipse-Translation]
    B -->|calls, arguments converted| C[Apple's Intel libraries, run natively]
    C -->|callbacks, blocks, methods| B
    C --> D[mac-roblox-windows: Mac system calls on Windows]
```

1. ARM program headers are relabelled as Intel in memory, so Apple's Intel loader accepts them. Files on disk are not changed.
2. ARM code is never marked executable. When Intel code jumps into it, Windows reports a fault and the layer takes over.
3. When ARM code jumps to an address outside ARM code, the layer converts the arguments and calls the Intel function directly.

More in [How it works](docs/how-it-works.md).

## What is in here

| Path | What it is |
| --- | --- |
| `src/arm/` | the bridge: running ARM code, and converting calls in both directions |
| `src/mac/` | a small replacement for Apple's `libobjc-trampolines.dylib` |
| `src/graphics/keyboard_layout.c` | describes the Windows keyboard to Mac programs |
| `src/graphics/far_depth.c` | keeps full depth precision, so far surfaces do not flicker |
| `src/graphics/depth_report.c` | logs how the program uses depth, for debugging |
| `cxx/` | builds an ARM C++ library, because ARM and Intel Macs store C++ objects differently |
| `hooks.patch` | the changes mac-roblox-windows needs to call the layer, and speed fixes to it |
| `translator/` | changes to [dynarmic](https://github.com/azahar-emu/dynarmic), which translates the ARM instructions |
| `tests/arm/` | the test programs, and one for timings |
| `tools/` | an instruction coverage checker, and a maker for the kernel data page |

## Building

See [Building](docs/building.md). You need MSYS2 (UCRT64), LLVM, Boost headers and Zig.

## Credits and license

- ARM translation is done by [dynarmic](https://github.com/azahar-emu/dynarmic). `translator/dynarmic.patch` changes that
  project, whose license is in `translator/LICENSE-dynarmic.txt`.
- The rest of this repository is covered by [`peepeepoopoo-license`](peepeepoopoo-license).

Not affiliated with or endorsed by Roblox or Apple. You are responsible for having the right to use any Mac program or Apple
file with this. Apple's macOS license limits macOS to Apple computers. Do not use this to cheat or to get around anti-cheat.
