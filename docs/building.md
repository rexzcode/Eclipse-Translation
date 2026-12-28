---
title: Building
nav_order: 3
---

# Building

These steps build the layer into mac-roblox-windows. They do not get you any Roblox or Apple files.

## What you need

- Windows 11 on an x86-64 PC. This is the only version it has been tested on.
- [MSYS2](https://www.msys2.org/) in `C:\msys64`, with the UCRT64 versions of GCC, CMake and Ninja
- [LLVM](https://llvm.org/) in `C:\Program Files\LLVM`
- Boost headers
- [Zig](https://ziglang.org/) 0.17.1, which supplies the C++ library sources
- Git Bash, for the commands below

The scripts expect MSYS2 and LLVM in exactly those folders.

## 1. Put the layer into mac-roblox-windows

The hooks were made for commit `0900a89`.

```sh
git clone https://github.com/rexzcode/Eclipse-Translation
git clone https://github.com/rexzcode/mac-roblox-windows
cd mac-roblox-windows
git checkout 0900a8955cbc2a5494a728486104d21de46043a0
git apply ../Eclipse-Translation/hooks.patch
cp -r ../Eclipse-Translation/{src,cxx,tests,tools,build_arm.sh} .
```

If `git apply` complains, check that Git did not change the line endings: clone with `-c core.autocrlf=false`.

## 2. Build the translator

```sh
cd ..
git clone --recursive https://github.com/azahar-emu/dynarmic
cd dynarmic
git checkout a46601580d5512d324104f985b5f0209dc980ddc
git submodule update --init --recursive
git apply ../Eclipse-Translation/translator/dynarmic.patch
```

Then, with `C:\msys64\ucrt64\bin` on the path:

```sh
cmake -S . -B ../dyn-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDYNARMIC_FRONTENDS=A64 -DDYNARMIC_TESTS=OFF \
  -DDYNARMIC_USE_BUNDLED_EXTERNALS=ON -DDYNARMIC_WARNINGS_AS_ERRORS=OFF -DBoost_INCLUDE_DIR=<boost include folder>
ninja -C ../dyn-build
```

The next step expects `libdynarmic.a` in `<build>/src/dynarmic/`.

## 3. Build the program

From the mac-roblox-windows folder:

```sh
sh build_arm.sh <dynarmic source> <dynarmic build> <boost include folder>
```

This makes `build/arm/RobloxArm.exe`.

## 4. Build the Mac-side libraries

`<mac root>` is the folder that acts as the Mac's disk. Use full paths.

```sh
sh cxx/build.sh <zig folder> <mac root>
sh src/mac/build.sh <mac root>
```

These add `usr/lib/libarm++.dylib` and `usr/lib/libobjc-trampolines.dylib`.

## 5. Run a program

```sh
build/arm/RobloxArm.exe --root <mac root> --cache <Intel dyld shared cache> --data <data folder> <Mac path of the program>
```

The layer also needs files that are not in this repository:

- Apple's Intel shared library cache, `dyld_shared_cache_x86_64h`
- a data folder prepared as mac-roblox-windows describes. `tools/make_commpage.py` can make its `commpage.bin` without a Mac.
- the ARM Mac program itself

You are responsible for having the right to use them.
