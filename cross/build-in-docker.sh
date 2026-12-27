#!/bin/bash
# Second half of build.sh, inside the GCCSDK image: /src is CocoGnut, /work scratch.
set -euo pipefail
export GCCSDK_INSTALL_CROSSBIN=/home/riscos/cross/bin
gcc=$GCCSDK_INSTALL_CROSSBIN/arm-unknown-riscos-gcc
ar=$GCCSDK_INSTALL_CROSSBIN/arm-unknown-riscos-ar
flags=(-O2 -munixlib -mpoke-function-name -std=gnu89)
app='/src/!CocoGnut'
cd /work

sdk=$OPENSSL_SOURCE-static
if [ ! -d "$sdk" ]; then
  (
    tmp=$(mktemp -d /work/openssl-build.XXXXXXXX)
    trap 'rm -rf "$tmp"' EXIT
    cp -R "$OPENSSL_SOURCE" "$tmp/source"
    cd "$tmp"
    patch -d source -p1 < /src/cross/openssl/unixlib.patch
    cp /src/cross/openssl/riscos.conf source/Configurations/99-riscos.conf
    export PATH="$GCCSDK_INSTALL_CROSSBIN:$PATH" SOURCE_DATE_EPOCH=1796135100
    # no-shared alone leaves PIC enabled, which faults in static AIFs.
    perl source/Configure riscos --cross-compile-prefix=arm-unknown-riscos- \
      --prefix=/openssl --libdir=lib --openssldir=/etc/ssl \
      --with-rand-seed=devrandom no-shared no-pic no-asm no-dso no-module \
      no-async no-tests no-apps no-docs no-quic no-err no-filenames -O2 -std=gnu99
    if grep -q '^LIB_CFLAGS=.*-fPIC' Makefile; then
      echo 'Unexpected PIC in static OpenSSL build' >&2
      exit 1
    fi
    make -j2 build_libs
    make DESTDIR="$tmp/install" install_dev
    mv install/openssl "/work/$sdk"
  ) >openssl.log
fi
flags+=("-I/work/$sdk/include")

[ -f 'DeskLib/!DeskLib/libDesk.a' ] ||
  make -C 'DeskLib/!DLSources' -f Makefile.unix SCL=false >desklib.log 2>&1

if [ ! -f libz.a ]; then
  mkdir -p obj-zlib
  for f in zlib/*.c; do
    $gcc "${flags[@]}" -DHAVE_UNISTD_H -c "$f" -o "obj-zlib/$(basename "$f" .c).o"
  done
  $ar rcs libz.a obj-zlib/*.o
fi

if [ ! -f libsqlite.a ]; then
  mkdir -p obj-sqlite
  for f in sqlite/src/*.c sqlite-gen/parse.c sqlite-gen/opcodes.c; do
    case $f in */tclsqlite.c|*/shell.c|*/test?.c|*/md5.c) continue;; esac
    $gcc "${flags[@]}" -w -Isqlite-gen -Isqlite/src -c "$f" -o "obj-sqlite/$(basename "$f" .c).o"
  done
  $ar rcs libsqlite.a obj-sqlite/*.o
fi

# RISC OS keeps sources as c/name and headers as h/name, and includes such as
# "DeskLib:Core.h" name a path variable. Links with those names satisfy both.
rm -rf stage obj
mkdir stage obj
for h in "$app"/h/[a-z]*; do ln -s "$h" "stage/$(basename "$h").h"; done
for h in 'DeskLib/!DeskLib/include/'*.h; do
  ln -s "/work/$h" "stage/DeskLib:$(basename "$h")"
done
ln -s /work/sqlite-gen/sqlite.h stage/SQLite:sqlite.h
ln -s /work/zlib/zlib.h stage/zlib:zlib.h
ln -s /src/cross/EasyNet/EasyNet.h stage/EasyNet:EasyNet.h

# The object list in the original Makefile is still the authority
names=$(sed -n '/^objs/,/[^\\]$/p' "$app/Makefile" | grep -o 'o\.[a-z_]*' | cut -c3-)
failed=0
for n in $names; do
  ln -s "$app/c/$n" "stage/$n.c"
  $gcc "${flags[@]}" -DNOT_FINAL_BUILD -Istage -Izlib '-IDeskLib/!DeskLib/include' \
    -Wall -Wundef -Wmissing-prototypes -Wmissing-declarations -Wno-long-long \
    -c "stage/$n.c" -o "obj/$n.o" || { echo "FAILED: $n"; failed=1; }
done
$gcc "${flags[@]}" -Wall -c /src/cross/EasyNet/EasyNet.c -o obj/EasyNet.o
[ $failed = 0 ] || exit 1

$gcc -static -munixlib -o CocoGnut.elf obj/*.o 'DeskLib/!DeskLib/libDesk.a' libsqlite.a libz.a \
  "$sdk/lib/libssl.a" "$sdk/lib/libcrypto.a"
"$GCCSDK_INSTALL_CROSSBIN/elf2aif" CocoGnut.elf '!RunImage,ff8'
ls -l '!RunImage,ff8'
