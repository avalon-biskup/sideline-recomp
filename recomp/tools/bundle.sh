#!/bin/zsh
# Builds SideLine.app (self-contained, without game files: the launcher imports them) in $DEST (or DEST_MACOS from tools/local.sh, else dist/).
set -e
cd ${0:A:h:h}; [[ -f lame/mac/lib/libmp3lame.a ]] || tools/build_lame.sh mac; [[ -f sdl/mac/lib/libSDL2.a ]] || tools/build_sdl.sh; ninja -C build | tail -1
[[ -f tools/local.sh ]] && source tools/local.sh; DEST=${DEST:-${DEST_MACOS:-$PWD/dist}}; A=$DEST/SideLine.app; C=$A/Contents; rm -rf $A; mkdir -p $C/MacOS $C/Resources
cp build/sideline $C/MacOS/SideLine; strip -x $C/MacOS/SideLine
cp assets/banner.png $C/Resources/; cp lame/COPYING $C/Resources/LAME-LICENSE.txt
I=$(mktemp -d)/i.iconset; mkdir $I; for s in 16 32 128 256 512; do sips -z $s $s assets/icon.png --out $I/icon_${s}x$s.png >/dev/null; sips -z $((s*2)) $((s*2)) assets/icon.png --out $I/icon_${s}x${s}@2x.png >/dev/null; done; iconutil -c icns $I -o $C/Resources/icon.icns
cat > $C/Info.plist <<P
<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict>
<key>CFBundleName</key><string>SideLine</string><key>CFBundleExecutable</key><string>SideLine</string><key>CFBundleIdentifier</key><string>local.sideline.recomp</string>
<key>CFBundlePackageType</key><string>APPL</string><key>CFBundleShortVersionString</key><string>1.0</string><key>CFBundleVersion</key><string>5</string><key>CFBundleIconFile</key><string>icon</string>
<key>NSHighResolutionCapable</key><true/><key>LSMinimumSystemVersion</key><string>11.0</string><key>NSSupportsAutomaticGraphicsSwitching</key><true/></dict></plist>
P
codesign -f -s - $A; codesign --verify --strict $A && echo signed
