"""Shared helpers for report.py and plot.py: find and load the newest benchmark."""
import csv
import glob
import os
import sys


def newest_stamp(results_dir):
    files = sorted(glob.glob(os.path.join(results_dir, "bench_*.csv")), key=os.path.getmtime)
    if not files:
        sys.exit(f"no bench_*.csv in {results_dir}: run 'make bench' (or 'make bench-quick') first")
    return os.path.basename(files[-1])[len("bench_"):-len(".csv")]


def load(results_dir, kind, stamp):
    path = os.path.join(results_dir, f"{kind}_{stamp}.csv")
    if not os.path.exists(path):
        return []
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def bench_table(rows):
    """{(workload, policy, backend, n): {op: mean_ns}} plus a set of DNF/SKIPPED cells."""
    data, missing = {}, {}
    for r in rows:
        key = (r["workload"], r["policy"], r["backend"], int(r["n"]))
        if r["status"] != "ok":
            missing[key] = r["status"]
            continue
        data.setdefault(key, {})[r["op"]] = float(r["mean_ns"])
        data[key]["_checksum"] = r["checksum"]
    return data, missing


def fmt_ns(ns):
    if ns is None:
        return "–"
    if ns >= 1e6:
        return f"{ns / 1e6:.2f} ms"
    if ns >= 1e3:
        return f"{ns / 1e3:.1f} µs"
    return f"{ns:.0f} ns"
