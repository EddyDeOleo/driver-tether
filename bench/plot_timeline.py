"""Single-fault timeline from a real demo incident log + per-call CSV.

Inputs (stored, committed): bench/data/timeline-ff.log (incident log
from tests/demo.sh, failfast phase) and bench/data/timeline-failfast.csv
(its per-call CSV). Output: bench/plots/timeline-single-fault.png.

Both files share CLOCK_MONOTONIC, so the incident timestamp (ms) and
the CSV start times (ns) sit on one axis, shown relative to the kill.
Drawn ONLY from stored fields; anything not logged is listed, not drawn:
  - fault-injection instant: NOT logged -> the plot marks the first call
    exceeding 20 ms instead, labeled exactly that way;
  - respawn-done / init-done split: NOT logged -> only the total
    recovery duration (t -> HEALTHY) is drawn.
"""
import csv
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "data")
PLOTS = os.path.join(HERE, "plots")
TITLE_ENV = "QNX 8.0 x86_64 - QEMU 11.1.0 TCG"
FAULT_MS = 20.0

INC_RE = re.compile(r"seq=(\d+) t=(\d+)ms type=(\S+) op=(\S+) "
                    r"A=(\d+)ms D=(\d+)ms recovery=(-?\d+)ms "
                    r"outcome=(\d+)")


def load_incident(path):
    with open(path) as f:
        for line in f:
            m = INC_RE.search(line)
            if m:
                return {"t_ms": int(m.group(2)), "type": m.group(3),
                        "a_ms": int(m.group(5)), "d_ms": int(m.group(6)),
                        "rec_ms": int(m.group(7))}
    raise SystemExit("no incident entry in %s" % path)


def load_csv(path):
    starts, el_ms, rcs = [], [], []
    with open(path, newline="") as f:
        for row in csv.reader(f):
            starts.append(int(row[1]))
            el_ms.append(int(row[2]) / 1e6)
            rcs.append(int(row[3]))
    return starts, el_ms, rcs


def main():
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    inc = load_incident(os.path.join(DATA, "timeline-ff.log"))
    starts, el_ms, rcs = load_csv(
        os.path.join(DATA, "timeline-failfast.csv"))
    t0_ns = inc["t_ms"] * 1000000  # kill/detection instant
    xs = [(s - t0_ns) / 1e9  # seconds relative to the kill
          for s in starts]
    healthy_x = inc["rec_ms"] / 1000.0
    slow = [x for x, y in zip(xs, el_ms) if y > FAULT_MS]
    first_slow = min(slow) if slow else 0.0
    lo, hi = first_slow - 0.5, healthy_x + 0.5

    fig, ax = plt.subplots(figsize=(14, 6))
    ax.plot(xs, el_ms, lw=0.9, label="per-call latency")
    ex = [x for x, rc in zip(xs, rcs) if rc != 0]
    ey = [y for y, rc in zip(el_ms, rcs) if rc != 0]
    if ex:
        ax.scatter(ex, ey, s=70, color="red", zorder=3,
                   label="client-visible error")
    ax.axvspan(0, healthy_x, color="green", alpha=0.12,
               label="respawn + path wait + init: %d ms total "
               "(sub-steps not logged)" % inc["rec_ms"])
    ax.axvline(first_slow, color="orange", ls="--", lw=2, label=
               "first call exceeding 20 ms (no injection "
               "timestamp stored)")
    ax.axvline(0, color="red", lw=2,
               label="watchdog kill (incident log t=%d ms)" %
               inc["t_ms"])
    ax.axvline(healthy_x, color="green", lw=2,
               label="HEALTHY: service resumed (t + %d ms)" %
               inc["rec_ms"])
    ax.annotate("", (0, ax.get_ylim()[1] * 0.92),
                (healthy_x, ax.get_ylim()[1] * 0.92),
                arrowprops=dict(arrowstyle="<->", color="black"))
    ax.text(healthy_x / 2, ax.get_ylim()[1] * 0.95,
            "recovery %d ms" % inc["rec_ms"],
            ha="center", fontsize=12)
    ax.set_xlim(lo, hi)
    ax.set_xlabel("seconds relative to watchdog kill", fontsize=14)
    ax.set_ylabel("per-call latency (ms)", fontsize=14)
    ax.set_title("Single-fault timeline, failfast hang "
                 "(ATTEMPT_TIMEOUT, A=%d ms, D=%d ms) - %s" %
                 (inc["a_ms"], inc["d_ms"], TITLE_ENV), fontsize=16)
    ax.grid(True, alpha=0.3)
    ax.tick_params(labelsize=12)
    ax.legend(loc="upper right", fontsize=10)
    fig.text(0.5, 0.01, "Not in stored data (not drawn): fault-injection "
             "instant; respawn-done / init-done split. Recovery 94 ms is "
             "this run; other logs show ~40-50 ms typically (64/73 ms "
             "seen under load, TCG variance).",
             ha="center", fontsize=10, style="italic")
    fig.tight_layout()
    os.makedirs(PLOTS, exist_ok=True)
    out = os.path.join(PLOTS, "timeline-single-fault.png")
    fig.savefig(out, dpi=120)
    print("wrote %s (kill t=%d ms, recovery %d ms)" %
          (out, inc["t_ms"], inc["rec_ms"]))


if __name__ == "__main__":
    main()
