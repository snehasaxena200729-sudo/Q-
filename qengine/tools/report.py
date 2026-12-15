#!/usr/bin/env python3
"""Turns the newest benchmark CSVs into results/report_<stamp>.md.

    python3 tools/report.py results
"""
import math
import os
import sys

from common import bench_table, fmt_ns, load, newest_stamp

BACKENDS = ["array", "circular", "circular_grow", "linked_list", "linked_list_pool",
            "hash_dll", "hash_dll_pool", "heap", "fenwick", "segtree"]
KEY_OP = {"A": "join", "B": "find", "C": "position", "D": "cancel", "E": "position", "F": "serve"}
WORKLOAD_NAMES = {"A": "join-heavy", "B": "lookup-heavy", "C": "position-heavy", "D": "cancel-heavy",
                  "E": "mixed realistic", "F": "priority / fairness"}

# Expected growth from Table 2.1: "flat" = O(1) or O(log n) or O(P log n), "linear" = O(n).
LINEAR = {
    "join": set(),
    "find": {"array", "linked_list", "linked_list_pool"},
    "position": {"array", "linked_list", "linked_list_pool", "hash_dll", "hash_dll_pool", "heap"},
    "cancel": {"array", "circular", "circular_grow", "linked_list", "linked_list_pool"},
}
CLAIMS = [("A", "FIFO", "join"), ("B", "FIFO", "find"), ("C", "FIFO", "position"),
          ("D", "FIFO", "cancel"), ("E", "FAIR", "position")]


def slope(points):
    """Least-squares slope of log(time) against log(N)."""
    if len(points) < 2:
        return None
    xs = [math.log(n) for n, _ in points]
    ys = [math.log(max(t, 1e-3)) for _, t in points]
    mx, my = sum(xs) / len(xs), sum(ys) / len(ys)
    den = sum((x - mx) ** 2 for x in xs)
    return sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / den if den else None


def classify(s):
    if s is None:
        return "not enough sizes"
    if s < 0.35:
        return "flat"
    if s > 0.65:
        return "linear"
    return "inconclusive"


