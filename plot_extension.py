#!/usr/bin/env python3
"""Plot PR #11 AP-only & voice jitter extension results from core-runs.csv.

Generates:
  - fig9_jitter_sensitivity.png: S1 & S2a voice miss rate and TCP throughput across jitter profiles
  - fig10_extension_overview.png: AP-only cross-scenario overview (Continuous vs Spurt ±3 ms)

Usage (from ns-3.49 root):
  uv run --project scratch/lab python scratch/wifi-sweet-spot/plot_extension.py \
      --input-csv out/wifi-sweet-spot/task/core-runs.csv \
      --output-dir out/wifi-sweet-spot/figures
"""

from __future__ import annotations

import argparse
import csv
import math
from collections import defaultdict
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np

T_CRIT_95 = {
    1: 12.706,
    2: 4.303,
    3: 3.182,
    4: 2.776,
    5: 2.571,
    6: 2.447,
    7: 2.365,
    8: 2.306,
    9: 2.262,
}

# Okabe-Ito colorblind-safe solid palette: (label, color, marker, linestyle)
METHOD_STYLE = {
    "four-delay": ("Four-Delay (AP-only)", "#CC79A7", "*", "-"),
    "vaaa": ("VAAA (Original)", "#4D4D4D", "s", "--"),
    "vaaa-window": ("VAAA-Window", "#0072B2", "P", "-"),
    "vaaa-practical": ("VAAA-Practical", "#E69F00", "D", "-"),
    "vaaa-window-practical": ("VAAA-Window-Practical", "#D55E00", "^", "-"),
}


def ci95(vals: list[float]) -> float:
    n = len(vals)
    if n < 2:
        return 0.0
    sd = float(np.std(vals, ddof=1))
    return T_CRIT_95.get(n - 1, 1.96) * sd / math.sqrt(n)


def load_rows(csv_path: Path) -> dict[tuple[str, int, str], list[dict]]:
    groups: dict[tuple[str, int, str], list[dict]] = defaultdict(list)
    with csv_path.open() as f:
        for row in csv.DictReader(f):
            groups[(row["scenario"], int(row["phase_us"]), row["method"])].append(row)
    return groups


