---
title: Home
nav_order: 1
---

# Eclipse-Translation

Eclipse-Translation lets ARM64 (Apple Silicon) Mac programs run on an ordinary x86-64 Windows PC.

Only the program's own ARM code is translated. Apple's system libraries come in Intel versions that run natively, and the layer
converts every call that crosses between the two.

It is not a finished app. It plugs into [mac-roblox-windows](https://github.com/rexzcode/mac-roblox-windows), which loads Mac
programs and answers Mac system calls on Windows. No Roblox or Apple files are included.

- [How it works](how-it-works.md)
- [Building](building.md)
- [Testing and debugging](testing.md)
- [Status and limits](status.md)

The first program it was built for is the ARM version of Roblox. It currently reaches its sign-in screen at 60 fps. Signing in and
playing are not tested yet.
