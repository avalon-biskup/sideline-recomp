#!/bin/zsh
# Cross-compiles the Windows build (x86-64) with mingw-w64 into $DEST/SideLine-Windows (+ .zip),
# DEST defaulting to DEST_WINDOWS from tools/local.sh, else dist/.
# Needs: brew install mingw-w64; SDL2-devel-*-mingw unpacked in win/sdl2; linux/dl/lame-4.1.tar.gz.
set -e
cd ${0:A:h:h}
SDL=$(echo win/sdl2/SDL2-*/x86_64-w64-mingw32)
CC=x86_64-w64-mingw32-gcc
O=build-win; mkdir -p $O/obj
[[ -f tools/local.sh ]] && source tools/local.sh; DEST=${DEST:-${DEST_WINDOWS:-$PWD/dist}}; OUT=$DEST/SideLine-Windows; rm -rf $OUT; mkdir -p $OUT/data
[[ -f lame/win/lib/libmp3lame.a ]] || tools/build_lame.sh win
# icon: PNG-compressed .ico from assets/icon.png
if [[ ! -f $O/sideline.ico || assets/icon.png -nt $O/sideline.ico ]]; then
  for s in 16 24 32 48 64 128 256; do sips -z $s $s assets/icon.png --out $O/i$s.png >/dev/null; done
  python3 -I -c '
import struct,sys
d=sys.argv[1]; sz=[16,24,32,48,64,128,256]; ims=[open(f"{d}/i{s}.png","rb").read() for s in sz]
h=struct.pack("<HHH",0,1,len(sz)); off=6+16*len(sz); e=b""
for s,b in zip(sz,ims): e+=struct.pack("<BBBBHHII",s%256,s%256,0,0,1,32,len(b),off); off+=len(b)
open(f"{d}/sideline.ico","wb").write(h+e+b"".join(ims))' $O
fi
cp win/res/sideline.rc win/res/sideline.manifest $O/
x86_64-w64-mingw32-windres $O/sideline.rc -O coff -o $O/obj/res.o
CF=(-O2 -w -fno-strict-aliasing -fwrapv -Isrc -I$SDL/include/SDL2 -Ilame/win/include)
objs=()
for f in gen/gen_*.c; do o=$O/obj/${f:t:r}.o; objs+=$o; [[ $o -nt $f && $o -nt src/cpu.h ]] || echo "$CC -O1 -w -fno-strict-aliasing -fwrapv -Isrc -c $f -o $o"; done > $O/jobs
for f in src/rt.c src/wide.c src/rumble.c src/video.c src/import.c src/setup.c src/buttons.c src/audio_win.c src/main_win.c; do o=$O/obj/${f:t:r}.o; objs+=$o; echo "$CC $CF -c $f -o $o"; done >> $O/jobs
xargs -P 8 -I{} sh -c '{}' < $O/jobs
$CC -o $OUT/SideLine.exe $objs $O/obj/res.o -mwindows -static -static-libgcc -Wl,--stack,16777216 -Wl,--image-base,0x140000000 \
  -L$SDL/lib -lSDL2 lame/win/lib/libmp3lame.a -lwinmm -lmfuuid -lole32 -lpropsys -lcomctl32 -lshell32 -luuid -lgdi32 -limm32 -loleaut32 -lsetupapi -lversion -lcfgmgr32 -luser32 -ladvapi32
x86_64-w64-mingw32-strip $OUT/SideLine.exe
rm -f $OUT/SDL2.dll  # SDL is linked statically
sips -s format bmp -Z 1040 assets/banner.png --out $O/banner.bmp >/dev/null
# store it bottom-up (positive height), the layout every Windows loader takes
python3 -I -c '
import struct,sys
b=open(sys.argv[1],"rb").read(); off=struct.unpack_from("<I",b,10)[0]; w,h=struct.unpack_from("<ii",b,18); bpp=struct.unpack_from("<H",b,28)[0]; st=(w*bpp//8+3)&~3
px=b[off:off+st*abs(h)]
if h<0: px=b"".join(px[i*st:(i+1)*st] for i in reversed(range(-h)))
hd=bytearray(b[:off]); struct.pack_into("<i",hd,22,abs(h)); open(sys.argv[2],"wb").write(bytes(hd)+px)' $O/banner.bmp $OUT/data/banner.bmp
cp win/res/README.txt ../recomplauncher.json $OUT/; cp lame/COPYING $OUT/data/LAME-LICENSE.txt
rm -f $DEST/SideLine-Windows.zip; (cd $DEST && zip -qr -9 SideLine-Windows.zip SideLine-Windows)
echo built $OUT and $DEST/SideLine-Windows.zip
