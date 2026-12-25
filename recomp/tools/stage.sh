#!/bin/zsh
# stage.sh aspect stage frames every  (test helper: plays a stage at 4x with autofire and weaving)
K="$(for f in $(seq 2600 60 $3); do echo $f+Space $((f+25))-Space; i=$(( (f/60)%4 )); d=(Up Down Down Up); k=$d[$((i+1))]; echo $((f+26))+$k $((f+50))-$k; done)"
SL_GOD=1 SL_STAGE=$2 SL_FAST=4 ${0:A:h}/play.sh $1 $(($3/60/4+30)) $4 "$K $(($3))+quit"
