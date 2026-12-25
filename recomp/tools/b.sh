#!/bin/zsh
cd ${0:A:h:h}; python3 tools/recomp.py orig/MAIN.EXE gen src/hooks.txt | tail -1 ; cp gen/image.bin data/ && ninja -C build 2>&1 | grep -E 'error|FAILED'