def plot_fig9_jitter(groups: dict[tuple[str, int, str], list[dict]], out_dir: Path) -> None:
    phases = [-1, 0, 1000, 3000]
    phase_labels = ["Continuous", "Spurt ±0 ms", "Spurt ±1 ms", "Spurt ±3 ms"]
    methods = ["four-delay", "vaaa", "vaaa-window", "vaaa-practical"]
    scenarios = [("s1", "S1: Living Room (Mixed)"), ("s2a", "S2a: Multitasking (AC_VO)")]

    fig, axes = plt.subplots(2, 2, figsize=(11.5, 7.2), sharex=True)
    x = np.arange(len(phases))

    for col, (sc, title) in enumerate(scenarios):
        ax_miss = axes[0, col]
        ax_tcp = axes[1, col]

        for m in methods:
            label, color, marker, ls = METHOD_STYLE[m]
            miss_mean, miss_err = [], []
            tcp_mean, tcp_err = [], []
            for ph in phases:
                rs = groups.get((sc, ph, m), [])
                mv = [float(r["miss_pct"]) for r in rs]
                tv = [float(r["mbps"]) for r in rs]
                miss_mean.append(float(np.mean(mv)) if mv else float("nan"))
                miss_err.append(ci95(mv))
                tcp_mean.append(float(np.mean(tv)) if tv else float("nan"))
                tcp_err.append(ci95(tv))

            ax_miss.errorbar(
                x,
                miss_mean,
                yerr=miss_err,
                label=label,
                color=color,
                marker=marker,
                linestyle=ls,
                linewidth=1.8,
                markersize=7,
                capsize=3,
            )
            ax_tcp.errorbar(
                x,
                tcp_mean,
                yerr=tcp_err,
                label=label,
                color=color,
                marker=marker,
                linestyle=ls,
                linewidth=1.8,
                markersize=7,
                capsize=3,
            )

        ax_miss.set_title(title)
        ax_miss.set_ylabel("VoIP Miss Rate (>4 ms + Loss, %)")
        ax_miss.grid(True, linestyle=":", alpha=0.6)
        ax_miss.set_ylim(bottom=0)

        ax_tcp.set_ylabel("Bulk TCP Throughput (Mbps)")
        ax_tcp.set_xticks(x, phase_labels)
        ax_tcp.grid(True, linestyle=":", alpha=0.6)
        ax_tcp.set_ylim(bottom=0)

    handles, labels = axes[0, 0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper center", ncol=4, frameon=False, bbox_to_anchor=(0.5, 0.96))
    fig.suptitle("Fig. 9: Voice Jitter & Talk-Spurt Sensitivity (AP-only, 5 seeds, 95% CI)", y=0.995)
    fig.tight_layout(rect=(0, 0, 1, 0.92))
    out_path = out_dir / "fig9_jitter_sensitivity.png"
    fig.savefig(out_path, dpi=200)
    plt.close(fig)
    print(f"[plot_extension] Saved {out_path}")


def plot_fig10_overview(groups: dict[tuple[str, int, str], list[dict]], out_dir: Path) -> None:
    scenarios = ["A", "s1", "s2a", "s2b", "s3", "s4"]
    sc_labels = ["Exp A\n(1 AP)", "S1\n(Home)", "S2a\n(AC_VO)", "S2b\n(AC_BE)", "S3\n(Roam)", "S4\n(OBSS)"]
    methods = ["four-delay", "vaaa-window", "vaaa-practical"]

    fig, axes = plt.subplots(2, 2, figsize=(13, 7.5))
    x = np.arange(len(scenarios))
    w = 0.25

    for col, (phase, phase_title) in enumerate([(-1, "Continuous Voice"), (3000, "Talk Spurts ±3 ms Jitter")]):
        ax_miss = axes[0, col]
        ax_tcp = axes[1, col]

        for idx, m in enumerate(methods):
            label, color, _, _ = METHOD_STYLE[m]
            offset = (idx - 1) * w
            miss_m, miss_e = [], []
            tcp_m, tcp_e = [], []
            for sc in scenarios:
                # Exp A only has continuous voice (-1)
                ph = -1 if sc == "A" else phase
                rs = groups.get((sc, ph, m), [])
                mv = [float(r["miss_pct"]) for r in rs]
                tv = [float(r["mbps"]) for r in rs]
                miss_m.append(float(np.mean(mv)) if mv else 0.0)
                miss_e.append(ci95(mv))
                tcp_m.append(float(np.mean(tv)) if tv else 0.0)
                tcp_e.append(ci95(tv))

            ax_miss.bar(x + offset, miss_m, w, yerr=miss_e, label=label, color=color, capsize=2.5)
            ax_tcp.bar(x + offset, tcp_m, w, yerr=tcp_e, label=label, color=color, capsize=2.5)

        ax_miss.set_title(f"{phase_title} — VoIP Miss Rate (%)")
        ax_miss.set_ylabel("VoIP Miss Rate (>4 ms + Loss, %)")
        ax_miss.set_xticks(x, sc_labels)
        ax_miss.grid(True, axis="y", linestyle=":", alpha=0.6)
        ax_miss.set_ylim(0, 85)

        ax_tcp.set_title(f"{phase_title} — Bulk TCP Throughput (Mbps)")
        ax_tcp.set_ylabel("TCP Throughput (Mbps)")
        ax_tcp.set_xticks(x, sc_labels)
        ax_tcp.grid(True, axis="y", linestyle=":", alpha=0.6)

        if phase == 3000:
            ax_miss.text(0, 74, "*Exp A:\ncont. only", ha="center", fontsize=7.5, color="#555555")

    handles, labels = axes[0, 0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper center", ncol=3, frameon=False, bbox_to_anchor=(0.5, 0.96))
    fig.suptitle("Fig. 10: AP-Only Cross-Scenario Comparison (5 seeds, RngRun 6–10, 95% CI)", y=0.995)
    fig.tight_layout(rect=(0, 0, 1, 0.92))
    out_path = out_dir / "fig10_extension_overview.png"
    fig.savefig(out_path, dpi=200)
    plt.close(fig)
    print(f"[plot_extension] Saved {out_path}")


def main() -> None:
    parser = argparse.ArgumentParser(description="Plot PR #11 AP-only & jitter extension figures")
    parser.add_argument("--input-csv", type=Path, default=Path("out/wifi-sweet-spot/task/core-runs.csv"))
    parser.add_argument("--output-dir", type=Path, default=Path("out/wifi-sweet-spot/figures"))
    args = parser.parse_args()

    args.output_dir.mkdir(parents=True, exist_ok=True)
    groups = load_rows(args.input_csv)
    if not groups:
        raise SystemExit(f"No rows found in {args.input_csv}")

    plot_fig9_jitter(groups, args.output_dir)
    plot_fig10_overview(groups, args.output_dir)


if __name__ == "__main__":
    main()
