#!/usr/bin/env python3
"""Summarise a CSV log written by 01_SD_Card_Data_Logger.

Uses only the Python standard library. If matplotlib is installed and --plot
is given, a figure is saved next to the log.

Usage:
    python analyze_log.py path/to/log.csv [--plot] [--window 6]

What it reports for each numeric column:
    count, min, max, mean, median, standard deviation,
    least-squares trend (change per hour), moving-average smoothed range,
    and the number of readings that look like outliers (more than 3 median
    absolute deviations from the median).

Rows with simulated=1 are counted and excluded from the statistics unless
--include-simulated is passed.
"""

import argparse
import csv
import math
import statistics
import sys
from datetime import datetime
from pathlib import Path

NUMERIC = ["temp_c", "humidity_pct", "pressure_hpa", "light_pct"]


def parse_time(row):
    """Returns seconds as a float. RTC rows give ISO time, others uptime."""
    stamp = row["timestamp"]
    if row.get("time_source") == "rtc":
        return datetime.strptime(stamp, "%Y-%m-%dT%H:%M:%S").timestamp()
    return float(stamp)


def load(path, include_simulated):
    rows, bad, simulated = [], 0, 0
    with open(path, newline="") as f:
        reader = csv.DictReader(f)
        missing = {"timestamp", "time_source", *NUMERIC} - set(reader.fieldnames or [])
        if missing:
            sys.exit(f"Missing columns: {sorted(missing)}")
        for line_no, row in enumerate(reader, start=2):
            try:
                if (row.get("simulated") or "0").strip() == "1":
                    simulated += 1
                    if not include_simulated:
                        continue
                parsed = {"t": parse_time(row), "source": row["time_source"]}
                for name in NUMERIC:
                    parsed[name] = float(row[name])
                if any(math.isnan(parsed[n]) for n in NUMERIC):
                    raise ValueError("nan")
                rows.append(parsed)
            except (ValueError, KeyError, TypeError):
                bad += 1  # a half-written last row after a power cut ends up here
                print(f"  skipping malformed row at line {line_no}", file=sys.stderr)
    return rows, bad, simulated


def moving_average(values, window):
    out = []
    for i in range(len(values)):
        chunk = values[max(0, i - window + 1): i + 1]
        out.append(sum(chunk) / len(chunk))
    return out


def linear_trend_per_hour(times, values):
    """Least-squares slope converted to units per hour."""
    n = len(values)
    if n < 3 or times[-1] == times[0]:
        return None
    mean_t = sum(times) / n
    mean_v = sum(values) / n
    denom = sum((t - mean_t) ** 2 for t in times)
    if denom == 0:
        return None
    slope = sum((t - mean_t) * (v - mean_v) for t, v in zip(times, values)) / denom
    return slope * 3600.0


def count_outliers(values):
    if len(values) < 5:
        return 0
    med = statistics.median(values)
    mad = statistics.median(abs(v - med) for v in values)
    if mad == 0:
        return 0
    return sum(1 for v in values if abs(v - med) / mad > 3 * 1.4826)


def summarise(rows, window):
    times = [r["t"] for r in rows]
    span_h = (times[-1] - times[0]) / 3600.0
    print(f"Rows analysed: {len(rows)}   time span: {span_h:.2f} h   time source: {rows[0]['source']}")
    intervals = [b - a for a, b in zip(times, times[1:])]
    if intervals:
        print(f"Sample interval: median {statistics.median(intervals):.1f} s, "
              f"longest gap {max(intervals):.0f} s")
    print()
    header = f"{'column':<14}{'min':>9}{'max':>9}{'mean':>9}{'median':>9}{'stdev':>8}{'trend/h':>10}{'outliers':>9}"
    print(header)
    print("-" * len(header))
    for name in NUMERIC:
        v = [r[name] for r in rows]
        sd = statistics.stdev(v) if len(v) > 1 else float("nan")
        trend = linear_trend_per_hour(times, v)
        trend_text = f"{trend:+.3f}" if trend is not None else "n/a"
        print(f"{name:<14}{min(v):>9.2f}{max(v):>9.2f}{statistics.mean(v):>9.2f}"
              f"{statistics.median(v):>9.2f}{sd:>8.2f}{trend_text:>10}{count_outliers(v):>9}")
    if window > 1:
        smooth = moving_average([r["temp_c"] for r in rows], window)
        print(f"\nTemperature after a {window}-sample moving average: "
              f"{min(smooth):.2f} to {max(smooth):.2f} C")


def plot(rows, path):
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except ImportError:
        print("matplotlib is not installed, skipping the plot (pip install matplotlib).")
        return
    t0 = rows[0]["t"]
    hours = [(r["t"] - t0) / 3600.0 for r in rows]
    fig, axes = plt.subplots(len(NUMERIC), 1, sharex=True, figsize=(9, 8))
    labels = {"temp_c": "Temperature (C)", "humidity_pct": "Humidity (%)",
              "pressure_hpa": "Pressure (hPa)", "light_pct": "Light (relative %)"}
    for ax, name in zip(axes, NUMERIC):
        ax.plot(hours, [r[name] for r in rows], linewidth=1)
        ax.set_ylabel(labels[name])
        ax.grid(alpha=0.3)
    axes[-1].set_xlabel("Hours since first sample")
    fig.tight_layout()
    out = Path(path).with_suffix(".png")
    fig.savefig(out, dpi=150)
    print(f"Saved {out}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv_file")
    ap.add_argument("--plot", action="store_true")
    ap.add_argument("--window", type=int, default=6, help="moving average window (samples)")
    ap.add_argument("--include-simulated", action="store_true")
    args = ap.parse_args()

    rows, bad, simulated = load(args.csv_file, args.include_simulated)
    if simulated:
        state = "included" if args.include_simulated else "excluded"
        print(f"Note: {simulated} simulated rows {state}.")
    if bad:
        print(f"Note: {bad} malformed rows skipped.")
    if len(rows) < 2:
        sys.exit("Not enough valid rows to analyse.")
    summarise(rows, args.window)
    if args.plot:
        plot(rows, args.csv_file)


if __name__ == "__main__":
    main()
