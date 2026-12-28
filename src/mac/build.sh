#!/bin/sh
# usage: src/mac/build.sh <mac root>
set -e; cd "$(dirname "$0")"; L="/c/Program Files/LLVM/bin"; o=../../build/arm; mkdir -p "$1/usr/lib" $o
"$L/clang.exe" -target x86_64-apple-macos11 -c objc_trampolines.S -o $o/objc_trampolines_mac.o
printf -- "--- !tapi-tbd\ntbd-version: 4\ntargets: [ x86_64-macos ]\ninstall-name: '/usr/lib/libSystem.B.dylib'\nexports:\n  - targets: [ x86_64-macos ]\n    symbols: [ dyld_stub_binder ]\n...\n" > $o/system_x64.tbd
"$L/ld64.lld.exe" -dylib -arch x86_64 -platform_version macos 11.0 26.0 -adhoc_codesign -install_name /usr/lib/libobjc-trampolines.dylib -o "$1/usr/lib/libobjc-trampolines.dylib" $o/objc_trampolines_mac.o $o/system_x64.tbd
