#!/bin/sh
# Builds the timing program into the test Mac folder. Usage: build_bench.sh <mac root>
set -e
cd "$(dirname "$0")"; o=../../build/arm; L="/c/Program Files/LLVM/bin"
printf -- '--- !tapi-tbd\ntbd-version: 4\ntargets: [ arm64-macos ]\ninstall-name: /usr/lib/libSystem.B.dylib\ncurrent-version: 1\nexports:\n  - targets: [ arm64-macos ]\n    symbols: [ _printf, _exit, _memcpy, _memset, _strlen, _strcmp, _pthread_key_create, _pthread_getspecific, _pthread_self, _clock_gettime_nsec_np, _mach_absolute_time, _malloc, _free, _sinf, _getpagesize, _pthread_mutex_lock, _pthread_mutex_unlock, dyld_stub_binder, __tlv_bootstrap ]\n...\n' > $o/libSystemBench.tbd
"$L/clang.exe" -target arm64-apple-macos11 -O2 -fno-builtin -fno-stack-protector -w -c bench.c -o $o/bench.o
"$L/ld64.lld.exe" -arch arm64 -platform_version macos 11.0 26.0 -no_fixup_chains -o "$1/bench" $o/bench.o $o/libSystemBench.tbd
