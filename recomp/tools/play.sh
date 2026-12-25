#!/bin/zsh
# play.sh aspect seconds every "more keys"
K=""; for f in 700 900 1200 1500 1800 2200 2400; do K="$K $f+Return $((f+5))-Return"; done
${0:A:h}/run_test.sh $1 $2 "$K $4" $3
