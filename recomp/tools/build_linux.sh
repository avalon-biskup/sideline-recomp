#!/bin/zsh
# Builds $DEST/SideLine-x86_64.AppImage (DEST defaults to DEST_LINUX from tools/local.sh, else dist/) in a Docker container.
# Needs a running Docker engine (colima start) and the downloads in linux/dl:
#   SDL2 source, minimp3, tsf.h (TinySoundFont), GeneralUser-GS.sf2, AppImage type2 runtime.
set -e
cd ${0:A:h:h}
[[ -f tools/local.sh ]] && source tools/local.sh; DEST=${DEST:-${DEST_LINUX:-$PWD/dist}}; mkdir -p linux/tmp $DEST
export COPYFILE_DISABLE=1
sips -s format bmp -Z 1040 data/banner.png --out linux/tmp/banner.bmp >/dev/null
sips -z 256 256 assets/icon.png --out linux/tmp/sideline.png >/dev/null
cp gen/image.bin data/
[[ -f linux/image/SDL2-2.32.10.tar.gz ]] || cp linux/dl/SDL2-2.32.10.tar.gz linux/image/
docker image inspect sideline-linux-build >/dev/null 2>&1 || docker build -q -t sideline-linux-build linux/image
tar --no-xattrs --no-mac-metadata --exclude .DS_Store --exclude linux/image --exclude 'linux/dl/SDL2*' -cf - src gen data linux \
 | docker run --rm -i -v sideline-linux-obj:/obj sideline-linux-build sh -c 'mkdir -p /src /out && tar -xf - -C /src && sh /src/linux/build.sh && cat /out/SideLine-x86_64.AppImage' > linux/tmp/out.AppImage
mv linux/tmp/out.AppImage $DEST/SideLine-x86_64.AppImage; chmod 755 $DEST/SideLine-x86_64.AppImage
echo built $DEST/SideLine-x86_64.AppImage
