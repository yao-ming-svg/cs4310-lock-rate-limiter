#!/bin/bash
# AI assistance: drafted and revised with Claude (Anthropic); built and run by the author. See README.md.
# Experiment 2 (Fig. 3): the two-phase lock with its spin limit N varied, 8 threads, short and
# long critical section. N = 0 means "never spin, always sleep".
# Writes results/sweep_N.csv and results/raw_sweep_N.csv.
source "$(dirname "$0")/common.sh"
OUT="$RES/sweep_N.csv"; RAW="$RES/raw_sweep_N.csv"
"$BIN/bench" --header > "$OUT"
echo "lock,threads,cs_iters,spin_limit,rep,ops_per_s,cpu_us_per_op,vcsw_per_kop,ivcsw_per_kop,fair_min_over_max,lat_p50_ns,lat_p95_ns,lat_p99_ns" > "$RAW"
export BENCH_RAW="$RAW"
for cs in 0 "$LONG_CS"; do
  for n in 0 10 100 1000 2000 10000 100000; do
    echo "== two N=$n cs=$cs (8 threads)" >&2
    "$BIN/bench" two 8 "$cs" "$SECS" "$REPS" "$n" 0 >> "$OUT" || echo "FAILED: sweep $n $cs" >&2
  done
done
echo "wrote $OUT" >&2
