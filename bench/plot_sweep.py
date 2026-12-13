#!/usr/bin/env python3
"""AI assistance: drafted and revised with Claude (Anthropic); see README.md.
Fig. 3: the two-phase lock's throughput as its spin limit N varies (8 threads), against the
compare&swap spinlock and the pthread mutex at the same thread count and critical section.
Inputs: results/sweep_N.csv (bench/run_sweep.sh) and results/scale.csv (bench/run_scale.sh).
Output: docs/figures/sweep.pdf. N = 0 (never spin) is drawn at x = 1 and labelled 0."""
from plotlib import *

sweep = read_csv("sweep_N.csv")
scale = read_csv("scale.csv")
long_ = long_cs(sweep)
T = 8
plt = style()
fig, axes = plt.subplots(2, 1, figsize=(3.45, 3.4), sharex=True)
ns = sorted({int(r["spin_limit"]) for r in sweep})
xs = [max(n, 1) for n in ns]
for ax, cs, title in ((axes[0], 0, "(a) short critical section"),
                      (axes[1], long_, f"(b) long critical section ({long_} iterations)")):
    pts = [next(r for r in sweep if int(r["spin_limit"]) == n and int(r["cs_iters"]) == cs) for n in ns]
    med = [p["ops_per_s_median"] / 1e6 for p in pts]
    lo = [p["ops_per_s_min"] / 1e6 for p in pts]
    hi = [p["ops_per_s_max"] / 1e6 for p in pts]
    ax.errorbar(xs, med, yerr=[[m - l for m, l in zip(med, lo)], [h - m for m, h in zip(med, hi)]],
                color=COLOR["two"], marker=MARK["two"], linestyle="-", capsize=1.5, elinewidth=0.6,
                label="two-phase")
    for lock in ("cas", "mutex"):
        base = cell(scale, lock, T, cs)["ops_per_s_median"] / 1e6
        ax.axhline(base, color=COLOR[lock], linestyle=DASH[lock], linewidth=0.9, label=LABEL[lock] + f" ({T} threads)")
    ax.set_xscale("log")
    ax.set_yscale("log")
    ax.set_ylabel("throughput (M acq./s)")
    ax.set_title(title, loc="left")
    ax.grid(True, which="major")
    fmt_log_y(ax)
dec = [n for n in ns if n in (0, 10, 100, 1000, 10000, 100000)]
axes[1].set_xticks([max(n, 1) for n in dec])
axes[1].set_xticklabels([str(n) for n in dec])
axes[1].minorticks_off()
axes[1].set_xlabel("spin limit N (attempts before sleeping)")
top_legend(fig, axes[0], ncol=2)
fig.tight_layout(h_pad=0.6, rect=(0, 0, 1, 0.9))
save(fig, "sweep.pdf")
