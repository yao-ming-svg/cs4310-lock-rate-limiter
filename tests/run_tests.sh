#!/bin/bash
# AI assistance: drafted and revised with Claude (Anthropic); built and run by the author. See README.md.
# Correctness tests. One command:   make test     (or  tests/run_tests.sh)
# Takes about a minute. Exit status 0 only if every test behaves as expected.
#
#   1. each FIXED lock (tas, cas, two, mutex) passes both stress tests at 8 threads
#   2. the two-phase lock also passes with MORE threads than CPUs (blocking path exercised)
#   3. the BROKEN version ("none") must FAIL Test A -- a test that cannot fail proves nothing
#   4. the benchmark's own mutual-exclusion check (counter == acquisitions) holds for every lock
#   5. bad arguments are rejected with exit status 2, not a crash
cd "$(dirname "$0")/.." || exit 1
B=build
[ -x $B/stress ] && [ -x $B/bench ] || { echo "build first: make"; exit 1; }

pass=0; fail=0
ok()  { echo "  PASS  $1"; pass=$((pass+1)); }
bad() { echo "  FAIL  $1"; fail=$((fail+1)); }

echo "== 1. fixed locks pass both stress tests (8 threads, 100 rounds)"
for l in tas cas two mutex; do
  if $B/stress $l 8 100 2000 25 >/dev/null; then ok "stress $l"; else bad "stress $l"; fi
done

echo "== 2. blocking path under oversubscription (32 threads)"
if $B/stress two 32 20 100 25 >/dev/null; then ok "stress two, 32 threads, spin limit 100"; else bad "stress two, 32 threads"; fi
if $B/stress two 8 50 0 25 >/dev/null; then ok "stress two, spin limit 0 (always sleeps)"; else bad "stress two, spin limit 0"; fi

echo "== 3. the broken version must fail"
out=$($B/stress none 8 50 2000 25); rc=$?
if [ $rc -eq 1 ] && echo "$out" | grep -q "Test A.*FAIL"; then ok "stress none fails Test A (as it must)"; else bad "stress none did not fail Test A"; fi

echo "== 4. benchmark mutual-exclusion check"
for l in tas cas two mutex; do
  line=$($B/bench $l 4 0 0.2 2 2>/dev/null)
  if [ $? -eq 0 ] && echo "$line" | grep -q ",ok$"; then ok "bench $l counter == acquisitions"; else bad "bench $l"; fi
done

echo "== 5. argument checking"
$B/stress bogus >/dev/null 2>&1;      [ $? -eq 2 ] && ok "unknown lock rejected" || bad "unknown lock not rejected"
$B/bench none 4 0 >/dev/null 2>&1;    [ $? -eq 2 ] && ok "bench refuses the broken lock" || bad "bench accepted 'none'"
$B/bench tas 0 0 >/dev/null 2>&1;     [ $? -eq 2 ] && ok "zero threads rejected" || bad "zero threads accepted"

echo
echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
