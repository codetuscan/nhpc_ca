#!/usr/bin/env python3
"""Quick visualization helper for CA optimizer metrics CSV output.

Usage:
    python scripts/plot_ca_metrics.py metrics.csv [output_prefix]

The script expects a CSV generated via `ca_optimizer_demo --csv`. It will
create two plots:
  1. Communication volumes (baseline vs CA) for each chain entry
  2. Modelled total time (baseline vs CA) for each chain entry

Outputs are saved as PNG files using the provided prefix (default: `metrics`).
Requires matplotlib (`pip install matplotlib`).
"""

import csv
import os
import sys


def load_chain_rows(path):
    with open(path, newline="") as handle:
        reader = csv.DictReader(handle)
        for row in reader:
            if row.get("type") == "chain":
                yield row


def extract_series(rows):
    labels = []
    standard_volume = []
    ca_volume = []
    baseline_total = []
    ca_total = []

    for row in rows:
        label = f"{row['mesh']} (P{row['partitions']})"
        labels.append(label)
        standard_volume.append(float(row["standard_volume"]))
        ca_volume.append(float(row["ca_volume"]))

        # Baseline total is just the communication component in the current model
        baseline_total.append(float(row["model_baseline_comm_s"]))
        ca_total.append(float(row["model_total_s"]))

    return labels, standard_volume, ca_volume, baseline_total, ca_total


def plot_bar(plt_module, labels, baseline, ca_values, title, ylabel, outfile):
    plt = plt_module
    positions = range(len(labels))
    width = 0.35

    fig, ax = plt.subplots(figsize=(10, 5))
    ax.bar([p - width / 2 for p in positions], baseline, width, label="Baseline")
    ax.bar([p + width / 2 for p in positions], ca_values, width, label="CA")

    ax.set_title(title)
    ax.set_ylabel(ylabel)
    ax.set_xticks(list(positions))
    ax.set_xticklabels(labels, rotation=30, ha="right")
    ax.legend()
    ax.grid(axis="y", linestyle="--", alpha=0.4)

    fig.tight_layout()
    fig.savefig(outfile, dpi=150)
    plt.close(fig)


def main():
    if len(sys.argv) < 2:
        print("Usage: python scripts/plot_ca_metrics.py metrics.csv [output_prefix]", file=sys.stderr)
        return 1

    csv_path = sys.argv[1]
    prefix = sys.argv[2] if len(sys.argv) > 2 else "metrics"

    if not os.path.exists(csv_path):
        print(f"CSV file '{csv_path}' not found", file=sys.stderr)
        return 1

    rows = list(load_chain_rows(csv_path))
    if not rows:
        print("No chain rows found in CSV. Run ca_optimizer_demo with --csv first.", file=sys.stderr)
        return 1

    try:
        import matplotlib.pyplot as plt  # type: ignore
    except ImportError:  # pragma: no cover - visualization helper
        print("matplotlib is required (pip install matplotlib)", file=sys.stderr)
        return 1

    labels, std_volume, ca_volume, baseline_total, ca_total = extract_series(rows)

    volume_file = f"{prefix}_volume.png"
    time_file = f"{prefix}_time.png"

    plot_bar(plt, labels, std_volume, ca_volume,
             "Communication Volume (Nodes)", "Nodes", volume_file)

    plot_bar(plt, labels, baseline_total, ca_total,
             "Modelled Communication Time (s)", "Seconds", time_file)

    print(f"Saved plots: {volume_file}, {time_file}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
