#!/bin/bash
# AI assistance: drafted and revised with Claude (Anthropic); built and run by the author. See README.md.
# Experiment 3 (TABLE I, Section V-B): reproduce the race. Runs the stress test ATTEMPTS times per
# configuration and records, for every attempt, how many increments were lost (Test A) and how many
# of the 300 rounds admitted more than the limit (Test B). The first attempt's output is saved
# verbatim in results/evidence/.
# Writes results/bug_repro.csv.
source "$(dirname "$0")/common.sh"
[ -x "$BIN/stress" ] || { echo "build first: make" >&2; exit 1; }
OUT="$RES/bug_repro.csv"
echo "lock,window,attempt,test_a_lost,test_a_expected,test_b_bad_rounds,test_b_rounds,test_b_worst_overshoot" > "$OUT"
run() {   # lock window
  local lock=$1 window=$2
  for a in $(seq 1 "$ATTEMPTS"); do
    local txt; txt=$("$BIN/stress" "$lock" 8 300 "$SPIN" "$window")
    [ "$a" -eq 1 ] && echo "$txt" > "$RES/evidence/stress_${lock}_window${window}.txt"
    echo "$txt" | awk -v l="$lock" -v w="$window" -v a="$a" '
      /^Test A/ { for (i=1;i<=NF;i++) { if ($i=="expected") ex=$(i+1); if ($i=="lost") lost=$(i+1) } gsub(",","",ex) }
      /^Test B/ { bad=$6; of=$8; for (i=1;i<=NF;i++) if ($i=="overshoot") ov=$(i+1); gsub(/\)/,"",ov) }
      END { printf "%s,%s,%s,%s,%s,%s,%s,%s\n", l, w, a, lost, ex, bad, of, ov }' >> "$OUT"
  done
  echo "  $lock window=$window: $ATTEMPTS attempts done" >&2
}
for w in 25 0; do run none $w; done        # the broken version, with and without the work between check and update
for l in tas cas two mutex; do run $l 25; done   # the fixed versions
echo "wrote $OUT" >&2
