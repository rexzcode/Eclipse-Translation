#!/bin/sh
# Builds the ARM test program into the test Mac folder. Usage: build.sh <mac root>
set -e
cd "$(dirname "$0")"; mkdir -p ../../build/arm; o=../../build/arm; L="/c/Program Files/LLVM/bin"
tbd() { printf -- '--- !tapi-tbd\ntbd-version: 4\ntargets: [ arm64-macos ]\ninstall-name: %s\ncurrent-version: 1\nexports:\n  - targets: [ arm64-macos ]\n    symbols: [ %s ]\n    objc-classes: [ %s ]\n...\n' "'$2'" "$3" "$4" > $o/$1.tbd; }
tbd libSystem /usr/lib/libSystem.B.dylib "_usleep, _printf, _snprintf, _vsnprintf, _sscanf, _strcmp, _malloc, _free, _qsort, _exit, _strtold, _pthread_create, _pthread_join, _sinf, _cosf, ___sincosf_stret, _setjmp, _longjmp, _stat, _open, _write, _close, _unlink, dyld_stub_binder, __tlv_bootstrap, ___stack_chk_fail, ___stack_chk_guard, _dispatch_get_global_queue, _dispatch_sync, __NSConcreteStackBlock, __NSConcreteGlobalBlock, __Block_object_assign, __Block_object_dispose, __Unwind_Resume, _memset, _bzero, _memcpy" ""
tbd libobjc /usr/lib/libobjc.A.dylib "_objc_msgSend, _objc_msgSendSuper2, __objc_empty_cache, _objc_alloc, _objc_opt_new, _objc_alloc_init, _objc_retain, _objc_release, _imp_implementationWithBlock, _class_addMethod, _objc_getClass" "NSObject"
tbd Foundation /System/Library/Frameworks/Foundation.framework/Versions/C/Foundation "_NSLog" "NSString, NSValue, NSNumber, NSAutoreleasePool"
tbd CoreFoundation /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation "___CFConstantStringClassReference" "NSArray, NSInvocation"
"$L/clang.exe" -target arm64-apple-macos11 -O1 -fblocks -fno-objc-arc -fno-exceptions -fno-objc-exceptions -w -c hello.m -o $o/hello.o
"$L/ld64.lld.exe" -arch arm64 -platform_version macos 11.0 26.0 -no_fixup_chains -o "$1/hello_arm" $o/hello.o $o/libSystem.tbd $o/libobjc.tbd $o/Foundation.tbd $o/CoreFoundation.tbd
"$L/llvm-objdump.exe" --macho --bind "$1/hello_arm" | tail -n +3 | wc -l
