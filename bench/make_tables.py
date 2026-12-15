#!/usr/bin/env python3
"""AI assistance: drafted and revised with Claude (Anthropic); see README.md.
Turns the CSVs in results/ into the LaTeX fragments the report includes (docs/report/generated/):
   tab_bug.tex            TABLE I   race reproduction, from bug_repro.csv
   tab_latency_short.tex  TABLE II  latency and context switches, short critical section, from scale.csv
   tab_latency_long.tex             same for the long critical section
   tab_inversion.tex      TABLE III priority inversion, from inversion.csv
   numbers.tex            \\newcommand macros for every number the prose quotes, so the text can never
                          drift from the data
Run by bench/run_all.sh; re-run it after changing any CSV."""
import os
import statistics
from plotlib import *

os.makedirs(GENERATED, exist_ok=True)
WORD = {25: "TwentyFive", 0: "Zero", 1: "One", 2: "Two", 4: "Four", 8: "Eight", 10: "Ten", 16: "Sixteen", 32: "ThirtyTwo",
        100: "Hundred", 1000: "Thousand", 2000: "TwoThousand", 10000: "TenThousand", 100000: "HundredThousand"}
NAME = {"tas": "Tas", "cas": "Cas", "two": "Two", "mutex": "Mutex", "none": "None"}


def sig(v, n=3):
    """n significant figures without scientific notation."""
    if v == 0:
        return "0"
    from math import floor, log10
    d = max(n - 1 - int(floor(log10(abs(v)))), 0)
    return f"{v:.{d}f}"


def write(name, text):
    with open(os.path.join(GENERATED, name), "w") as f:
        f.write(text)
    print("wrote", os.path.join(GENERATED, name))


macros = []


def macro(name, value):
    macros.append(f"\\newcommand{{\\{name}}}{{{value}}}")


# ---------------- TABLE I: bug reproduction ----------------
bug = read_csv("bug_repro.csv")
configs = []
for r in bug:
    key = (r["lock"], int(r["window"]))
    if key not in configs:
        configs.append(key)
lines = [r"\begin{tabular}{@{}llrrrr@{}}", r"\toprule",
         r"lock & window & \multicolumn{2}{c}{Test A (counter)} & \multicolumn{2}{c}{Test B (limit)} \\",
         r"\cmidrule(lr){3-4}\cmidrule(l){5-6}",
         r" & & failed & lost & failed & worst \\", r"\midrule"]
for lock, w in configs:
    rs = [r for r in bug if r["lock"] == lock and int(r["window"]) == w]
    n = len(rs)
    a_fail = sum(1 for r in rs if r["test_a_lost"] > 0)
    b_fail = sum(1 for r in rs if r["test_b_bad_rounds"] > 0)
    lost = statistics.median(r["test_a_lost"] for r in rs)
    worst = max(r["test_b_worst_overshoot"] for r in rs)
    brounds = int(rs[0]["test_b_rounds"])
    b_bad_med = statistics.median(r["test_b_bad_rounds"] for r in rs)
    lines.append(f"{lock} & {w} & {a_fail}/{n} & {int(lost):,} & {b_fail}/{n} & {int(worst)} \\\\".replace(",", r"\,"))
    tag = f"{NAME[lock]}{WORD.get(w, w)}"
    macro(f"BugAFail{tag}", a_fail)
    macro(f"BugBFail{tag}", b_fail)
    macro(f"BugN{tag}", n)
    macro(f"BugALost{tag}", f"{int(lost):,}".replace(",", r"\,"))
    macro(f"BugBBadMed{tag}", sig(b_bad_med))
    macro(f"BugBWorst{tag}", int(worst))
macro("BugBRounds", int(bug[0]["test_b_rounds"]))
lines += [r"\bottomrule", r"\end{tabular}"]
write("tab_bug.tex", "\n".join(lines) + "\n")

