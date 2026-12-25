#!/bin/zsh
# headless run: run_test.sh aspect seconds "keys" every
R=${0:A:h:h}; S=${SCRATCH:-/tmp/sideline}/$TAG; mkdir -p $S; rm -rf $S/shots; mkdir -p $S/shots
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=${AUD:-dummy} SL_DATA=$R/data SL_SAVE=$R/save SL_TRACE=${TR:-1} SL_AUDIOLOG=1 SL_SHOTS=$S/shots SL_EVERY=${4:-60} SL_KEYS="$3"
perl -e 'alarm shift; exec @ARGV' $2 $R/build/sideline --aspect $1 > $S/out.log 2>&1; echo rc $?; wc -l $S/out.log; ls $S/shots | wc -l
