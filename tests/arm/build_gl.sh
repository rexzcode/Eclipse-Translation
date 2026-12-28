#!/bin/sh
# Builds the ARM graphics test into the test Mac folder. Usage: build_gl.sh <mac root>   (run build.sh first)
set -e
cd "$(dirname "$0")"; o=../../build/arm; L="/c/Program Files/LLVM/bin"; list=$(grep -oE "\bgl[A-Z][A-Za-z0-9]+\(" hello_gl.c | tr -d '(' | sort -u | sed 's/^/_/' | paste -sd, -)
printf -- '--- !tapi-tbd\ntbd-version: 4\ntargets: [ arm64-macos ]\ninstall-name: /System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL\ncurrent-version: 1\nexports:\n  - targets: [ arm64-macos ]\n    symbols: [ %s, _CGLChoosePixelFormat, _CGLCreateContext, _CGLSetCurrentContext ]\n...\n' "$list" > $o/OpenGL.tbd
"$L/clang.exe" -target arm64-apple-macos11 -O1 -fno-stack-protector -w -c hello_gl.c -o $o/hello_gl.o
"$L/ld64.lld.exe" -arch arm64 -platform_version macos 11.0 26.0 -no_fixup_chains -o "$1/hello_gl" $o/hello_gl.o $o/libSystem.tbd $o/OpenGL.tbd