# ---------------- TABLE II: latency and context switches ----------------
scale = read_csv("scale.csv")
threads_all = sorted({int(r["threads"]) for r in scale})
levels = [t for t in (1, 8, 32) if t in threads_all] or [threads_all[0], threads_all[len(threads_all) // 2], threads_all[-1]]
long_ = long_cs(scale)
for cs, fname in ((0, "tab_latency_short.tex"), (long_, "tab_latency_long.tex")):
    lines = [r"\begin{tabular}{@{}rlrrrrr@{}}", r"\toprule",
             r"threads & lock & p50 & p95 & p99 & sleeps & fair. \\",
             r" & & ($\mu$s) & ($\mu$s) & ($\mu$s) & /kacq. & \\", r"\midrule"]
    for i, t in enumerate(levels):
        for j, lock in enumerate(LOCKS):
            c = cell(scale, lock, t, cs)
            lines.append(f"{t if j == 0 else ''} & {lock} & {c['lat_p50_ns_median']/1e3:.2f} & {c['lat_p95_ns_median']/1e3:.2f} & "
                         f"{c['lat_p99_ns_median']/1e3:.2f} & {c['vcsw_per_kop_median']:.2f} & {c['fair_min_over_max_median']:.2f} \\\\")
        if i < len(levels) - 1:
            lines.append(r"\addlinespace")
    lines += [r"\bottomrule", r"\end{tabular}"]
    write(fname, "\n".join(lines) + "\n")

# numbers for the prose: every (lock, threads, cs)
for r in scale:
    t, cs = int(r["threads"]), int(r["cs_iters"])
    tag = f"{NAME[r['lock']]}{WORD.get(t, t)}{'Short' if cs == 0 else 'Long'}"
    macro(f"Ops{tag}", sig(r["ops_per_s_median"] / 1e6))                 # M acquisitions/s
    macro(f"OpsMin{tag}", sig(r["ops_per_s_min"] / 1e6))
    macro(f"OpsMax{tag}", sig(r["ops_per_s_max"] / 1e6))
    macro(f"Cpu{tag}", sig(r["cpu_us_per_op_median"]))                   # CPU us per acquisition
    macro(f"Pfifty{tag}", f"{r['lat_p50_ns_median'] / 1e3:.3f}")             # us
    macro(f"Pninetyfive{tag}", sig(r["lat_p95_ns_median"] / 1e3))
    macro(f"Pninetynine{tag}", sig(r["lat_p99_ns_median"] / 1e3))
    macro(f"Sleeps{tag}", sig(r["vcsw_per_kop_median"], 2))
    macro(f"Preempts{tag}", sig(r["ivcsw_per_kop_median"], 2))
    macro(f"Fair{tag}", f"{r['fair_min_over_max_median']:.2f}")
    macro(f"CpuSecs{tag}", sig(r["cpu_s_median"]))

# ---------------- sweep numbers ----------------
sweep = read_csv("sweep_N.csv")
for r in sweep:
    cs = int(r["cs_iters"])
    tag = f"{WORD.get(int(r['spin_limit']), int(r['spin_limit']))}{'Short' if cs == 0 else 'Long'}"
    macro(f"SweepOps{tag}", sig(r["ops_per_s_median"] / 1e6, 3))
    macro(f"SweepOpsK{tag}", sig(r["ops_per_s_median"] / 1e3, 3))
    macro(f"SweepCpu{tag}", sig(r["cpu_us_per_op_median"]))
    macro(f"SweepSleeps{tag}", sig(r["vcsw_per_kop_median"]))

# ---------------- TABLE III: priority inversion ----------------
inv = read_csv("inversion.csv")
lines = [r"\begin{tabular}{@{}lrrrr@{}}", r"\toprule",
         r"mode & runs & median (s) & min (s) & max (s) \\", r"\midrule"]
for mode, label in (("none", "no donation"), ("inherit", "priority inheritance")):
    ws = [r["h_wait_s"] for r in inv if r["mode"] == mode]
    lines.append(f"{label} & {len(ws)} & {statistics.median(ws):.3f} & {min(ws):.3f} & {max(ws):.3f} \\\\")
    macro(f"Inv{mode.capitalize()}Med", f"{statistics.median(ws):.3f}")
    macro(f"Inv{mode.capitalize()}Min", f"{min(ws):.3f}")
    macro(f"Inv{mode.capitalize()}Max", f"{max(ws):.3f}")
    macro(f"Inv{mode.capitalize()}N", len(ws))
lines += [r"\bottomrule", r"\end{tabular}"]
write("tab_inversion.tex", "\n".join(lines) + "\n")

# ---------------- derived quantities quoted in the prose ----------------
def ops(lock, t, cs):
    return cell(scale, lock, t, cs)["ops_per_s_median"]


def ratio(name, a, b, digits=3):
    macro(name, sig(a / b, digits))


P = logical_cpus() or 0
macro("NCpu", P)
LONG = long_
# throughput collapse from 1 thread to 8 and 32 threads, short critical section
for lk in ("tas", "cas", "two"):
    ratio(f"XDrop{NAME[lk]}EightShort", ops(lk, 1, 0), ops(lk, 8, 0), 2)
ratio("XDropTasThirtyTwoShort", ops("tas", 1, 0), ops("tas", 32, 0), 3)
ratio("XCpuGrowTasEightShort", cell(scale, "tas", 8, 0)["cpu_us_per_op_median"], cell(scale, "tas", 1, 0)["cpu_us_per_op_median"], 3)
ratio("XTasOverTwoOneShort", ops("tas", 1, 0), ops("two", 1, 0), 2)
ratio("XTasOverMutexOneShort", ops("tas", 1, 0), ops("mutex", 1, 0), 2)
# the baseline against the hand-built locks, short critical section
for t in (4, 8, 16, 32):
    ratio(f"XMutexOverTas{WORD[t]}Short", ops("mutex", t, 0), ops("tas", t, 0), 2)
    ratio(f"XMutexOverCas{WORD[t]}Short", ops("mutex", t, 0), ops("cas", t, 0), 2)
    ratio(f"XMutexOverTwo{WORD[t]}Short", ops("mutex", t, 0), ops("two", t, 0), 2)
ratio("XTwoOverTasThirtyTwoShort", ops("two", 32, 0), ops("tas", 32, 0), 2)
ratio("XTwoOverCasThirtyTwoShort", ops("two", 32, 0), ops("cas", 32, 0), 2)
# long critical section
ratio("XTasOverMutexTwoLong", ops("tas", 2, LONG), ops("mutex", 2, LONG), 2)
ratio("XCasOverMutexEightLong", ops("cas", 8, LONG), ops("mutex", 8, LONG), 2)
ratio("XCasOverTwoEightLong", ops("cas", 8, LONG), ops("two", 8, LONG), 2)
ratio("XMutexOverTasThirtyTwoLong", ops("mutex", 32, LONG), ops("tas", 32, LONG), 2)
ratio("XMutexOverTwoThirtyTwoLong", ops("mutex", 32, LONG), ops("two", 32, LONG), 2)
macro("SleepPctMutexTwoLong", sig(cell(scale, "mutex", 2, LONG)["vcsw_per_kop_median"] / 10, 3))
macro("SleepPctMutexFourShort", sig(cell(scale, "mutex", 4, 0)["vcsw_per_kop_median"] / 10, 2))
# latency tails
for lk in ("tas", "cas"):
    c = cell(scale, lk, 32, 0)
    macro(f"PnnMsThirtyTwoShort{NAME[lk]}", sig(c["lat_p99_ns_median"] / 1e6, 3))          # ms
    ratio(f"XTailMedian{NAME[lk]}ThirtyTwoShort", c["lat_p99_ns_median"], c["lat_p50_ns_median"], 3)
# equation (1): cpu per acquisition = min(n, P) / X for locks that never sleep
for lk, t in (("tas", 8), ("tas", 32), ("two", 8), ("mutex", 8)):
    pred = min(t, P) / ops(lk, t, 0) * 1e6
    macro(f"PredCpu{NAME[lk]}{WORD[t]}Short", sig(pred, 3))
# spin-limit sweep, 8 threads
def sw(n, cs):
    return next(r for r in sweep if int(r["spin_limit"]) == n and int(r["cs_iters"]) == cs)["ops_per_s_median"]
for cs, tag in ((0, "Short"), (LONG, "Long")):
    ns_ = sorted({int(r["spin_limit"]) for r in sweep})
    best = max(sw(n, cs) for n in ns_)
    ratio(f"XSweepBestOverZero{tag}", best, sw(0, cs), 3)
    macro(f"SweepBestN{tag}", next(n for n in ns_ if sw(n, cs) == best))
ratio("XSweepHundredThousandOverCasLong", sw(100000, LONG), ops("cas", 8, LONG), 3)
ratio("XSweepHundredThousandOverMutexLong", sw(100000, LONG), ops("mutex", 8, LONG), 2)
ratio("XMutexOverSweepBestShort", ops("mutex", 8, 0), max(sw(n, 0) for n in {int(r["spin_limit"]) for r in sweep}), 2)
# cost of ONE sleep on the critical path, a crude estimate from the spin-limit sweep at N = 0 (every acquisition
# sleeps, so every sleep is on the critical path):
#   (time per acquisition at N=0 - time per acquisition when it (almost) never sleeps) / (sleeps per acquisition)
for cs, tag in ((0, "Short"), (LONG, "Long")):
    ref = next(r for r in sweep if int(r["spin_limit"]) == 100000 and int(r["cs_iters"]) == cs)
    r0 = next(r for r in sweep if int(r["spin_limit"]) == 0 and int(r["cs_iters"]) == cs)
    dt = 1 / r0["ops_per_s_median"] - 1 / ref["ops_per_s_median"]
    ds = (r0["vcsw_per_kop_median"] - ref["vcsw_per_kop_median"]) / 1000
    macro(f"SleepCostTwoZero{tag}", sig(dt / ds * 1e6, 2))                # microseconds
mx, tx = cell(scale, "mutex", 2, LONG), cell(scale, "tas", 2, LONG)
macro("SleepCostMutex", sig((1 / mx["ops_per_s_median"] - 1 / tx["ops_per_s_median"]) / (mx["vcsw_per_kop_median"] / 1000) * 1e6, 2))
macro("HoldUsLong", sig(1e6 / ops("tas", 1, LONG), 2))                 # one long critical section, microseconds
# race
nn = [r for r in bug if r["lock"] == "none" and int(r["window"]) == 25]
macro("BugLostPctNoneTwentyFive", sig(100 * statistics.median(r["test_a_lost"] / r["test_a_expected"] for r in nn), 2))
macro("BugBBadMedNoneTwentyFiveExact", sig(statistics.median(r["test_b_bad_rounds"] for r in nn), 4))
macro("BugBBadMinNoneTwentyFive", int(min(r["test_b_bad_rounds"] for r in nn)))
macro("BugBBadMaxNoneTwentyFive", int(max(r["test_b_bad_rounds"] for r in nn)))
nz = [r for r in bug if r["lock"] == "none" and int(r["window"]) == 0]
macro("BugBBadTotalNoneZero", int(sum(r["test_b_bad_rounds"] for r in nz)))
macro("BugBRoundsTotalNoneZero", int(sum(r["test_b_rounds"] for r in nz)))
macro("BugAttemptsFixedTotal", sum(1 for r in bug if r["lock"] != "none"))
macro("BugFixedFailures", sum(1 for r in bug if r["lock"] != "none" and (r["test_a_lost"] > 0 or r["test_b_bad_rounds"] > 0)))
ratio("XInvRatio", statistics.median(r["h_wait_s"] for r in inv if r["mode"] == "none"),
      statistics.median(r["h_wait_s"] for r in inv if r["mode"] == "inherit"), 3)
# size of the code base
def loc(paths):
    import glob
    n = 0
    for p in paths:
        for f in glob.glob(os.path.join(ROOT, p)):
            with open(f) as fh:
                n += sum(1 for _ in fh)
    return n
macro("LocC", loc(["src/*.c", "src/*.h"]))
macro("LocLockOnly", loc(["src/lock.c", "src/lock.h"]))
macro("LocScripts", loc(["bench/*.sh", "bench/*.py", "tests/*.sh"]))
macro("NRunsPerCell", int(scale[0]["reps"]))
macro("RunSecs", sig(float(scale[0]["secs"]), 2))

write("numbers.tex", "% generated by bench/make_tables.py from results/*.csv -- do not edit\n" + "\n".join(macros) + "\n")
