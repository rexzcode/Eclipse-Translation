#!/bin/sh
# usage: cxx/build.sh <zig folder> <mac root>    builds LLVM's C++ library, C++ errors and unwinder for ARM Macs as one file
cd "$(dirname "$0")"; Z="$1"; export ZIG_GLOBAL_CACHE_DIR="$1/../cache" ZIG_LOCAL_CACHE_DIR="$1/../cache"; export ZX="$Z/zig.exe" O=../build/cxx; mkdir -p $O
L="$Z/lib"
export CC_FLAGS="-target aarch64-macos.11.0 -O2 -w -fno-sanitize=all -fno-stack-protector -fvisibility=default -DNDEBUG -funwind-tables"
export CXX_FLAGS="-nostdinc++ -std=c++23 -fstrict-aliasing -faligned-allocation -I$L/libcxx/include -I$L/libcxxabi/include -I$L/libcxx/src -I$L/libcxx/libc -I$L/libcxxabi/src -I$L/libunwind/include
 -D_LIBCPP_BUILDING_LIBRARY -D_LIBCXXABI_BUILDING_LIBRARY -DLIBCXX_BUILDING_LIBCXXABI -DHAVE___CXA_THREAD_ATEXIT_IMPL -D_LIBCPP_ABI_VERSION=1 -D_LIBCPP_ABI_NAMESPACE=__1 -D_LIBCPP_HAS_THREADS=1 -D_LIBCPP_HAS_MONOTONIC_CLOCK=1
 -D_LIBCPP_HAS_TERMINAL=1 -D_LIBCPP_HAS_MUSL_LIBC=0 -D_LIBCPP_HAS_VENDOR_AVAILABILITY_ANNOTATIONS=0 -D_LIBCPP_HAS_FILESYSTEM=1 -D_LIBCPP_HAS_RANDOM_DEVICE=1 -D_LIBCPP_HAS_LOCALIZATION=1 -D_LIBCPP_HAS_UNICODE=1
 -D_LIBCPP_HAS_WIDE_CHARACTERS=1 -D_LIBCPP_HAS_TIME_ZONE_DATABASE=0 -D_LIBCPP_PSTL_BACKEND_SERIAL -D_LIBCPP_HARDENING_MODE_DEFAULT=_LIBCPP_HARDENING_MODE_NONE -D_LIBCPP_ASSERTION_SEMANTIC_DEFAULT=_LIBCPP_ASSERTION_SEMANTIC_HARDENING_DEPENDENT
 -D_LIBCPP_ENABLE_CXX17_REMOVED_UNEXPECTED_FUNCTIONS -D_LIBCPP_ENABLE_CXX20_REMOVED_TYPE_TRAITS"
export UW_FLAGS="-I$L/libunwind/include -D_LIBUNWIND_IS_NATIVE_ONLY -fno-exceptions"
files="$(ls $L/libcxx/src/*.cpp $L/libcxx/src/filesystem/*.cpp $L/libcxx/src/ryu/*.cpp $L/libcxx/src/support/ibm/none.cpp $L/libcxxabi/src/*.cpp 2>/dev/null | grep -vE 'cxa_noexception|libcxx/src/new.cpp|int128_builtins')"
unwind="$L/libunwind/src/libunwind.cpp $L/libunwind/src/UnwindLevel1.c $L/libunwind/src/UnwindLevel1-gcc-ext.c $L/libunwind/src/Unwind-sjlj.c $L/libunwind/src/UnwindRegistersRestore.S $L/libunwind/src/UnwindRegistersSave.S"
rm -f $O/errors.txt
{ for f in $files; do echo "x $f $O/$(echo "$f" | sed 's/.*\/\(libcxx[abi]*\)\/src\//\1_/; s/[\/.]/_/g').o"; done; for f in $unwind; do echo "u $f $O/unwind_$(basename "$f" | tr . _).o"; done; } |
  xargs -n 3 -P 10 sh -c '[ "$2" -nt "$1" ] && [ -s "$2" ] && exit 0
    case $0$1 in x*) $ZX c++ $CC_FLAGS $CXX_FLAGS -c $1 -o $2;; *.cpp) $ZX c++ $CC_FLAGS -nostdinc++ -std=c++17 -fno-rtti $UW_FLAGS -c $1 -o $2;; *) $ZX cc $CC_FLAGS $UW_FLAGS -c $1 -o $2;; esac || echo "FAILED $1"' > $O/log.txt 2>&1
grep -E "error:|FAILED" $O/log.txt | sed "s#[^ ]*zig-x86_64-windows-0.17.1/##g" | cut -c1-220 | sort | uniq -c | sort -rn | head -${SHOW:-30}
# the linker does not know Apple's newest processor names, so they are left out of a copy
sed -E 's/arm64e\.x1-[a-z]+,? ?//g; s/, *\]/ ]/g' "$L/libc/darwin/libSystem.tbd" > $O/libSystem.tbd
mkdir -p "$2/usr/lib"
# private type names are explained in arm_bridge.cpp
aliases=""; for t in 12out_of_range:12out_of_rangE 16invalid_argument:16invalid_argumenT 12length_error:12length_erroR 15underflow_error:15underflow_erroR 14overflow_error:14overflow_erroR 12domain_error:12domain_erroR 11range_error:11range_erroR; do aliases="$aliases -alias __ZTISt${t%:*} __ZTISt${t#*:}"; done
"/c/Program Files/LLVM/bin/ld64.lld.exe" -dylib -arch arm64 -platform_version macos 11.0 26.0 -no_fixup_chains -install_name /usr/lib/libarm++.dylib -current_version 2100.43 -compatibility_version 1 -o "$2/usr/lib/libarm++.dylib" $aliases $O/*.o $O/libSystem.tbd 2>&1 | head -20
