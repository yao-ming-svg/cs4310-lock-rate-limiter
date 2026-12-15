# Hand-built locks for an API rate limiter

CS 4310 (Operating Systems) final project, Cal Poly Pomona. Solo project by Yiming Lu.

## What this project is

An API gateway admits at most *L* requests per customer per minute. The check
(`if admitted < L`) and the update (`admitted++`) must be one indivisible step, or concurrent
requests all pass the check and the customer gets more than *L*. This repository builds the lock
that makes that step atomic **three ways**, from C11 atomics and pthreads only, and measures them
against `pthread_mutex_t`:

| name    | lock |
|---------|------|
| `tas`   | test&set spinlock (`atomic_flag_test_and_set`) |
| `cas`   | compare&swap spinlock (`atomic_compare_exchange_weak`) |
| `two`   | two-phase lock: spin up to *N* times, then sleep on a condition variable |
| `mutex` | baseline: `pthread_mutex_t` (not hand-built) |
| `none`  | no lock. This is the deliberately **broken** version that demonstrates the race |

It also contains a priority-inversion demo (three `SCHED_FIFO` threads) and its fix with
`PTHREAD_PRIO_INHERIT`. The report (`docs/`) explains the design and every measurement.

## Prerequisites

Built and tested with these versions; nearby versions should work.

* Linux on x86-64 (author's machine: WSL2, kernel 6.18.x). `pthread_barrier_t` and `SCHED_FIFO` are Linux features used here
* GCC with C11 and `<stdatomic.h>` (tested: 15.2.0 and 13.3.0), GNU Make 4.x, Bash 5.x
* Python 3.9+ with matplotlib 3.5+ (`sudo apt install python3-matplotlib`), only to redraw the figures and tables
* `sudo`, at least 2 CPUs, for the priority-inversion demo (real-time priorities need root)
* To rebuild the report PDF: `pdflatex` and `bibtex` (TeX Live 2022 or later) with `IEEEtran`

## Build

```
git clone https://github.com/yao-ming-svg/cs4310-lock-rate-limiter.git
cd cs4310-lock-rate-limiter
make            # compiles with -std=c11 -O2 -Wall -Wextra -pthread; produces no warnings
```

Binaries go to `build/`: `stress`, `bench`, `pi_demo`.

## Run

```
make test                          # correctness tests, about a minute; prints "N passed, 0 failed"

build/stress none                  # the BROKEN version: both tests FAIL (exit status 1)
build/stress tas                   # fixed: both tests PASS (also: cas, two, mutex)
build/stress LOCK [THREADS=8] [ROUNDS=300] [SPIN_LIMIT=2000] [WINDOW=25]

build/bench cas 8 0                # one benchmark cell: lock, threads, critical-section size
build/bench LOCK THREADS CS_ITERS [SECONDS=2] [REPS=5] [SPIN_LIMIT=2000]
build/bench --header               # CSV column names

sudo build/pi_demo none            # priority inversion: H waits about 0.7 s
sudo build/pi_demo inherit         # the fix:            H waits about 0.2 s
```

`stress` Test A is a plain shared counter; Test B is the rate-limiter's check-then-act.
`WINDOW` is the work between the check and the update (0 = none). See the header comments in `src/`.

## Reproduce the paper's results

Every number, table and figure in the report comes from one command:

```
make reproduce        # same as bench/run_all.sh; about 15 minutes; asks for sudo once
```

Close other programs and plug the laptop in first: the results are only comparable on an idle
machine. The script runs, in order: `bench/machine.sh` (describes the machine), `tests/run_tests.sh`,
`bench/run_bug.sh` (the race, 20 attempts per configuration), `bench/run_inversion.sh`,
`bench/run_scale.sh` (every lock x 1..32 threads x short/long critical section, 5 runs per cell),
`bench/run_sweep.sh` (spin limit *N* sweep), then the plot scripts and `bench/make_tables.py`.
Raw per-run data is written to `results/`; figures to `docs/figures/`; LaTeX tables and number
macros to `docs/report/generated/`.

| figure / table | data produced by | drawn by |
|---|---|---|
| Fig. 1 throughput vs threads | `bench/run_scale.sh` | `bench/plot_scale.py` |
| Fig. 2 acquire latency vs threads | `bench/run_scale.sh` | `bench/plot_latency.py` |
| Fig. 3 spin limit sweep | `bench/run_sweep.sh` | `bench/plot_sweep.py` |
| TABLE I race reproduction | `bench/run_bug.sh` | `bench/make_tables.py` |
| TABLE II latency / context switches | `bench/run_scale.sh` | `bench/make_tables.py` |
| TABLE III priority inversion | `bench/run_inversion.sh` | `bench/make_tables.py` |

`make plots` redraws the figures and tables from the CSVs already in `results/` without re-measuring.
`QUICK=1 make reproduce` runs the whole pipeline in about two minutes as a smoke test; its numbers
are not publishable. Settings (`SECS`, `REPS`, `THREADS`, `ATTEMPTS`, `RESULTS_DIR`) can be overridden
from the environment; see `bench/common.sh`.

### Build the report

The paper is in `docs/report/` (IEEEtran, `report.tex`); the finished PDF is `docs/CS4310_Final_YimingLu.pdf`. To rebuild it you need TeX Live with `fvextra`, `booktabs`, `tikz`, `cite` and `url`, then:

    cd docs/report && pdflatex report && bibtex report && pdflatex report && pdflatex report

`docs/report/generated/` is written by `bench/make_tables.py` from `results/*.csv`. `IEEEtran.cls` and `IEEEtran.bst` are the standard IEEE class and style files (Michael Shell), not our code.

## Repository layout

```
src/        lock.c lock.h (the locks)  stress.c (race demo)  bench.c  pi_demo.c
tests/      run_tests.sh               correctness tests: make test
bench/      run_*.sh                   experiments       plot_*.py, make_tables.py   figures and tables
results/    *.csv, machine.txt         raw output of the author's runs; evidence/ holds verbatim program output
docs/       figures/, report/          figures used in the report, and the report itself
```

## Credits and attribution

* **Generative AI.** Claude was used in this project. It was used to fix and correct code. It was used to course correct tests when hitting roadblocks. It was also used to help draft and revise the text of this report. I built the code, ran every measurement on my own machine, and am responsible for the content (`results/machine.txt`).
* **Commit history.** Solo project. The commits were created when the code was assembled into this
  repository; earlier iterations were developed locally and are not in the history.
* **IEEEtran** (`docs/report/IEEEtran.cls`, `IEEEtran.bst`) is the unmodified IEEE conference template by
  Michael Shell, distributed under the LaTeX Project Public License.
* No third-party libraries are used: C11 atomics and POSIX threads only.

## License

MIT, see `LICENSE`.
