# Sourced by the other bench scripts. Settings can be overridden from the environment:
# AI assistance: drafted and revised with Claude (Anthropic); built and run by the author. See README.md.
#   SECS=2 REPS=5 THREADS="1 2 4 8 16 32" LONG_CS=2000 SPIN=2000 ATTEMPTS=20
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN="$ROOT/build"
RES="${RESULTS_DIR:-$ROOT/results}"
SECS="${SECS:-2}"
REPS="${REPS:-5}"
THREADS="${THREADS:-1 2 4 8 16 32}"
LONG_CS="${LONG_CS:-2000}"     # loop iterations inside the lock for the "long" critical section
SPIN="${SPIN:-2000}"           # two-phase lock: spin attempts before it blocks
ATTEMPTS="${ATTEMPTS:-20}"     # bug reproduction: how many times each stress run is repeated
mkdir -p "$RES" "$RES/evidence"
[ -x "$BIN/bench" ] || { echo "build first: make" >&2; exit 1; }
