#!/bin/zsh
# Builds SideLine.app (self-contained) in $DEST (or DEST_MACOS from tools/local.sh, else dist/).
set -e
cd ${0:A:h:h}; ninja -C build | tail -1; cp assets/banner.png data/
[[ -f tools/local.sh ]] && source tools/local.sh; DEST=${DEST:-${DEST_MACOS:-$PWD/dist}}; A=$DEST/SideLine.app; C=$A/Contents; mkdir -p $C/MacOS $C/Frameworks $C/Resources/data
cp build/sideline $C/MacOS/SideLine; strip -x $C/MacOS/SideLine
for f in image.bin banner.png SIDELINE.PKS SOUND.DPF MUSIC.MPF SIDELINE.CFG SIDELI95.CFG SIDELINE.CD RANK.DAT API4GW.INI APIFONT.FNT music; do cp -R data/$f $C/Resources/data/; done
chmod -f u+w $C/Frameworks/*(N) || true; cp -L /opt/homebrew/opt/sdl2-compat/lib/libSDL2-2.0.0.dylib $C/Frameworks/; cp -L /opt/homebrew/opt/sdl3/lib/libSDL3.0.dylib $C/Frameworks/libSDL3.dylib; ln -sf libSDL3.dylib $C/Frameworks/libSDL3.0.dylib; chmod u+w $C/Frameworks/*
install_name_tool -id @rpath/libSDL2-2.0.0.dylib $C/Frameworks/libSDL2-2.0.0.dylib 2>/dev/null; install_name_tool -id @rpath/libSDL3.dylib $C/Frameworks/libSDL3.dylib 2>/dev/null
install_name_tool -change /opt/homebrew/opt/sdl2-compat/lib/libSDL2-2.0.0.dylib @executable_path/../Frameworks/libSDL2-2.0.0.dylib $C/MacOS/SideLine 2>/dev/null
I=$(mktemp -d)/i.iconset; mkdir $I; for s in 16 32 128 256 512; do sips -z $s $s assets/icon.png --out $I/icon_${s}x$s.png >/dev/null; sips -z $((s*2)) $((s*2)) assets/icon.png --out $I/icon_${s}x${s}@2x.png >/dev/null; done; iconutil -c icns $I -o $C/Resources/icon.icns
cat > $C/Info.plist <<P
<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict>
<key>CFBundleName</key><string>SideLine</string><key>CFBundleExecutable</key><string>SideLine</string><key>CFBundleIdentifier</key><string>local.sideline.recomp</string>
<key>CFBundlePackageType</key><string>APPL</string><key>CFBundleShortVersionString</key><string>1.1</string><key>CFBundleVersion</key><string>2</string><key>CFBundleIconFile</key><string>icon</string>
<key>NSHighResolutionCapable</key><true/><key>LSMinimumSystemVersion</key><string>27.0</string><key>NSSupportsAutomaticGraphicsSwitching</key><true/></dict></plist>
P
for f in $C/Frameworks/libSDL2*.dylib $C/Frameworks/libSDL3.dylib; do codesign -f -s - $f; done; codesign -f -s - $A; codesign --verify --strict $A && echo signed
