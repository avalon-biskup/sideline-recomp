#!/bin/zsh
# Translates orig/MAIN.EXE to C and compiles it.
cd ${0:A:h:h}; mkdir -p data; [[ -f lame/mac/lib/libmp3lame.a ]] || tools/build_lame.sh mac || exit 1
[[ -f sdl/mac/lib/libSDL2.a ]] || tools/build_sdl.sh || exit 1
python3 tools/recomp.py orig/MAIN.EXE gen src/hooks.txt | tail -1; [[ -f build/build.ninja ]] || cmake -G Ninja -S . -B build > /dev/null
cp gen/image.bin data/ && ninja -C build 2>&1 | grep -E 'error|FAILED'