def main():
    results = sys.argv[1] if len(sys.argv) > 1 else "results"
    stamp = newest_stamp(results)
    data, missing = bench_table(load(results, "bench", stamp))
    fairness = load(results, "fairness", stamp)
    memory = load(results, "memory", stamp)
    sizes = sorted({k[3] for k in list(data) + list(missing)})
    out = []
    w = out.append

    w(f"# QEngine benchmark report ({stamp})\n")
    machine = os.path.join(results, f"machine_{stamp}.txt")
    if os.path.exists(machine):
        w("## Machine\n\n```\n" + open(machine).read().strip() + "\n```\n")
    w("Every number below comes from the CSV files with the same stamp. DNF = the cell needed more than the "
      "time limit; larger sizes of that backend were then skipped (–), and nothing is estimated.\n")

    for wl in "ABCDEF":
        policies = sorted({k[1] for k in data if k[0] == wl} | {k[1] for k in missing if k[0] == wl})
        for pol in policies:
            op = KEY_OP[wl]
            w(f"## Workload {wl} ({WORKLOAD_NAMES[wl]}, {pol}): mean time per {op}\n")
            w("| backend | " + " | ".join(f"N = {n:,}" for n in sizes) + " |")
            w("|---|" + "---:|" * len(sizes))
            for b in BACKENDS:
                cells = []
                for n in sizes:
                    k = (wl, pol, b, n)
                    if k in data:
                        cells.append(fmt_ns(data[k].get(op)))
                    elif k in missing:
                        cells.append("DNF" if missing[k] == "DNF" else "–")
                    else:
                        cells.append("")
                if any(cells):
                    w(f"| {b} | " + " | ".join(cells) + " |")
            w("")

    w("## Same answers from every backend\n")
    groups = {}
    for (wl, pol, b, n), v in data.items():
        groups.setdefault((wl, pol, n), set()).add(v["_checksum"])
    bad = [g for g, s in groups.items() if len(s) > 1]
    w(f"{len(groups)} workload/policy/size groups compared; "
      + ("all backends produced identical answer checksums.\n" if not bad else
         f"**{len(bad)} groups disagree**: {bad}\n"))

    w("## Complexity claims checked against measurement\n")
    w("Slope of log(time) against log(N) over the sizes that finished: below 0.35 = flat (O(1) or O(log n)), "
      "above 0.65 = grows with N (O(n)), otherwise inconclusive.\n")
    w("| workload | operation | backend | expected | slope | measured | verdict |")
    w("|---|---|---|---|---:|---|---|")
    tally = {"confirmed": 0, "contradicted": 0, "inconclusive": 0}
    for wl, pol, op in CLAIMS:
        for b in BACKENDS:
            pts = [(n, data[(wl, pol, b, n)][op]) for n in sizes if (wl, pol, b, n) in data and op in data[(wl, pol, b, n)]]
            if not pts:
                continue
            expected = "linear" if b in LINEAR[op] else "flat"
            s = slope(pts)
            got = classify(s)
            verdict = "confirmed" if got == expected else ("inconclusive" if got in ("inconclusive", "not enough sizes") else "contradicted")
            tally[verdict] += 1
            w(f"| {wl} | {op} | {b} | {'O(n)' if expected == 'linear' else 'O(1)/O(log n)'} | "
              f"{'' if s is None else f'{s:.2f}'} | {got} | {verdict} |")
    w(f"\n**{tally['confirmed']} confirmed, {tally['contradicted']} contradicted, {tally['inconclusive']} inconclusive.**\n")

    if fairness:
        w("## Fairness (workload F)\n")
        w("Most times one person was overtaken (served after someone who arrived later), the worst over all backends, "
          "and the mean wait in operations. FAIR guarantees at most 256 − BOOST[p].\n")
        bound = {0: 256, 1: 240, 2: 192, 3: 0}
        for n in sorted({int(r["n"]) for r in fairness}):
            w(f"### N = {n:,}\n")
            w("| priority | FAIR max overtakes | FAIR bound | STRICT max overtakes | FAIR mean wait | STRICT mean wait |")
            w("|---:|---:|---:|---:|---:|---:|")
            for p in range(4):
                def agg(pol, field, fn):
                    vals = [float(r[field]) for r in fairness if r["policy"] == pol and int(r["n"]) == n and int(r["priority"]) == p]
                    return fn(vals) if vals else None
                fo = agg("FAIR", "max_overtakes", max)
                so = agg("STRICT", "max_overtakes", max)
                fw = agg("FAIR", "mean_wait_ops", lambda v: sum(v) / len(v))
                sw = agg("STRICT", "mean_wait_ops", lambda v: sum(v) / len(v))
                ok = "" if fo is None or fo <= bound[p] else " **(bound broken)**"
                w(f"| {p} | {'' if fo is None else int(fo)}{ok} | {bound[p]} | {'' if so is None else int(so)} | "
                  f"{'' if fw is None else f'{fw:,.0f}'} | {'' if sw is None else f'{sw:,.0f}'} |")
            w("")

    if memory:
        w("## Memory per waiting person after filling the queue (workload C)\n")
        msizes = sorted({int(r["n"]) for r in memory})
        w("| backend | " + " | ".join(f"N = {n:,}" for n in msizes) + " |")
        w("|---|" + "---:|" * len(msizes))
        for b in BACKENDS:
            row = {int(r["n"]): float(r["bytes_per_person"]) for r in memory if r["backend"] == b}
            if row:
                w(f"| {b} | " + " | ".join(f"{row[n]:,.0f} B" if n in row else "–" for n in msizes) + " |")
        w("")

    path = os.path.join(results, f"report_{stamp}.md")
    with open(path, "w") as f:
        f.write("\n".join(out) + "\n")
    print(f"wrote {path}")


if __name__ == "__main__":
    main()
