#!/usr/bin/env python3

import argparse
import csv
import math
import statistics
from collections import defaultdict

KEYS = ("gesture", "cache", "setup_zoom_steps")
VIEW = ("before_samples", "after_samples", "after_first", "plot_width", "plot_height")
METRICS = (
    ("first", "first_paint_ms", statistics.median),
    ("ready", "ready_paint_ms", statistics.median),
    ("ready p95", "ready_paint_ms", lambda xs: sorted(xs)[math.ceil(0.95 * len(xs)) - 1]),
    ("paint", "paint_median_ms", statistics.median),
    ("read + reduce", "read_and_reduce_sum_ms", statistics.median),
    ("samples read", "source_samples_requested", statistics.median),
)


FAST_METRICS = (
    ("drag frames", "drag_paint_count", statistics.median),
    ("max drag gap", "drag_max_gap_ms", statistics.median),
    ("incomplete drag %", "drag_incomplete_percent", statistics.median),
    ("settle after release", "settle_after_drag_ms", statistics.median),
)


def summarize(path):
    with open(path, newline="", encoding="utf-8") as stream:
        groups = defaultdict(list)
        reader = csv.DictReader(stream)
        columns = reader.fieldnames or []
        metrics = METRICS + FAST_METRICS if "drag_paint_count" in columns else METRICS
        for row in reader:
            if None in row or any(value is None for value in row.values()):
                raise ValueError(f"Incomplete CSV row in {path}")
            groups[tuple(row[key] for key in KEYS)].append(row)
    if not groups:
        raise ValueError(f"No measurements in {path}")
    result = {}
    for key, rows in groups.items():
        geometry = {tuple(row[column] for column in VIEW) for row in rows}
        if len(geometry) != 1:
            raise ValueError(f"Viewport changed between trials of {key} in {path}")
        values = tuple(summary([float(row[column]) for row in rows])
                       for _, column, summary in metrics)
        result[key] = (len(rows), values, geometry.pop())
    return metrics, result


def main():
    parser = argparse.ArgumentParser(description="Summarize or compare waveform latency CSVs.")
    parser.add_argument("baseline")
    parser.add_argument("candidate", nargs="?")
    args = parser.parse_args()
    metrics, baseline = summarize(args.baseline)
    candidate_metrics, candidate = summarize(args.candidate) if args.candidate else (None, None)
    if candidate is not None and metrics != candidate_metrics:
        parser.error("baseline and candidate use different measurement modes")
    if candidate is not None and baseline.keys() != candidate.keys():
        parser.error("baseline and candidate must cover the same scenarios")

    fields = [name + (" ms" if column.endswith("_ms") else "") for name, column, _ in metrics]
    print("| Zoom steps | Gesture | Cache | Trials | " + " | ".join(fields) + " |")
    print("|" + "|".join("---" for _ in range(4 + len(fields))) + "|")
    for key in sorted(baseline, key=lambda k: (int(k[2]), k[0], k[1])):
        count, values, geometry = baseline[key]
        if candidate is None:
            rendered = [f"{value:.2f}" for value in values]
        else:
            new_count, new_values, new_geometry = candidate[key]
            if geometry != new_geometry:
                parser.error(f"viewport differs for {key}")
            count = f"{count} → {new_count}"
            rendered = [f"{old:.2f} → {new:.2f} ({new - old:+.2f})"
                        for old, new in zip(values, new_values)]
        gesture, cache, steps = key
        print(f"| {steps} | {gesture} | {cache} | {count} | " + " | ".join(rendered) + " |")


if __name__ == "__main__":
    main()
