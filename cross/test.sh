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

for n in charset wire netstream tth thex ranges pieces magnet options bandwidth resultview; do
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
for n in bandwidth options resultview; do
  gcc "${flags[@]}" -I"$work" "$here/test_$n.c" "$work/$n.c" -o "$work/test_$n"
  "$work/test_$n"
done
# Exercise the real polling loops with deterministic sockets and a fake clock.
sed -En '/^#define (MAX_LINE |STATUS_|BINARY_|ICON_(GNUTELLANET|DOWNLOADS|UPLOADS) )/p; /^struct (download|upload)$/,/^ *};/p' "$app/h/cocognut" > "$work/poll-types.h"
sed -En '/^#define READS_PER_POLL/p; /^(static )?(void|int) (timeoutSet|timeoutReset|timeoutCheck|sourceReceived|transferStatusNow|transferConnectionPoll|transferSendData|uploadPoll)\(/,/^}/p' "$app"/c/{timeout,ranges,transfer,upload} > "$work/poll-code.h"
gcc "${flags[@]}" -I"$work" "$here/test_poll.c" "$work/bandwidth.c" -o "$work/test_poll"
"$work/test_poll"
for n in layout bg_file; do
  gcc "${flags[@]}" -I"$work" "$here/test_$n.c" -o "$work/test_$n"
  "$work/test_$n"
done
gcc "${flags[@]}" -I"$work" -I"$zlib" "$here/test_ranges.c" "$work"/{ranges,bandwidth,wire,pieces,thex,tth}.c "$work"/*.o -o "$work/test_ranges"
"$work/test_ranges"
gcc "${flags[@]}" -I"$here/EasyNet" "$here/EasyNet/test.c" "$here/EasyNet/EasyNet.c" -o "$work/test_net"
"$work/test_net"
