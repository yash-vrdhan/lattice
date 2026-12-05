#!/usr/bin/env python3
"""Plot recall@k (x) vs QPS (y, log) from lattice_bench CSV output.

    python3 bench/plot.py bench/results/results.csv docs/img/

One figure per (dataset, n, dim, metric) group. HNSW rows form one curve per
(M, heuristic) over ef_search; Flat is a single marker. Works with flat-only CSVs.
"""
import csv
import os
import re
import subprocess
import sys
from collections import defaultdict

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402


def cpu_name():
    try:
        if sys.platform == "darwin":
            out = subprocess.run(["sysctl", "-n", "machdep.cpu.brand_string"],
                                 capture_output=True, text=True).stdout.strip()
            return out or "unknown CPU"
        with open("/proc/cpuinfo") as f:
            for line in f:
                if line.startswith("model name"):
                    return line.split(":", 1)[1].strip()
    except OSError:
        pass
    return "unknown CPU"


def fnum(s, default=None):
    try:
        return float(s)
    except (TypeError, ValueError):
        return default


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    csv_path, out_dir = sys.argv[1], sys.argv[2]
    os.makedirs(out_dir, exist_ok=True)

    groups = defaultdict(list)
    with open(csv_path, newline="") as f:
        for row in csv.DictReader(f):
            groups[(row["dataset"], row["n"], row["dim"], row["metric"])].append(row)

    cpu = cpu_name()
    for (dataset, n, dim, metric), rows in groups.items():
        dataset = "SIFT1M" if dataset == "fvecs" and metric == "l2" else dataset
        fig, ax = plt.subplots(figsize=(7, 4.5))
        flats = [r for r in rows if r["index"] == "flat"]
        curves = defaultdict(list)
        for r in rows:
            if r["index"] == "hnsw":
                curves[(r["M"], r["heuristic"], r["ef_construction"])].append(r)

        for (M, heur, efc), pts in sorted(curves.items()):
            pts = sorted(pts, key=lambda r: fnum(r["ef_search"], 0))
            xs = [fnum(p["recall"]) for p in pts]
            ys = [fnum(p["qps"]) for p in pts]
            label = f"HNSW M={M} h={heur}"
            ax.plot(xs, ys, marker="o", label=label)
            for p, x, y in zip(pts, xs, ys):
                ax.annotate(p["ef_search"], (x, y), textcoords="offset points",
                            xytext=(3, 4), fontsize=6)
        if flats:
            # Several flat rows in one group (different runs): plot the latest.
            fr = flats[-1]
            ax.scatter([fnum(fr["recall"], 1.0)], [fnum(fr["qps"])], marker="*", s=160,
                       color="black", zorder=5, label="Flat (exact)")

        ax.set_yscale("log")
        ax.set_xlabel("recall@%s" % (rows[0]["k"] if rows else "10"))
        ax.set_ylabel("queries per second (log)")
        ax.set_title(f"{dataset} n={n} dim={dim} {metric}\n{cpu}, single-threaded", fontsize=9)
        ax.grid(True, which="both", alpha=0.3)
        if curves or flats:
            ax.legend(fontsize=8)
        fig.tight_layout()
        stem = re.sub(r"[^A-Za-z0-9_.-]+", "_", f"recall_qps_{dataset}_n{n}_d{dim}_{metric}")
        for ext in ("png", "svg"):
            path = os.path.join(out_dir, f"{stem}.{ext}")
            fig.savefig(path, dpi=150)
            print("wrote", path)
        plt.close(fig)
    return 0


if __name__ == "__main__":
    sys.exit(main())
