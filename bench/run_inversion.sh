#!/bin/bash
# AI assistance: drafted and revised with Claude (Anthropic); built and run by the author. See README.md.
# Experiment 4 (TABLE III, Section V-D): priority inversion and its fix. Needs root for SCHED_FIFO
# and at least 2 CPUs, so it calls sudo. Each mode is run TRIALS times (default 5).
# Writes results/inversion.csv; the first run's output is saved verbatim in results/evidence/.
source "$(dirname "$0")/common.sh"
[ -x "$BIN/pi_demo" ] || { echo "build first: make" >&2; exit 1; }
TRIALS="${TRIALS:-5}"
OUT="$RES/inversion.csv"
echo "mode,trial,h_wait_s,demo_total_s" > "$OUT"
SUDO=""; [ "$(id -u)" -ne 0 ] && SUDO="sudo"
for mode in none inherit; do
  for t in $(seq 1 "$TRIALS"); do
    txt=$($SUDO "$BIN/pi_demo" $mode) || { echo "pi_demo $mode failed (needs root and >= 2 CPUs)" >&2; exit 1; }
    [ "$t" -eq 1 ] && echo "$txt" > "$RES/evidence/inversion_${mode}.txt"
    echo "$txt" | awk -v m="$mode" -v t="$t" '/^H waited/ { w=$3 } /^H waited/ { for (i=1;i<=NF;i++) if ($i=="took") tot=$(i+1) } END { printf "%s,%s,%s,%s\n", m, t, w, tot }' | sed 's/)$//; s/ s)//' >> "$OUT"
  done
  echo "  mode=$mode: $TRIALS trials done" >&2
done
echo "wrote $OUT" >&2
