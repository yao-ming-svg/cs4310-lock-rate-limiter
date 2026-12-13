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
WORD = {0: "Zero", 1: "One", 2: "Two", 4: "Four", 8: "Eight", 10: "Ten", 16: "Sixteen", 32: "ThirtyTwo",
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
    macro(f"BugBRounds", brounds)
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
    macro(f"Pfifty{tag}", sig(r["lat_p50_ns_median"] / 1e3))             # us
    macro(f"Pninetyfive{tag}", sig(r["lat_p95_ns_median"] / 1e3))
    macro(f"Pninetynine{tag}", sig(r["lat_p99_ns_median"] / 1e3))
    macro(f"Sleeps{tag}", sig(r["vcsw_per_kop_median"]))
    macro(f"Preempts{tag}", sig(r["ivcsw_per_kop_median"]))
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

write("numbers.tex", "% generated by bench/make_tables.py from results/*.csv -- do not edit\n" + "\n".join(macros) + "\n")
