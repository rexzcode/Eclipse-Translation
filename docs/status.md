---
title: Status and limits
nav_order: 5
---

# Status and limits

As of 28 December 2026. Tested on one Windows 11 PC with an NVIDIA graphics card.

## Works

- ARM Roblox starts, signs in and joins games. Mouse, keyboard and sound work.
- One 9 minute game session ran at about 60 fps, with hitches of 0.1 to 0.2 seconds now and then.
- It uses about 1.2 GB of memory on the home screen.
- All checks in the three test programs pass.

## Not tested

- other PCs, and AMD or Intel graphics
- how much translating ahead (see [How it works](how-it-works.md)) shortens joining a game
- sessions longer than about ten minutes
- any other ARM Mac program apart from the test programs

## Known problems

- Joining a game freezes the picture for up to a few seconds the first time.
- Far surfaces rely on changing the text of 20 Roblox shaders. A Roblox update may need new patterns in `far_depth.c`.
- The debug shader `HeightmapDebugPS` does not compile.
- C++ or Objective-C errors that have to pass through Intel code to reach their handler do not work.
- `longjmp` across Intel code, `getcontext`, `setcontext` and `makecontext` stop the program.
- Half-precision (FP16) and SVE instructions are not translated.
- ARM code that a program creates while it runs is not supported.
- Dead keys on a keyboard give their own character instead of combining with the next one.

## Anti-cheat

This project does not get around anti-cheat or tamper checks, and changes that do are not welcome. It is not known how Roblox treats
accounts used with it.
