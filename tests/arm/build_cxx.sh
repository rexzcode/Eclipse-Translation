#!/bin/sh
# usage: build_cxx.sh <zig folder> <mac root>    builds the ARM C++ test against the normal Mac library name
cd "$(dirname "$0")"; O=../../build/cxx; L="/c/Program Files/LLVM/bin"; I="$1/lib"
export ZIG_GLOBAL_CACHE_DIR="$1/../cache" ZIG_LOCAL_CACHE_DIR="$1/../cache"
names="$("$L/llvm-nm.exe" -gU --format=just-symbols "$2/usr/lib/libarm++.dylib" | tr -d '\r' | sed "s/.*/'&'/" | paste -sd, -)"
{ printf -- "--- !tapi-tbd\ntbd-version: 4\ntargets: [ arm64-macos ]\ninstall-name: '/usr/lib/libc++.1.dylib'\ncurrent-version: 1\nexports:\n  - targets: [ arm64-macos ]\n    symbols: [ %s ]\n...\n" "$names"; } > ../../build/arm/libc++test.tbd
"$1/zig.exe" c++ -target aarch64-macos.11.0 -O1 -w -std=c++20 -fno-sanitize=all -c hello_cxx.cpp -o ../../build/arm/hello_cxx.o &&
"$L/ld64.lld.exe" -arch arm64 -platform_version macos 11.0 26.0 -no_fixup_chains -o "$2/hello_cxx" ../../build/arm/hello_cxx.o ../../build/arm/libc++test.tbd $O/libSystem.tbd
