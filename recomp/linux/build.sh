#!/bin/sh
# Runs inside the build container: sources in /src, objects cached in /obj, result in /out.
set -e
cd /src
CC="clang --target=x86_64-linux-gnu"; INC="-Isrc -Ilinux/dl -I/opt/sdl/include/SDL2 -I/usr/include"
objs=""; : > /obj/jobs
for f in gen/gen_*.c; do o=/obj/$(basename $f .c).o; objs="$objs $o"; [ $o -nt $f ] && [ $o -nt src/cpu.h ] || echo "$CC -O1 -w -fno-strict-aliasing -fwrapv -Isrc -c $f -o $o" >> /obj/jobs; done
for f in rt wide rumble video audio_linux main_linux; do o=/obj/$f.o; objs="$objs $o"; echo "$CC -O2 -w -D_GNU_SOURCE -fno-strict-aliasing -fwrapv $INC -c src/$f.c -o $o" >> /obj/jobs; done
xargs -P 4 -I{} sh -c '{}' < /obj/jobs
A=/tmp/AppDir; mkdir -p $A/usr/bin $A/usr/share/sideline/music $A/usr/share/applications $A/usr/share/icons/hicolor/256x256/apps $A/usr/share/doc/sideline
$CC -fuse-ld=lld -static-libgcc -o $A/usr/bin/sideline $objs /opt/sdl/lib/libSDL2.a -lm -ldl -lpthread
llvm-strip $A/usr/bin/sideline
for f in data/*; do case $f in *banner.png|data/music) ;; *) cp $f $A/usr/share/sideline/;; esac; done
cp data/music/*.mp3 $A/usr/share/sideline/music/
cp linux/tmp/banner.bmp $A/usr/share/sideline/; cp linux/dl/GeneralUser-GS.sf2 $A/usr/share/sideline/synth.sf2
cp /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf $A/usr/share/sideline/ui.ttf; cp /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf $A/usr/share/sideline/ui-bold.ttf
cp linux/res/GeneralUser-GS-LICENSE.txt $A/usr/share/doc/sideline/; cp /usr/share/doc/fonts-dejavu-core/copyright $A/usr/share/doc/sideline/DejaVu-LICENSE.txt
cp linux/res/sideline.desktop $A/; cp linux/res/sideline.desktop $A/usr/share/applications/
cp linux/tmp/sideline.png $A/; cp linux/tmp/sideline.png $A/.DirIcon; cp linux/tmp/sideline.png $A/usr/share/icons/hicolor/256x256/apps/
ln -sf usr/bin/sideline $A/AppRun
chmod -R u=rwX,go=rX $A; chmod 755 $A/usr/bin/sideline
mksquashfs $A /tmp/fs -root-owned -noappend -comp zstd -Xcompression-level 19 -b 256K -quiet -no-progress
cat linux/dl/runtime-x86_64 /tmp/fs > /out/SideLine-x86_64.AppImage; chmod 755 /out/SideLine-x86_64.AppImage
llvm-readelf -d $A/usr/bin/sideline | grep NEEDED >&2
llvm-readelf -V $A/usr/bin/sideline | grep -oE "GLIBC_[0-9.]+" | sort -uV | tail -1 >&2
