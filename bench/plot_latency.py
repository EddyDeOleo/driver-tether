"""Latency-over-time plots for DriverTether hang runs (failfast, replay).

Downloads bench/data/demo-{failfast,replay}.csv from the guest via scp
(unless --no-download), then writes one two-panel figure per run (full
run + fault zoom) and a 2x2 failfast-vs-replay comparison figure.
PNGs go to bench/plots/.

No fault-injection timestamp is stored in the CSVs, so the fault window
is DERIVED from the data (calls slower than FAULT_MS); legends say so.
Error markers are labeled from the raw errno via the README "Error
semantics" table; unknown errnos print as "unmapped errno N".
"""
import argparse
import csv
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "data")
PLOTS = os.path.join(HERE, "plots")
GUEST = "root@127.0.0.1:/tmp/demo-{}.csv"
KEY = r"C:\Users\User\.ssh\id_ed25519"
TITLE_ENV = "QNX 8.0 x86_64 - QEMU 11.1.0 TCG"
BUDGET_MS = 500.0
FAULT_MS = 20.0  # rows above this belong to the fault window (derived)
ZOOM_PAD_S = 0.3  # seconds around the slow-call span in the zoom panel

# Raw errno -> short label, from the README "Error semantics" table.
ERRNO_LABEL = {
    11: "EAGAIN: rejected during recovery",
    260: "ETIMEDOUT: attempt/budget exceeded",
    5: "EIO: backend failed",
    22: "EINVAL: invalid input",
    25: "ENOTTY: unknown devctl",
}

TITLE_PT = 16
LABEL_PT = 12


def fetch(name):
    local = os.path.join(DATA, "demo-%s.csv" % name)
    cmd = ["scp", "-P", "2222", "-i", KEY,
           "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=NUL",
           GUEST.format(name), local]
    print("fetch: %s" % " ".join(cmd))
    subprocess.run(cmd, check=True)
    return local


def load(path):
    """Return (xs_s, ys_ms, rcs). xs are wall seconds from run start."""
    xs, ys, rcs = [], [], []
    with open(path, newline="") as f:
        for row in csv.reader(f):
            t0, el, rc = int(row[1]), int(row[2]), int(row[3])
            xs.append(t0)
            ys.append(el / 1e6)
            rcs.append(rc)
    x0 = xs[0]
    xs = [(t - x0) / 1e9 for t in xs]
    return xs, ys, rcs


def fault_span(xs, ys):
    """(first, last) x of calls slower than FAULT_MS, or None."""
    idx = [i for i, y in enumerate(ys) if y > FAULT_MS]
    if not idx:
        return None
    return xs[idx[0]], xs[idx[-1]]


def base_style(ax):
    ax.set_xlabel("wall time (s)", fontsize=LABEL_PT)
    ax.grid(True, alpha=0.3)
    ax.tick_params(labelsize=11)


def full_panel(ax, xs, ys, rcs):
    base_style(ax)
    ax.set_ylabel("per-call latency (ms)", fontsize=LABEL_PT)
    ax.plot(xs, ys, lw=0.7, label="per-call latency")
    ex = [x for x, rc in zip(xs, rcs) if rc != 0]
    ey = [y for y, rc in zip(ys, rcs) if rc != 0]
    if ex:
        ax.scatter(ex, ey, s=36, color="red", zorder=3,
                   label="client-visible error (see zoom)")
    span = fault_span(xs, ys)
    if span:
        ax.axvspan(span[0], span[1], color="orange", alpha=0.25,
                   label="fault window, derived: call > %.0f ms "
                   "(no stored fault timestamp)" % FAULT_MS)
    ax.axhline(BUDGET_MS, color="green", ls="--",
               label="budget D = %.0f ms" % BUDGET_MS)
    ax.set_title("full run", fontsize=LABEL_PT + 1)
    ax.legend(loc="upper right", fontsize=9)


