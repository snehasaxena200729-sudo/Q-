#!/usr/bin/env python3
"""Draws the benchmark charts (log-log) from the newest results into results/plots_<stamp>/.

    python3 tools/plot.py results
"""
import os
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

from common import bench_table, load, newest_stamp  # noqa: E402

BACKENDS = ["array", "circular", "circular_grow", "linked_list", "linked_list_pool",
            "hash_dll", "hash_dll_pool", "heap", "fenwick", "segtree"]


def size_chart(data, wl, pol, op, title, path):
    fig, ax = plt.subplots(figsize=(7.5, 4.8))
    for b in BACKENDS:
        pts = sorted((n, v[op]) for (w, p, bb, n), v in data.items() if w == wl and p == pol and bb == b and op in v)
        if pts:
            ax.plot([n for n, _ in pts], [t for _, t in pts], marker="o", label=b,
                    linewidth=2.4 if b in ("fenwick", "segtree") else 1.2)
    ax.set_xscale("log")
    ax.set_yscale("log")
    ax.set_xlabel("people waiting (N)")
    ax.set_ylabel(f"mean time per {op} (ns)")
    ax.set_title(title)
    ax.grid(True, which="both", alpha=0.3)
    ax.legend(fontsize=8, ncol=2)
    fig.tight_layout()
    fig.savefig(path, dpi=150)
    plt.close(fig)


def bar_chart(data, wl, pol, op, n, title, path):
    vals = [(b, data[(wl, pol, b, n)][op]) for b in BACKENDS if (wl, pol, b, n) in data and op in data[(wl, pol, b, n)]]
    if not vals:
        return False
    vals.sort(key=lambda x: x[1])
    fig, ax = plt.subplots(figsize=(7.5, 4.2))
    ax.barh([b for b, _ in vals], [v for _, v in vals], color=["#2a7" if b in ("fenwick", "segtree") else "#58a" for b, _ in vals])
    ax.set_xscale("log")
    ax.set_xlabel(f"mean time per {op} (ns, log scale)")
    ax.set_title(title)
    ax.invert_yaxis()
    fig.tight_layout()
    fig.savefig(path, dpi=150)
    plt.close(fig)
    return True


def fairness_chart(fairness, path):
    if not fairness:
        return
    n = min(int(r["n"]) for r in fairness)
    fig, ax = plt.subplots(figsize=(7, 4.2))
    width = 0.38
    for i, pol in enumerate(["FAIR", "STRICT"]):
        vals = []
        for p in range(4):
            v = [int(r["max_overtakes"]) for r in fairness if r["policy"] == pol and int(r["n"]) == n and int(r["priority"]) == p]
            vals.append(max(v) if v else 0)
        ax.bar([p + (i - 0.5) * width for p in range(4)], vals, width, label=pol)
    ax.axhline(256, color="gray", linestyle="--", linewidth=1, label="FAIR bound for p = 0 (256)")
    ax.set_xticks(range(4))
    ax.set_xlabel("priority")
    ax.set_ylabel("most times overtaken")
    ax.set_title(f"Most times a person was overtaken (workload F, N = {n:,})")
    ax.legend()
    fig.tight_layout()
    fig.savefig(path, dpi=150)
    plt.close(fig)


def main():
    results = sys.argv[1] if len(sys.argv) > 1 else "results"
    stamp = newest_stamp(results)
    data, _ = bench_table(load(results, "bench", stamp))
    out = os.path.join(results, f"plots_{stamp}")
    os.makedirs(out, exist_ok=True)
    sizes = sorted({k[3] for k in data})
    n_bar = 100000 if 100000 in sizes else sizes[-1]
    bar_chart(data, "C", "FIFO", "position", n_bar, f"One position query with {n_bar:,} waiting (workload C, FIFO)",
              os.path.join(out, "position_bar.png"))
    size_chart(data, "C", "FIFO", "position", "Position query time against queue size (workload C, FIFO)",
               os.path.join(out, "position_vs_n.png"))
    size_chart(data, "D", "FIFO", "cancel", "Cancel time against queue size (workload D, FIFO)",
               os.path.join(out, "cancel_vs_n.png"))
    size_chart(data, "E", "FAIR", "position", "Position query time, mixed realistic workload (E, FAIR)",
               os.path.join(out, "mixed_position_vs_n.png"))
    fairness_chart(load(results, "fairness", stamp), os.path.join(out, "fairness.png"))
    print(f"wrote charts to {out}")


if __name__ == "__main__":
    main()
