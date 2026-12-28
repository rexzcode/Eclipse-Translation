#!/bin/sh
# usage: build_arm.sh <dynarmic source> <dynarmic build> <boost include>     builds build/arm/RobloxArm.exe
set -e
cd "$(dirname "$0")"; export PATH=/c/msys64/ucrt64/bin:$PATH; o=build/arm; mkdir -p $o
libraries="-lntdll -lsynchronization -lbcrypt -lws2_32 -liphlpapi -lgdi32 -luser32 -lole32 -lshell32 -lwindowscodecs -luuid -ladvapi32 -lwinhttp -lcabinet -lcomctl32 -lwinmm"
export CF="-isystem third_party/webview2 -Isrc/include -Isrc/kernel -Isrc/web -Isrc/app -O2 -g -w -std=gnu11 -fno-strict-aliasing"
export XF="-std=c++20 -O2 -g -w -fno-strict-aliasing -DNOMINMAX -Isrc/include -I$1/src -I$1/externals/mcl/include -I$1/externals/fmt/include -isystem $3" O=$o
objects=""; todo=""
for s in $(find src -path src/mac -prune -o \( -name '*.c' -o -name '*.S' -o -name '*.cpp' \) -print); do
    t=$o/$(basename "$s" | sed 's/\.[^.]*$//').o; objects="$objects $t"
    if [ ! -f "$t" ] || [ -n "$(find "$s" src -newer "$t" \( -path "$s" -o -name '*.h' -o -name '*.inc' \) | head -1)" ]; then todo="$todo $s $t"; fi
done
[ -z "$todo" ] || echo $todo | xargs -n 2 -P 8 sh -c 'case $0 in *.cpp) g++ $XF -c $0 -o $1;; *) gcc $CF -c $0 -o $1;; esac'
{ echo "LIBRARY opengl32.dll"; echo "EXPORTS"; nm $objects | sed -n 's/.* U \(__imp_\)\{0,1\}\(w\{0,1\}gl[A-Z][A-Za-z0-9]*\)$/\2/p' | sort -u; } > $o/opengl32.def
dlltool -d $o/opengl32.def --output-delaylib $o/libgl.a
g++ -static -o "$o/${PROGRAM:-RobloxArm.exe}" $objects $o/libgl.a "$2/src/dynarmic/libdynarmic.a" "$2/externals/mcl/src/libmcl.a" "$2/externals/fmt/libfmt.a" "$2/externals/zydis/libZydis.a" "$2/externals/zydis/zycore/libZycore.a" -ldelayimp $libraries
echo "built $o/${PROGRAM:-RobloxArm.exe}"
