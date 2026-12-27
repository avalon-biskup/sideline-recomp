#!/bin/zsh
# Packs the three finished builds for a GitHub release into dist/release, each with recomplauncher.json at its top.
# Run bundle.sh, build_win.sh and build_linux.sh first.
set -e
cd ${0:A:h:h}; [[ -f tools/local.sh ]] && source tools/local.sh; D=$PWD/dist
M=${DEST_MACOS:-$D}/SideLine.app; W=${DEST_WINDOWS:-$D}/SideLine-Windows; L=${DEST_LINUX:-$D}/SideLine-x86_64.AppImage
V=$(plutil -extract CFBundleShortVersionString raw $M/Contents/Info.plist); O=$D/release; rm -rf $O; mkdir -p $O; T=$(mktemp -d)
cp ../recomplauncher.json $T/; ditto --norsrc --noextattr $M $T/SideLine.app; codesign --verify --strict $T/SideLine.app
(cd $T && zip -qry -9 $O/SideLine-$V-macos-arm64.zip SideLine.app recomplauncher.json)
cmp ../recomplauncher.json $W/recomplauncher.json; (cd ${W:h} && zip -qr -9 $O/SideLine-$V-windows-x64.zip ${W:t})
cp $L $O/SideLine-$V-linux-x86_64.AppImage; rm -rf $T; ls -l $O
