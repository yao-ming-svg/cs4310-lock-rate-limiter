"""AI assistance: drafted and revised with Claude (Anthropic); see README.md.
Shared helpers for the plot and table scripts: read the CSVs in results/, common style.
Directories can be overridden for testing:  RESULTS_DIR, FIGURES_DIR, GENERATED_DIR."""
import csv
import os
import re

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
RESULTS = os.environ.get("RESULTS_DIR", os.path.join(ROOT, "results"))
FIGURES = os.environ.get("FIGURES_DIR", os.path.join(ROOT, "docs", "figures"))
GENERATED = os.environ.get("GENERATED_DIR", os.path.join(ROOT, "docs", "report", "generated"))

LOCKS = ["tas", "cas", "two", "mutex"]
LABEL = {"tas": "test&set", "cas": "compare&swap", "two": "two-phase (N=2000)", "mutex": "pthread mutex"}
# Okabe-Ito colours (readable with colour-vision deficiency) plus distinct markers/dashes for greyscale
COLOR = {"tas": "#D55E00", "cas": "#0072B2", "two": "#009E73", "mutex": "#000000"}
MARK = {"tas": "o", "cas": "s", "two": "^", "mutex": "D"}
DASH = {"tas": "-", "cas": "--", "two": "-.", "mutex": ":"}


def read_csv(name):
    path = os.path.join(RESULTS, name)
    with open(path, newline="") as f:
        rows = list(csv.DictReader(f))
    for r in rows:
        for k, v in list(r.items()):
            if k in ("lock", "check", "mode"):
                continue
            try:
                r[k] = float(v)
            except (TypeError, ValueError):
                pass
    return rows


def cell(rows, lock, threads, cs):
    for r in rows:
        if r["lock"] == lock and int(r["threads"]) == threads and int(r["cs_iters"]) == cs:
            return r
    raise KeyError((lock, threads, cs))


def machine():
    """Parse results/machine.txt into a dict."""
    d = {}
    with open(os.path.join(RESULTS, "machine.txt")) as f:
        for line in f:
            if ":" in line:
                k, v = line.split(":", 1)
                d[k.strip()] = v.strip()
    return d


def logical_cpus():
    try:
        return int(machine()["logical cpus"])
    except (KeyError, ValueError, OSError):
        return None


def long_cs(rows):
    return int(max(r["cs_iters"] for r in rows))


def style():
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    plt.rcParams.update({
        "font.family": "serif",
        "font.serif": ["Times New Roman", "Liberation Serif", "Nimbus Roman", "DejaVu Serif"],
        "font.size": 8, "axes.labelsize": 8, "axes.titlesize": 8,
        "xtick.labelsize": 8, "ytick.labelsize": 8, "legend.fontsize": 8,
        "pdf.fonttype": 42, "ps.fonttype": 42,           # embed real fonts, keep text as text
        "axes.linewidth": 0.6, "lines.linewidth": 1.1, "lines.markersize": 3.5,
        "grid.linewidth": 0.3, "grid.alpha": 0.5,
    })
    return plt


def save(fig, name):
    os.makedirs(FIGURES, exist_ok=True)
    path = os.path.join(FIGURES, name)
    fig.savefig(path, bbox_inches="tight", pad_inches=0.02)   # vector PDF
    print("wrote", path)


def fmt_log_y(ax):
    """Plain decimal tick labels (0.1, 0.2, 0.5, 1, 2, 5 ...) on a log axis instead of 2x10^-1."""
    from matplotlib.ticker import FuncFormatter, LogLocator, NullFormatter
    lo, hi = ax.get_ylim()
    subs = (1,) if hi / lo > 1e4 else (1, 2, 5)          # fewer ticks when the axis spans many decades
    ax.yaxis.set_major_locator(LogLocator(base=10, subs=subs))
    ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:g}"))
    ax.yaxis.set_minor_formatter(NullFormatter())


def top_legend(fig, ax, ncol=2):
    """One legend above the plots so it never covers data."""
    h, l = ax.get_legend_handles_labels()
    fig.legend(h, l, loc="upper center", ncol=ncol, frameon=False, handlelength=2.4,
               columnspacing=1.0, borderaxespad=0.0)
