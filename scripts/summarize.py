#!/usr/bin/env python3
"""Validate a full Linux run and draw a dependency-free comparison."""
import csv
from pathlib import Path
from statistics import median
import sys

NAMES = {"pipe": "Pipe", "socket": "Unix socket", "blocking": "Blocking ring",
         "spsc": "Spinning SPSC", "event": "Event SPSC"}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def summarize(folder):
    groups = {(m, r): {} for m in NAMES for r in (0, 20000)}
    with (folder / "replay.csv").open() as file:
        for raw in csv.DictReader(file):
            mode = raw.pop("mode")
            row = {k: int(v) for k, v in raw.items()}
            group = groups[mode, row["rate"]]
            require(row["trial"] not in group, "duplicate trial")
            require(row["sent"] == row["received"] == (20000 if row["rate"] else 100000)
                    and row["dropped"] == 0, "invalid delivery count")
            require(0 <= row["p50_ns"] <= row["p99_ns"] <= row["p999_ns"], "quantile order")
            require(row["elapsed_ns"] > 0 and row["events_s"] > 0, "invalid duration")
            group[row["trial"]] = row
    result = {}
    for key, trials in groups.items():
        require(set(trials) == set(range(1, 6)), f"missing trials for {key}")
        rows = list(trials.values())
        values = {k: median(r[k] for r in rows)
                  for k in ("events_s", "p50_ns", "p99_ns", "p999_ns", "late")}
        values["cpu_cores"] = round(median(r["cpu_us"] * 1000 / r["elapsed_ns"] for r in rows), 4)
        result[key] = values
    with (folder / "summary.csv").open("w", newline="") as out:
        writer = csv.writer(out, lineterminator="\n")
        writer.writerow(["mode", "rate", *next(iter(result.values())).keys()])
        for (m, rate), stats in result.items():
            writer.writerow([m, rate, *stats.values()])
    return result


def draw(stats, folder):
    svg = ['<svg xmlns="http://www.w3.org/2000/svg" width="920" height="400" viewBox="0 0 920 400">',
           '<title>Median CPU and p99 latency at 20,000 events per second</title>',
           '<rect width="920" height="400" fill="#f7f9fb"/>',
           '<g font-family="Arial, sans-serif" fill="#142e42" font-size="16">']

    def label(x, y, value, size=16, weight=400):
        svg.append(f'<text x="{x}" y="{y}" font-weight="{weight}" font-size="{size}">{value}</text>')

    label(28, 39, "CPU cost and tail latency at 20,000 events/s", 24, 700)
    label(28, 69, "Median of five trials per mode  /  20,000 measured records per trial", 15)
    for col, (field, name, divisor, color) in enumerate([
            ("cpu_cores", "CPU time / elapsed time (cores)", 1, "#3d65a0"),
            ("p99_ns", "p99 latency (µs)", 1000, "#00796b")]):
        x = 182 + col * 357
        label(x, 110, name, 16, 700)
        scale = max(1, max(stats[m, 20000][field] for m in NAMES))
        for i, (mode, title) in enumerate(NAMES.items()):
            y = 133 + i * 44
            if not col:
                label(28, y + 16, title)
            v = stats[mode, 20000][field]
            width = 240 * v / scale
            svg.append(f'<rect x="{x}" y="{y}" width="{width:.2f}" height="21" fill="{color}"/>')
            label(x + width + 9, y + 16, f"{v / divisor:.3f}", 15)
    label(28, 377, "Both scales start at zero. CPU includes the pacing loop and the receiver.", 14)
    svg.append("</g></svg>")
    (folder / "comparison.svg").write_text("\n".join(svg) + "\n", encoding="utf-8")


if __name__ == "__main__":
    root = Path(sys.argv[1])
    draw(summarize(root), root)
