#!/bin/bash
# AI assistance: drafted and revised with Claude (Anthropic); built and run by the author. See README.md.
# Regenerates every number, table and figure in the report. About 15 minutes at the default
# settings (2 s runs, 5 runs per cell). Close other programs and plug in the laptop first.
#   bench/run_all.sh            everything
#   QUICK=1 bench/run_all.sh    smoke test of the whole pipeline (about 2 minutes, NOT for the report)
# Needs: gcc, make, python3 with matplotlib, and sudo for the priority-inversion experiment.
cd "$(dirname "$0")/.." || exit 1
if [ -n "$QUICK" ]; then export SECS=0.3 REPS=2 ATTEMPTS=3 TRIALS=2; echo "QUICK mode: results are not publishable" >&2; fi
set -eo pipefail
python3 -c 'import matplotlib' 2>/dev/null || { echo "matplotlib is missing. Install it first: sudo apt install python3-matplotlib   (or: pip install matplotlib)" >&2; exit 1; }
R="${RESULTS_DIR:-results}"
mkdir -p "$R/evidence"
make clean
make 2>&1 | tee "$R/evidence/build.txt"      # the log shows the -Wall -Wextra build is warning-free
bench/machine.sh
tests/run_tests.sh | tee "$R/evidence/tests.txt"
bench/run_bug.sh
bench/run_inversion.sh
bench/run_scale.sh
bench/run_sweep.sh
python3 bench/plot_scale.py
python3 bench/plot_latency.py
python3 bench/plot_sweep.py
python3 bench/make_tables.py
echo "done. Figures: docs/figures/  Tables and numbers: docs/report/generated/" >&2
