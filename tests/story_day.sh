#!/bin/sh
# Plays one lesson day of Story Mode: story_day.sh CHEXA_PC DISC STEP SAVES_DIR.
# Passes when the day's last lesson ends and the story goes on to its next step.
# 77 (skipped) without the disc folder.
pc=$1 disc=$2 step=$3 saves=$4
[ -d "$disc" ] || exit 77
line=$(grep "^$step " "$(dirname "$0")/story_days.txt") || { echo "no day at step $step"; exit 1; }
set -- $line
oke=$2 frames=$3
shift 3
args=
for p in "$@"; do args="$args --press ${p%%:*} ${p##*:}"; done
[ "$oke" = sample ] && args="$args --story-oke preset/lecture/oke_lNN_a.bin"
mkdir -p "$saves"
elf=
[ -f "$disc/EBOOT.elf" ] && elf="--elf $disc/EBOOT.elf"
log="$saves/day$step.log"
"$pc" --disc "$disc" $elf --saves "$saves" --startup --mute --skip-movie --fast --shots-only --fixed-step \
    --story-step "$step" --auto-scenes --battle-result win $args --frames "$frames" >"$log" 2>&1
rc=$?
grep -E "^\[lesson\] .* ends |^\[story\] step" "$log"
[ $rc = 0 ] && grep -q "ends the day's lessons" "$log" && grep -q "^\[story\] step $((step + 1)):" "$log"
