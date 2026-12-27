#!/bin/sh
# Builds the LAME encoder (needs linux/dl/lame-4.1.tar.gz) as a static library, without its decoder, into lame/mac or lame/win.
# usage: build_lame.sh mac|win
set -e
cd "$(dirname "$0")/.."; R=$PWD; T=$(mktemp -d); tar xzf linux/dl/lame-4.1.tar.gz -C "$T"; cd "$T"/lame-4.1
case $1 in
 mac) export CFLAGS="-O3 -mmacosx-version-min=11.0"; H= ;;
 win) export CFLAGS=-O3; H=--host=x86_64-w64-mingw32 ;;
 *) echo "usage: build_lame.sh mac|win"; exit 1 ;;
esac
./configure -q $H --prefix="$R/lame/$1" --disable-shared --enable-static --disable-frontend --disable-decoder --disable-gtktest > configure.log 2>&1 || { tail -20 configure.log; exit 1; }
rm -rf "$R/lame/$1"; make -s -j8 > make.log 2>&1 && make -s install >> make.log 2>&1 || { tail -20 make.log; exit 1; }
cp COPYING "$R/lame/COPYING"; rm -rf "$T"; ls -l "$R/lame/$1/lib"
