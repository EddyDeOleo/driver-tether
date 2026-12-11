"""Latency-over-time plots for DriverTether hang runs (failfast, replay).

Downloads bench/data/demo-{failfast,replay}.csv from the guest via scp
(unless --no-download), then plots per-call latency over wall time with
the fault region shaded, error rows dotted red, and the D = 500 ms
budget line. PNGs go to bench/plots/.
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
FAULT_MS = 20.0  # rows above this belong to the fault window


def fetch(name):
    local = os.path.join(DATA, "demo-%s.csv" % name)
    cmd = ["scp", "-P", "2222", "-i", KEY,
           "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=NUL",
           GUEST.format(name), local]
    print("fetch: %s" % " ".join(cmd))
    subprocess.run(cmd, check=True)
    return local


def load(path):
    iters, xs, ys, errs = [], [], [], []
    with open(path, newline="") as f:
        for row in csv.reader(f):
            i, t0, el, rc = int(row[0]), int(row[1]), int(row[2]), int(row[3])
            iters.append(i)
            xs.append(t0)
            ys.append(el / 1e6)
            errs.append(rc != 0)
    x0 = xs[0]
    xs = [(t - x0) / 1e9 for t in xs]
    return xs, ys, errs


def plot(name, path):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    xs, ys, errs = load(path)
    worst = max(ys)
    nerr = sum(errs)
    fault = [x for x, y in zip(xs, ys) if y > FAULT_MS]
    fig, ax = plt.subplots(figsize=(10, 5))
    ax.plot(xs, ys, lw=0.7, label="per-call latency")
    ex = [x for x, e in zip(xs, errs) if e]
    ey = [y for y, e in zip(ys, errs) if e]
    if ex:
        ax.scatter(ex, ey, s=24, color="red", zorder=3,
                   label="client-visible error")
    if fault:
        ax.axvspan(min(fault), max(fault), color="orange", alpha=0.25,
                   label="fault window (call > %.0f ms)" % FAULT_MS)
    ax.axhline(BUDGET_MS, color="green", ls="--",
               label="budget D = %.0f ms" % BUDGET_MS)
    ax.set_xlabel("wall time (s)")
    ax.set_ylabel("per-call latency (ms)")
    ax.set_title("DriverTether hang run (%s) - %s\nworst %.1f ms, "
                 "%d client errors / %d calls" %
                 (name, TITLE_ENV, worst, nerr, len(xs)))
    ax.grid(True, alpha=0.3)
    ax.legend(loc="upper right", fontsize=8)
    os.makedirs(PLOTS, exist_ok=True)
    out = os.path.join(PLOTS, "latency-%s.png" % name)
    fig.tight_layout()
    fig.savefig(out, dpi=120)
    print("wrote %s (worst %.1f ms, errors %d/%d)" %
          (out, worst, nerr, len(xs)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--no-download", action="store_true",
                    help="use bench/data CSVs without scp")
    args = ap.parse_args()
    for name in ("failfast", "replay"):
        path = os.path.join(DATA, "demo-%s.csv" % name)
        if not args.no_download:
            path = fetch(name)
        elif not os.path.exists(path):
            sys.exit("missing %s (run without --no-download)" % path)
        plot(name, path)


if __name__ == "__main__":
    main()
