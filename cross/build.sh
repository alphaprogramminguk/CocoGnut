#!/bin/bash
# Cross-build CocoGnut on Linux with GCCSDK GCC 4.7 (docker image below).
# Usage: build.sh [work directory outside the source tree]
# The first run downloads DeskLib, SQLite 2.8, zlib and OpenSSL. The result is
# <work>/!RunImage,ff8; the original sources are read, never written.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
work=${1:-${XDG_CACHE_HOME:-$HOME/.cache}/cocognut-build}
image=riscosdotinfo/riscos-gccsdk-4.7:ci

fetch() { # url sha256 directory
  [ -d "$3" ] && return
  curl -fsSL "$1" -o download.tgz
  echo "$2  download.tgz" | sha256sum -c --quiet
  mkdir "$3.tmp"
  tar xzf download.tgz -C "$3.tmp" --strip-components=1
  mv "$3.tmp" "$3"
  rm download.tgz
}

mkdir -p "$work"
cd "$work"
work=$PWD
export OPENSSL_SOURCE=openssl-3.5.10
if [ ! -d "$OPENSSL_SOURCE-static" ]; then
  fetch "https://github.com/openssl/openssl/releases/download/$OPENSSL_SOURCE/$OPENSSL_SOURCE.tar.gz" \
    809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03 "$OPENSSL_SOURCE"
fi
fetch https://www.sqlite.org/sqlite-2.8.17.tar.gz \
  3f35ebfb67867fb5b583a03e480f900206af637efe7179b32294a6a0cf806f37 sqlite
fetch https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz \
  9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23 zlib
if [ ! -d DeskLib ]; then
  git clone -q https://github.com/riscos-dot-info/DeskLib.git DeskLib.tmp
  git -C DeskLib.tmp checkout -q 8d97514
  mv DeskLib.tmp DeskLib
fi

# SQLite generates part of its source with tools that run on this machine
mkdir -p sqlite-gen
make -s -C sqlite-gen -f ../sqlite/main.mk TOP=../sqlite ENCODING=ISO8859 \
  BCC='gcc -std=gnu89 -w' parse.c opcodes.c opcodes.h sqlite.h >/dev/null
echo '#define SQLITE_PTR_SZ 4' > sqlite-gen/config.h

docker run --rm -e OPENSSL_SOURCE -v "$here/..:/src:ro" -v "$work:/work" "$image" \
  bash /src/cross/build-in-docker.sh
