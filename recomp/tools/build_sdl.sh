#!/bin/sh
# Builds SDL2 (needs linux/dl/SDL2-2.32.10.tar.gz) as a static library for macOS 11 and later, into sdl/mac.
set -e
cd "$(dirname "$0")/.."; R=$PWD; T=$(mktemp -d); tar xzf linux/dl/SDL2-2.32.10.tar.gz -C "$T"; cd "$T"
{ cmake -G Ninja -S SDL2-2.32.10 -B b -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_INSTALL_PREFIX="$R/sdl/mac" -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF -DSDL_HIDAPI_LIBUSB=OFF && ninja -C b && rm -rf "$R/sdl/mac" && ninja -C b install; } > log 2>&1 || { tail -20 log; exit 1; }
rm -rf "$T"; ls -l "$R/sdl/mac/lib/libSDL2.a"
