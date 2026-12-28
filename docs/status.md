---
title: Status and limits
nav_order: 5
---

# Status and limits

As of 28 December 2026. Tested on one Windows 11 PC with an NVIDIA graphics card.

## Works

- ARM Roblox starts, compiles its shaders, reaches its servers and shows its sign-in screen at 60 fps.
- It ran for 58 seconds, until the test limit, without crashing.
- All checks in both test programs pass.

## Not tested

- signing in
- mouse and keyboard input in ARM Roblox
- sound
- joining a game
- runs longer than a minute
- any other ARM Mac program apart from the test programs

## Known problems

- OpenGL reports error `0x500` on every frame, and the shader `HeightmapDebugPS` does not compile. The sign-in screen still looks right.
- C++ or Objective-C errors that have to pass through Intel code to reach their handler do not work.
- `longjmp` across Intel code, `getcontext`, `setcontext` and `makecontext` stop the program.
- Half-precision (FP16) and SVE instructions are not translated.
- ARM code that a program creates while it runs is not supported.
- Dead keys on a keyboard give their own character instead of combining with the next one.

## Anti-cheat

This project does not get around anti-cheat or tamper checks, and changes that do are not welcome. It is not known how Roblox treats
accounts used with it.
