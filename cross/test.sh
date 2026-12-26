#!/bin/bash
# Tests of the parts that do not need RISC OS, on this machine, under the
# address and undefined behaviour sanitisers. Usage: test.sh [fuzz rounds]
# Uses the zlib source that build.sh downloads.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
app="$here/../!CocoGnut"
zlib=${COCOGNUT_WORK:-${XDG_CACHE_HOME:-$HOME/.cache}/cocognut-build}/zlib
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

for n in charset wire netstream tth thex ranges pieces magnet; do
  ln -s "$app/c/$n" "$work/$n.c"
  ln -s "$app/h/$n" "$work/$n.h"
done
for n in bigfile connection_lib; do
  ln -s "$app/h/$n" "$work/$n.h"
done
ln -s "$zlib/zlib.h" "$work/zlib:zlib.h"
(cd "$work" && gcc -O2 -w -DHAVE_UNISTD_H -c "$zlib"/*.c)
flags=(-std=gnu89 -g -O1 -funsigned-char -Wall -Wextra -Wno-comment
       "-fsanitize=address,undefined" -fno-sanitize-recover=all)
gcc "${flags[@]}" -I"$work" "$here/test_tth.c" "$work/tth.c" -o "$work/test_tth"
"$work/test_tth"
gcc "${flags[@]}" -I"$work" "$here/test_thex.c" "$work"/{thex,tth}.c -o "$work/test_thex"
"$work/test_thex"
gcc "${flags[@]}" -I"$work" -I"$zlib" "$here/test_magnet.c" "$work"/{magnet,wire}.c "$work"/*.o -o "$work/test_magnet"
"$work/test_magnet"
gcc "${flags[@]}" -I"$work" -I"$zlib" "$here/test_wire.c" "$work"/{charset,wire,netstream}.c "$work"/*.o -o "$work/test_wire"
"$work/test_wire" "$@"
gcc "${flags[@]}" -I"$work" -I"$zlib" "$here/test_ranges.c" "$work"/{ranges,wire,pieces,thex,tth}.c "$work"/*.o -o "$work/test_ranges"
"$work/test_ranges"
gcc "${flags[@]}" -I"$here/EasyNet" "$here/EasyNet/test.c" "$here/EasyNet/EasyNet.c" -o "$work/test_net"
"$work/test_net"