def zoom_panel(ax, xs, ys, rcs):
    span = fault_span(xs, ys)
    if span:
        lo = max(xs[0], span[0] - ZOOM_PAD_S)
        hi = min(xs[-1], span[1] + ZOOM_PAD_S)
    else:  # no slow calls: show the middle second rather than nothing
        mid = (xs[0] + xs[-1]) / 2
        lo, hi = mid - 0.5, mid + 0.5
    sel = [(x, y, rc) for x, y, rc in zip(xs, ys, rcs) if lo <= x <= hi]
    zx = [s[0] for s in sel]
    zy = [s[1] for s in sel]
    base_style(ax)
    ax.set_ylabel("latency (ms)\nzoomed y-axis", fontsize=LABEL_PT)
    ax.plot(zx, zy, lw=1.2, label="per-call latency")
    if span:
        ax.axvspan(span[0], span[1], color="orange", alpha=0.25,
                   label="fault window, derived")
    err_i = 0
    for x, y, rc in sel:
        if rc != 0:
            ax.scatter([x], [y], s=60, color="red", zorder=3)
            # Alternate above/below so adjacent errors stay readable.
            dy = 8 if err_i % 2 == 0 else -22
            ax.annotate(ERRNO_LABEL.get(rc, "unmapped errno %d" % rc),
                        (x, y), fontsize=9, color="darkred",
                        xytext=(6, dy), textcoords="offset points")
            err_i += 1
    if zy:
        wi = max(range(len(zy)), key=lambda i: zy[i])
        ax.annotate("worst %.1f ms" % zy[wi], (zx[wi], zy[wi]),
                    fontsize=11, weight="bold",
                    xytext=(10, -18), textcoords="offset points",
                    arrowprops=dict(arrowstyle="->", color="black"))
        ax.set_ylim(0, max(zy) * 1.35)
    ax.text(0.02, 0.96, "budget D = %.0f ms (above view)" % BUDGET_MS,
            transform=ax.transAxes, fontsize=9, va="top", color="green")
    ax.set_title("fault zoom (+/- %.0f ms around slow calls)" %
                 (ZOOM_PAD_S * 1000), fontsize=LABEL_PT + 1)
    ax.legend(loc="upper right", fontsize=9)


def run_stats(path):
    xs, ys, rcs = load(path)
    nerr = sum(1 for rc in rcs if rc != 0)
    return xs, ys, rcs, max(ys), nerr, len(xs)


def single(name, path):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    xs, ys, rcs, worst, nerr, n = run_stats(path)
    fig, (a_full, a_zoom) = plt.subplots(1, 2, figsize=(15, 5.5))
    full_panel(a_full, xs, ys, rcs)
    zoom_panel(a_zoom, xs, ys, rcs)
    fig.suptitle("DriverTether hang run (%s) - %s\nworst %.1f ms, "
                 "%d client errors / %d calls" %
                 (name, TITLE_ENV, worst, nerr, n), fontsize=TITLE_PT)
    fig.tight_layout()
    os.makedirs(PLOTS, exist_ok=True)
    out = os.path.join(PLOTS, "latency-%s.png" % name)
    fig.savefig(out, dpi=120)
    print("wrote %s (worst %.1f ms, errors %d/%d)" % (out, worst, nerr, n))


def compare(paths):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    runs = [(name, run_stats(paths[name])) for name in ("failfast",
                                                        "replay")]
    fig, axes = plt.subplots(2, 2, figsize=(15, 10), sharex="col")
    for (name, (xs, ys, rcs, worst, nerr, n)), (a_full, a_zoom) in zip(
            runs, axes):
        full_panel(a_full, xs, ys, rcs)
        a_full.set_title("full run (%s): worst %.1f ms, %d/%d errors" %
                         (name, worst, nerr, n), fontsize=LABEL_PT + 1)
        zoom_panel(a_zoom, xs, ys, rcs)
    fig.suptitle("DriverTether hang runs: failfast vs replay - %s" %
                 TITLE_ENV, fontsize=TITLE_PT)
    fig.tight_layout()
    os.makedirs(PLOTS, exist_ok=True)
    out = os.path.join(PLOTS, "compare-failfast-replay.png")
    fig.savefig(out, dpi=120)
    print("wrote %s" % out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--no-download", action="store_true",
                    help="use bench/data CSVs without scp")
    args = ap.parse_args()
    paths = {}
    for name in ("failfast", "replay"):
        path = os.path.join(DATA, "demo-%s.csv" % name)
        if not args.no_download:
            path = fetch(name)
        elif not os.path.exists(path):
            sys.exit("missing %s (run without --no-download)" % path)
        paths[name] = path
    single("failfast", paths["failfast"])
    single("replay", paths["replay"])
    compare(paths)


if __name__ == "__main__":
    main()
