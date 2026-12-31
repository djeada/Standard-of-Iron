#!/usr/bin/env bash
# Record a skirmish, replay it from the start and from checkpoints, and require
# every recorded digest to match. Exit 12 from the replay means the simulation is not deterministic.
set -euo pipefail
bin=${SOI_HEADLESS:-build/bin/soi_headless}
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
scenario=${1:-bot_skirmish}
seconds=${2:-120}
launch=(--scenario "$scenario")
if [[ "$scenario" == *.json ]]; then
  launch=(--map "$scenario")
fi
orders=()
if [[ "$scenario" == bot_skirmish ]]; then
  orders+=(--scripted-orders)
  if [[ -z ${2:-} || ${4:-} == --until-victory ]]; then
    orders+=(--until-victory)
  fi
fi
replay="$scratch/match.soireplay"
checkpoint_interval=240
"$bin" "${launch[@]}" --seconds "$seconds" --seed "${3:-7}" "${orders[@]}" \
  --record "$replay" --digest-every 30 --checkpoint-every "$checkpoint_interval" | tee "$scratch/live.log"
# A missing tick count would otherwise be zero in Bash arithmetic, silently
# skipping every checkpoint. Compare the final tick and digest as one pair.
result() {
  sed -n 's/^soi_headless: .* ran \([0-9][0-9]*\) ticks .*; digest \([0-9][0-9]*\);.*/\1 \2/p' "$1"
}
recorded=$(result "$scratch/live.log")
if [[ ! "$recorded" =~ ^[1-9][0-9]*[[:blank:]][0-9]+$ ]]; then
  echo "Expected one recorded match with a positive tick count and digest" >&2
  exit 12
fi
ticks=${recorded%% *}
verified() {
  grep -q '^SOI_HEADLESS_REPLAY: PASS - ' "$1" && [[ "$(result "$1")" == "$recorded" ]]
}

for run in 1 2; do
  "$bin" --replay "$replay" --verify | tee "$scratch/replay-$run.log"
  if ! verified "$scratch/replay-$run.log"; then
    echo "Replay $run did not verify the recorded tick count and digest" >&2
    exit 12
  fi
done

last_checkpoint=$(((ticks - 1) / checkpoint_interval * checkpoint_interval))
middle_checkpoint=$((ticks / 2 / checkpoint_interval * checkpoint_interval))
checkpoints=("$checkpoint_interval")
if ((middle_checkpoint > checkpoint_interval && middle_checkpoint < last_checkpoint)); then
  checkpoints+=("$middle_checkpoint")
fi
if ((last_checkpoint > checkpoint_interval)); then
  checkpoints+=("$last_checkpoint")
fi
for checkpoint in "${checkpoints[@]}"; do
  if ((checkpoint == 0 || checkpoint >= ticks)); then
    continue
  fi
  seek_tick=$((checkpoint + 1))
  "$bin" --replay "$replay" --seek "$seek_tick" --verify | tee "$scratch/seek.log"
  if ! grep -Fxq "soi_headless: sought to tick $seek_tick from checkpoint $checkpoint" "$scratch/seek.log" ||
    ! verified "$scratch/seek.log"; then
    echo "Replay seek from checkpoint $checkpoint did not reproduce the match" >&2
    exit 12
  fi
done
