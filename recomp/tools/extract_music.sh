#!/bin/sh
# Extracts the CD audio tracks (2..9) from sideline.BIN and encodes them as MP3.
# usage: extract_music.sh sideline.BIN outdir
set -e
BIN="$1"; OUT="$2"; mkdir -p "$OUT"
set -- 92817 116841 141141 164521 188704 212986 237180 262914 286471
t=2
while [ $# -gt 1 ]; do
  f=$(printf "%s/track%02d.mp3" "$OUT" $t)
  dd if="$BIN" bs=2352 skip=$1 count=$(($2-$1)) 2>/dev/null | lame --quiet -r -s 44.1 --signed --little-endian --bitwidth 16 -V 2 - "$f"
  shift; t=$((t+1))
done
