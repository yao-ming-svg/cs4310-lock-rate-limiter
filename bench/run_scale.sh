#!/bin/bash
# AI assistance: drafted and revised with Claude (Anthropic); built and run by the author. See README.md.
# Experiment 1 (Fig. 1, Fig. 2, TABLE II): every lock at every thread count, short and long
# critical section. Baseline: pthread_mutex ("mutex"); the naive spinlock is "tas".
# Writes results/scale.csv (summary) and results/raw_scale.csv (one line per run).
source "$(dirname "$0")/common.sh"
OUT="$RES/scale.csv"; RAW="$RES/raw_scale.csv"
"$BIN/bench" --header > "$OUT"
echo "lock,threads,cs_iters,spin_limit,rep,ops_per_s,cpu_us_per_op,vcsw_per_kop,ivcsw_per_kop,fair_min_over_max,lat_p50_ns,lat_p95_ns,lat_p99_ns" > "$RAW"
export BENCH_RAW="$RAW"
for cs in 0 "$LONG_CS"; do
  for t in $THREADS; do
    for lock in tas cas two mutex; do
      echo "== $lock threads=$t cs=$cs" >&2
      "$BIN/bench" $lock "$t" "$cs" "$SECS" "$REPS" "$SPIN" 0 >> "$OUT" || echo "FAILED: $lock $t $cs" >&2
    done
  done
done
echo "wrote $OUT" >&2
