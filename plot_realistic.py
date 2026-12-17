#!/usr/bin/env python3
"""Plot the VAAA S1–S4 results after tools/vaaa_study.py collect.

Run python3 scratch/wifi-sweet-spot/plot_realistic.py from the ns-3 root.
Use explicit --input-dir and --output-dir for historical results.
"""

from __future__ import annotations

import argparse
import csv
import json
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

ALGO_ORDER = ["vaaa", "vaaa-window", "four-delay", "noagg", "always", "m1", "m1-orig", "m2", "m2-double"]
# Okabe-Ito colorblind-safe palette (high-contrast solid colors + distinct markers)
ALGO_STYLE = {
    "noagg": ("No-Agg", "#4D4D4D", "o"),
    "always": ("Always-Agg", "#D55E00", "s"),
    "m1": ("Method #1", "#009E73", "^"),
    "m1-orig": ("Method #1 (v199)", "#8C564B", "v"),
    "m2": ("Method #2", "#E69F00", "D"),
    "vaaa": ("VAAA", "#0072B2", "P"),
    "vaaa-window": ("VAAA-Window (AP-only)", "#0072B2", "P"),
    "m2-double": ("Method #2 (2.0)", "#56B4E9", "x"),
    "four-delay": ("Four-Delay", "#CC79A7", "*"),
}


def ci95(vals: list[float]) -> float:
    n = len(vals)
    if n < 2:
        return 0.0
    sd = float(np.std(vals, ddof=1))
    return T_CRIT_95.get(n - 1, 1.96) * sd / math.sqrt(n)


def mean_std_str(vals: list[float], fmt: str = ".2f") -> str:
    if not vals:
        return "—"
    m = float(np.mean(vals))
    s = float(np.std(vals, ddof=1)) if len(vals) > 1 else 0.0
    return f"{m:{fmt}} ± {s:{fmt}}"


def voip_metric(run: dict, key: str, group: str = "voip_all") -> float:
    """Read exact pooled-packet VoIP metric from udp_aggregates (fallback to per-flow average)."""
    agg = run.get("udp_aggregates", {}).get(group)
    if agg and agg.get("rx_packets", 0) > 0:
        return float(agg[key])
    vals = [v[key] for k, v in run.get("udp_flows", {}).items() if "voip" in k and v["rx_packets"] > 0]
    return float(np.mean(vals)) if vals else float("nan")


def game_metric(run: dict, key: str) -> float:
    agg = run.get("udp_aggregates", {}).get("game_all")
    if agg and agg.get("rx_packets", 0) > 0:
        return float(agg[key])
    vals = [v[key] for k, v in run.get("udp_flows", {}).items() if "game" in k and v["rx_packets"] > 0]
    return float(np.mean(vals)) if vals else float("nan")


def load_runs(input_dir: Path) -> list[tuple[Path, dict]]:
    runs: list[tuple[Path, dict]] = []
    for p in sorted(input_dir.glob("*/*_summary.json")):
        runs.append((p, json.loads(p.read_text())))
    return runs


def plot_fig3_pareto(primary: dict[tuple[str, str], list[dict]], out_dir: Path) -> None:
    scenarios = [sc for sc in ["s1", "s2a", "s2b", "s3", "s4"] if any((sc, a) in primary for a in ALGO_ORDER)]
    algos = [a for a in ALGO_ORDER if any((sc, a) in primary for sc in scenarios)]
    if not scenarios or not algos:
        return

    sc_labels = {
        "s1": "S1: Living Room\n(Mixed)",
        "s2a": "S2a: Multitask\n(AC_VO + FIFO)",
        "s2b": "S2b: Multitask\n(AC_BE + FIFO)",
        "s3": "S3: Roaming\n(2 AP)",
        "s4": "S4: Neighbor\n(OBSS Ch 36)",
    }

    fig, (ax_lat, ax_thr) = plt.subplots(2, 1, figsize=(12.5, 7.6), sharex=True)
    x = np.arange(len(scenarios))
    n_algos = len(algos)
    w = min(0.13, 0.80 / max(n_algos, 1))

    for idx, algo in enumerate(algos):
        label, color, _ = ALGO_STYLE[algo]
        offset = (idx - (n_algos - 1) / 2.0) * w
        lat_m, lat_e = [], []
        thr_m, thr_e = [], []
        for sc in scenarios:
            runs = primary.get((sc, algo), [])
            xs = [voip_metric(r, "p95_delay_ms") for r in runs]
            xs = [v for v in xs if not math.isnan(v)]
            ys = [r["tcp"]["total_mbps"] for r in runs]
            lat_m.append(float(np.mean(xs)) if xs else float("nan"))
            lat_e.append(ci95(xs))
            thr_m.append(float(np.mean(ys)) if ys else 0.0)
            thr_e.append(ci95(ys))

        ax_lat.bar(x + offset, lat_m, w, yerr=lat_e, label=label, color=color, alpha=0.92, capsize=2)
        ax_thr.bar(x + offset, thr_m, w, yerr=thr_e, label=label, color=color, alpha=0.92, capsize=2)

    ax_lat.set_yscale("log")
    ax_lat.set_ylim(1.0, 150.0)
    ax_lat.set_yticks([1, 2, 4, 10, 20, 50, 100])
    ax_lat.get_yaxis().set_major_formatter(plt.ScalarFormatter())
    ax_lat.axhline(4.0, color="red", linestyle="--", linewidth=1.2, alpha=0.8, label="4 ms budget")
    ax_lat.set_ylabel("VoIP P95 Delay (ms, log)")
    ax_lat.set_title("(a) VoIP P95 Delay Across Scenarios [Lower is Better]")
    ax_lat.grid(True, axis="y", which="both", linestyle=":", alpha=0.55)

    ax_thr.set_ylabel("Bulk TCP Throughput (Mbps)")
    ax_thr.set_title("(b) Bulk TCP Throughput Across Scenarios [Higher is Better]")
    ax_thr.set_xticks(x, [sc_labels[sc] for sc in scenarios])
    ax_thr.grid(True, axis="y", linestyle=":", alpha=0.6)

    handles, labels = ax_lat.get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper center", ncol=min(len(labels), 7), frameon=False, bbox_to_anchor=(0.5, 0.96), fontsize=9)
    fig.suptitle("Fig. 3: Cross-Scenario VoIP Delay & Bulk TCP Throughput Overview (5 seeds, 95% CI)", y=0.995)
    fig.tight_layout(rect=(0, 0, 1, 0.92), h_pad=1.6)
    fig.savefig(out_dir / "fig3_pareto.png", dpi=200)
    plt.close(fig)
    print(f"[plot_realistic] Saved {out_dir / 'fig3_pareto.png'}")


def plot_fig4_s1_waveform(runs_by_path: list[tuple[Path, dict]], out_dir: Path) -> None:
    # Pick seed 1 primary runs from s1 (all 6 strategies in a 2x3 grid, direct per-packet VoIP delay)
    panel_order = ["noagg", "always", "m1", "m2", "four-delay", "vaaa"]
    by_algo = {}
    for p, r in runs_by_path:
        if r["scenario"] == "s1" and r["control_stas"] and r["rng_run"] == 1 and r["algo"] in panel_order:
            by_algo[r["algo"]] = (p, r)
    present = [a for a in panel_order if a in by_algo]
    if not present:
        return

    ncols = 3
    nrows = (len(present) + ncols - 1) // ncols
    fig, axes = plt.subplots(nrows, ncols, figsize=(15.0, 3.8 * nrows), sharex=True, sharey=True, squeeze=False)
    axes_flat = axes.flatten()
    letters = "abcdef"

    for idx, algo in enumerate(present):
        ax = axes_flat[idx]
        p, r = by_algo[algo]
        label, color, _ = ALGO_STYLE[algo]
        pkt_csv = Path(str(p).replace("_summary.json", "_packets.csv"))
        ts_raw, d_raw = [], []
        if pkt_csv.exists():
            with pkt_csv.open() as f:
                for row in csv.DictReader(f):
                    if "voip" in row["flow"]:
                        t = float(row["rx_s"])
                        d = float(row["delay_ms"])
                        if 10.0 <= t < 35.0:
                            ts_raw.append(t)
                            d_raw.append(d)
        if ts_raw:
            ax.plot(ts_raw, d_raw, color=color, alpha=0.85, linewidth=0.85)
        ax.axhline(4.0, color="red", linestyle="--", linewidth=1.1, alpha=0.9)

        tcp_mbps = r["tcp"]["total_mbps"]
        mean_d = float(np.mean(d_raw)) if d_raw else float("nan")
        std_d = float(np.std(d_raw, ddof=1)) if len(d_raw) > 1 else float("nan")
        ax.text(
            0.97,
            0.94,
            f"TCP: {tcp_mbps:.1f} Mbps\nMean: {mean_d:.2f} ms | Jitter: {std_d:.2f} ms",
            transform=ax.transAxes,
            ha="right",
            va="top",
            fontsize=8.5,
            bbox=dict(boxstyle="round,pad=0.3", facecolor="white", edgecolor="#cccccc", alpha=0.92),
        )
        ax.set_title(f"({letters[idx]}) {label}", fontweight="bold", fontsize=11)
        ax.set_xlim(10.0, 35.0)
        ax.set_ylim(0.0, 15.0)
        ax.grid(True, linestyle=":", alpha=0.6)
        if idx % ncols == 0:
            ax.set_ylabel("VoIP Packet Delay (ms)")
        if idx >= (nrows - 1) * ncols:
            ax.set_xlabel("Simulation Time (s)")

    for unused in axes_flat[len(present):]:
        unused.axis("off")

    fig.suptitle("Fig. 4: Scenario 1 Per-Packet VoIP Delay by Strategy (Seed 1, 10–35 s)", fontsize=13, fontweight="bold", y=0.99)
    fig.tight_layout(rect=(0, 0, 1, 0.95))
    fig.savefig(out_dir / "fig4_s1_waveform.png", dpi=200)
    plt.close(fig)
    print(f"[plot_realistic] Saved {out_dir / 'fig4_s1_waveform.png'}")


def plot_fig5_s1_qoe(primary: dict[tuple[str, str], list[dict]], ablation_ap_only: dict[str, list[dict]], out_dir: Path) -> None:
    algos = [a for a in ALGO_ORDER if ("s1", a) in primary]
    if not algos:
        return
    fig, axes = plt.subplots(2, 2, figsize=(12.2, 8.0))
    ax_voip, ax_game = axes[0]
    ax_4k, ax_abl = axes[1]
    x = np.arange(len(algos))
    labels = [ALGO_STYLE[a][0] for a in algos]

    def annotate_bars(ax, bars, errs, fmt="{:.1f}", pad_frac=0.03):
        ymax = max((b.get_height() + e for b, e in zip(bars, errs)), default=1.0)
        ymax = max(ymax, 1.0)
        ax.set_ylim(0, ymax * 1.20)
        pad = ymax * pad_frac
        for b, e in zip(bars, errs):
            h = b.get_height()
            ax.text(b.get_x() + b.get_width() / 2, h + e + pad, fmt.format(h), ha="center", va="bottom", fontsize=8)

    # (a) VoIP >4ms violation rate (unified green)
    vals = [[voip_metric(r, "over_4ms_pct") for r in primary[("s1", a)]] for a in algos]
    means = [float(np.mean(v)) for v in vals]
    errs = [ci95(v) for v in vals]
    bars = ax_voip.bar(x, means, yerr=errs, color="#2ca02c", alpha=0.88, capsize=3)
    annotate_bars(ax_voip, bars, errs, "{:.1f}%")
    ax_voip.set_title("(a) VoIP >4 ms Violation Rate (%) [Lower is Better]")
    ax_voip.set_ylabel("Violation Rate (%)")
    ax_voip.set_xticks(x, labels, rotation=28, ha="right")
    ax_voip.grid(True, axis="y", linestyle=":", alpha=0.6)

    # (b) Gaming P99 delay (unified blue)
    vals = [[game_metric(r, "p99_delay_ms") for r in primary[("s1", a)]] for a in algos]
    means = [float(np.mean(v)) for v in vals]
    errs = [ci95(v) for v in vals]
    bars = ax_game.bar(x, means, yerr=errs, color="#1f77b4", alpha=0.88, capsize=3)
    annotate_bars(ax_game, bars, errs, "{:.0f}")
    ax_game.set_title("(b) Gaming UDP P99 Delay (ms) [Lower is Better]")
    ax_game.set_ylabel("P99 Delay (ms)")
    ax_game.set_xticks(x, labels, rotation=28, ha="right")
    ax_game.grid(True, axis="y", linestyle=":", alpha=0.6)

    # (c) 4K Rebuffer-free ratio (unified orange)
    vals = [[r["chunks_4k"]["rebuffer_free_pct"] for r in primary[("s1", a)]] for a in algos]
    means = [float(np.mean(v)) for v in vals]
    errs = [ci95(v) for v in vals]
    bars = ax_4k.bar(x, means, yerr=errs, color="#ff7f0e", alpha=0.88, capsize=3)
    annotate_bars(ax_4k, bars, errs, "{:.1f}%")
    ax_4k.set_ylim(0, 118)
    ax_4k.set_title("(c) 4K Streaming Rebuffer-Free Ratio (%) [Higher is Better]")
    ax_4k.set_ylabel("Rebuffer-Free Ratio (%)")
    ax_4k.set_xticks(x, labels, rotation=28, ha="right")
    ax_4k.grid(True, axis="y", linestyle=":", alpha=0.6)

    # (d) Control scope ablation: AP-only vs AP+STA
    if ablation_ap_only:
        ab_algos = [
            a
            for a in algos
            if a in ablation_ap_only and any(r["control_stas"] for r in primary[("s1", a)])
        ]
        xa = np.arange(len(ab_algos))
        w = 0.35
        bi = [float(np.mean([voip_metric(r, "p95_delay_ms") for r in primary[("s1", a)]])) for a in ab_algos]
        ap = [float(np.mean([voip_metric(r, "p95_delay_ms") for r in ablation_ap_only[a]])) for a in ab_algos]
        b1 = ax_abl.bar(xa - w / 2, ap, w, label="AP-only control", color="#8c564b", alpha=0.9)
        b2 = ax_abl.bar(xa + w / 2, bi, w, label="AP + STA control", color="#17becf", alpha=0.9)
        ymax = max(ap + bi, default=1.0)
        ax_abl.set_ylim(0, ymax * 1.25)
        for b in list(b1) + list(b2):
            h = b.get_height()
            ax_abl.text(b.get_x() + b.get_width() / 2, h + ymax * 0.02, f"{h:.1f}", ha="center", va="bottom", fontsize=8)
        ax_abl.axhline(4.0, color="red", linestyle="--", linewidth=1.0, alpha=0.7, label="4 ms budget")
        ax_abl.set_title("(d) Control Scope Ablation: VoIP P95 Delay (ms)")
        ax_abl.set_ylabel("VoIP P95 Delay (ms)")
        ax_abl.set_xticks(xa, [ALGO_STYLE[a][0] for a in ab_algos], rotation=28, ha="right")
        ax_abl.legend(fontsize=8, loc="upper left")
    else:
        ax_abl.axis("off")
    ax_abl.grid(True, axis="y", linestyle=":", alpha=0.6)

    fig.suptitle("Fig. 5: Scenario 1 Multi-Application QoE & Control Ablation (5 seeds, 95% CI)")
    fig.tight_layout()
    fig.savefig(out_dir / "fig5_s1_qoe_ablation.png", dpi=200)
    plt.close(fig)
    print(f"[plot_realistic] Saved {out_dir / 'fig5_s1_qoe_ablation.png'}")


def plot_fig6_s2_cdf(runs_by_path: list[tuple[Path, dict]], out_dir: Path) -> None:
    has_s2 = any(r["scenario"] in ("s2a", "s2b") for _, r in runs_by_path)
    if not has_s2:
        return
    fig, (ax_a, ax_b) = plt.subplots(1, 2, figsize=(11.5, 4.5), sharey=True)
    for sc, ax, title in [
        ("s2a", ax_a, "S2a: With QoS (AC_VO + FIFO)"),
        ("s2b", ax_b, "S2b: Without QoS (AC_BE + FIFO)"),
    ]:
        for algo in ALGO_ORDER:
            delays: list[float] = []
            for p, r in runs_by_path:
                if r["scenario"] != sc or r["algo"] != algo:
                    continue
                pkt_csv = Path(str(p).replace("_summary.json", "_packets.csv"))
                if not pkt_csv.exists():
                    continue
                with pkt_csv.open() as f:
                    for row in csv.DictReader(f):
                        if "voip" in row["flow"]:
                            delays.append(max(0.05, float(row["delay_ms"])))
            if not delays:
                continue
            arr = np.sort(delays)
            cdf = np.linspace(0.0, 100.0, len(arr))
            label, color, _ = ALGO_STYLE[algo]
            lw = 2.0 if algo.startswith("vaaa") else 1.5
            ax.plot(arr, cdf, label=label, color=color, linewidth=lw)
        ax.set_xscale("log")
        ax.axvline(4.0, color="gray", linestyle="--", linewidth=1.0)
        ax.axhline(95.0, color="gray", linestyle=":", linewidth=1.0)
        ax.set_title(title)
        ax.set_xlabel("UDP Packet Delay (ms, log scale)")
        ax.grid(True, linestyle=":", alpha=0.6)
        ax.legend(fontsize=8)
    ax_a.set_ylabel("CDF (%)")
    fig.suptitle("Fig. 6: Scenario 2 Single-Device Multitasking Delay CDF")
    fig.tight_layout()
    fig.savefig(out_dir / "fig6_s2_cdf.png", dpi=200)
    plt.close(fig)
    print(f"[plot_realistic] Saved {out_dir / 'fig6_s2_cdf.png'}")


def plot_fig7_s3_handoff(runs_by_path: list[tuple[Path, dict]], out_dir: Path) -> None:
    s3_runs = [
        (p, r)
        for p, r in runs_by_path
        if r["scenario"] == "s3" and int(r["reset_on_handoff"]) == 1
    ]
    if not s3_runs:
        return
    bins = np.linspace(-3.0, 5.0, 33)  # 0.25 s bins
    centers = 0.5 * (bins[:-1] + bins[1:])

    groups: dict[str, list[tuple[Path, dict]]] = defaultdict(list)
    for p, r in s3_runs:
        groups[r["algo"]].append((p, r))

    order_idx = {a: i for i, a in enumerate(ALGO_ORDER)}
    sorted_algos = sorted(groups.keys(), key=lambda a: order_idx.get(a, 99))

    fig, (ax, ax_tcp) = plt.subplots(1, 2, figsize=(13.5, 4.8), gridspec_kw={"width_ratios": [1.85, 1.0]})
    plotted = False
    for algo in sorted_algos:
        items = groups[algo]
        bin_vals: list[list[float]] = [[] for _ in range(len(centers))]
        for p, _ in items:
            ho_csv = Path(str(p).replace("_summary.json", "_handoffs.csv"))
            pkt_csv = Path(str(p).replace("_summary.json", "_packets.csv"))
            if not ho_csv.exists() or not pkt_csv.exists():
                continue
            ho_times = []
            with ho_csv.open() as f:
                for row in csv.DictReader(f):
                    ho_times.append(float(row["time_s"]))
            if not ho_times:
                continue
            with pkt_csv.open() as f:
                for row in csv.DictReader(f):
                    if "voip_up" not in row["flow"]:
                        continue
                    rx = float(row["rx_s"])
                    d = float(row["delay_ms"])
                    for ht in ho_times:
                        dt = rx - ht
                        if -3.0 <= dt <= 5.0:
                            bi = int((dt + 3.0) / 0.25)
                            if 0 <= bi < len(centers):
                                bin_vals[bi].append(d)
        means = [float(np.mean(v)) if v else float("nan") for v in bin_vals]
        if any(not math.isnan(m) for m in means):
            base_label, color, marker = ALGO_STYLE.get(algo, (algo, None, "o"))
            if algo == "noagg":
                ax.plot(centers, means, linestyle="--", linewidth=1.6, color=color, alpha=0.95, label=f"{base_label} (ref)", zorder=6)
            elif algo.startswith("vaaa"):
                ax.plot(centers, means, linestyle="-", marker=marker, markersize=4.8, linewidth=2.2, color=color, label=base_label, zorder=5)
            else:
                ax.plot(centers, means, linestyle="-", marker="o", markersize=3, linewidth=1.4, color=color, alpha=0.88, label=base_label, zorder=3)
            plotted = True

    if not plotted:
        plt.close(fig)
        return
    ax.axvline(0.0, color="red", linestyle="--", linewidth=1.2, label="Handoff event (t = 0)")
    ax.axhline(4.0, color="gray", linestyle=":", linewidth=1.0, label="4 ms budget")
    ax.set_title("(a) Event-Aligned VoIP Uplink Delay Around Handoff")
    ax.set_xlabel("Time Relative to Handoff Δt (s)")
    ax.set_ylabel("VoIP Uplink Delay (ms)")
    ax.grid(True, linestyle=":", alpha=0.6)
    ax.legend(fontsize=8, ncol=2, loc="upper right")

    # (b) S3 Bulk TCP Throughput (unified single color) to contrast VAAA vs No-Agg
    x = np.arange(len(sorted_algos))
    tcp_means = [float(np.mean([r["tcp"]["total_mbps"] for _, r in groups[a]])) for a in sorted_algos]
    tcp_errs = [ci95([r["tcp"]["total_mbps"] for _, r in groups[a]]) for a in sorted_algos]
    bars = ax_tcp.bar(x, tcp_means, yerr=tcp_errs, color="#1f77b4", alpha=0.88, capsize=3)
    ymax = max((m + e for m, e in zip(tcp_means, tcp_errs)), default=1.0)
    ax_tcp.set_ylim(0, ymax * 1.18)
    for b, e in zip(bars, tcp_errs):
        h = b.get_height()
        ax_tcp.text(b.get_x() + b.get_width() / 2, h + e + ymax * 0.02, f"{h:.1f}", ha="center", va="bottom", fontsize=8)
    ax_tcp.set_title("(b) S3 Bulk TCP Throughput (Mbps)")
    ax_tcp.set_ylabel("TCP Throughput (Mbps)")
    ax_tcp.set_xticks(x, [ALGO_STYLE.get(a, (a,))[0] for a in sorted_algos], rotation=30, ha="right")
    ax_tcp.grid(True, axis="y", linestyle=":", alpha=0.6)

    fig.suptitle("Fig. 7: Scenario 3 Office Roaming Handoff Recovery & Throughput (5 seeds)")
    fig.tight_layout()
    fig.savefig(out_dir / "fig7_s3_handoff.png", dpi=200)
    plt.close(fig)
    print(f"[plot_realistic] Saved {out_dir / 'fig7_s3_handoff.png'}")


def plot_fig8_s4_obss(primary: dict[tuple[str, str], list[dict]], out_dir: Path) -> None:
    algos = [a for a in ALGO_ORDER if ("s4", a) in primary]
    if not algos:
        return
    fig, (ax_thr, ax_share, ax_lat) = plt.subplots(1, 3, figsize=(15.0, 4.7))
    x = np.arange(len(algos))
    w = 0.35
    labels = [ALGO_STYLE[a][0] for a in algos]

    # (a) Home TCP: S1 vs S4
    s1_thr = [float(np.mean([r["tcp"]["total_mbps"] for r in primary.get(("s1", a), [])])) if ("s1", a) in primary else 0.0 for a in algos]
    s4_thr = [float(np.mean([r["tcp"]["total_mbps"] for r in primary[("s4", a)]])) for a in algos]
    ax_thr.bar(x - w / 2, s1_thr, w, label="S1 (No neighbor)", color="#4c72b0")
    b_s4 = ax_thr.bar(x + w / 2, s4_thr, w, label="S4 (Co-channel OBSS)", color="#dd8452")
    for b in b_s4:
        h = b.get_height()
        ax_thr.text(b.get_x() + b.get_width() / 2, h + 0.8, f"{h:.1f}", ha="center", va="bottom", fontsize=7.5)
    ymax_thr = max(s1_thr + s4_thr, default=1.0)
    ax_thr.set_ylim(0, ymax_thr * 1.24)
    ax_thr.set_title("(a) Home TCP Throughput: S1 vs. S4")
    ax_thr.set_ylabel("TCP Throughput (Mbps)")
    ax_thr.set_xticks(x, labels, rotation=30, ha="right")
    ax_thr.grid(True, axis="y", linestyle=":", alpha=0.6)
    ax_thr.legend(fontsize=8)

    # (b) S4 Channel Share: Home vs Neighbor TCP
    s4_nbr = [float(np.mean([r["tcp"].get("neighbor_mbps", 0.0) for r in primary[("s4", a)]])) for a in algos]
    b_h = ax_share.bar(x - w / 2, s4_thr, w, label="Home TCP", color="#1f77b4")
    b_n = ax_share.bar(x + w / 2, s4_nbr, w, label="Neighbor TCP", color="#999999")
    ymax_share = max(s4_thr + s4_nbr, default=1.0)
    ax_share.set_ylim(0, ymax_share * 1.18)
    for b in b_h:
        h = b.get_height()
        ax_share.text(b.get_x() + b.get_width() / 2, h + ymax_share * 0.015, f"{h:.1f}", ha="center", va="bottom", fontsize=7.5)
    for b in b_n:
        h = b.get_height()
        ax_share.text(b.get_x() + b.get_width() / 2, h + ymax_share * 0.015, f"{h:.0f}", ha="center", va="bottom", fontsize=7.5)
    ax_share.set_title("(b) S4 Channel Share: Home vs. Neighbor")
    ax_share.set_ylabel("TCP Throughput (Mbps)")
    ax_share.set_xticks(x, labels, rotation=30, ha="right")
    ax_share.grid(True, axis="y", linestyle=":", alpha=0.6)
    ax_share.legend(fontsize=8)

    # (c) S4 VoIP P95 Delay & Time at minAmpdu (unified single color, generous headroom)
    s4_p95 = [float(np.mean([voip_metric(r, "p95_delay_ms") for r in primary[("s4", a)]])) for a in algos]
    s4_min = [float(np.mean([r["ampdu"]["min_ratio_pct"] for r in primary[("s4", a)]])) for a in algos]
    bars = ax_lat.bar(x, s4_p95, color="#5b84b1", alpha=0.9)
    ymax_lat = max(s4_p95, default=1.0)
    ax_lat.set_ylim(0, ymax_lat * 1.28)
    for bar, mr, algo in zip(bars, s4_min, algos):
        h = bar.get_height()
        lbl = f"{h:.1f} ms" if algo.startswith("vaaa") else f"{h:.1f} ms\n(min:{mr:.0f}%)"
        ax_lat.text(bar.get_x() + bar.get_width() / 2, h + ymax_lat * 0.025, lbl, ha="center", va="bottom", fontsize=7.5)
    ax_lat.axhline(4.0, color="red", linestyle="--", linewidth=1.0, alpha=0.75, label="4 ms budget")
    ax_lat.set_title("(c) S4 VoIP P95 Delay & minAmpdu Lock")
    ax_lat.set_ylabel("VoIP P95 Delay (ms)")
    ax_lat.set_xticks(x, labels, rotation=30, ha="right")
    ax_lat.grid(True, axis="y", linestyle=":", alpha=0.6)
    ax_lat.legend(fontsize=8, loc="lower right")

    fig.suptitle("Fig. 8: Scenario 4 Co-Channel Neighbor OBSS Robustness (5 seeds)")
    fig.tight_layout()
    fig.savefig(out_dir / "fig8_s4_obss.png", dpi=200)
    plt.close(fig)
    print(f"[plot_realistic] Saved {out_dir / 'fig8_s4_obss.png'}")


def plot_per_scenario_tcp(primary: dict[tuple[str, str], list[dict]], out_dir: Path) -> None:
    """Generate standalone unified-blue TCP throughput bar charts for every scenario."""
    specs = [
        ("s1", "fig_s1_tcp.png", "Scenario 1 (S1): Bulk TCP Throughput (5 seeds, 95% CI)"),
        ("s2a", "fig_s2a_tcp.png", "Scenario 2a (S2a, With QoS): Bulk TCP Throughput (5 seeds, 95% CI)"),
        ("s2b", "fig_s2b_tcp.png", "Scenario 2b (S2b, No QoS): Bulk TCP Throughput (5 seeds, 95% CI)"),
        ("s3", "fig_s3_tcp.png", "Scenario 3 (S3): Background Bulk TCP Throughput (5 seeds, 95% CI)"),
        ("s4", "fig_s4_tcp.png", "Scenario 4 (S4): Home Bulk TCP Throughput (5 seeds, 95% CI)"),
    ]
    for sc, fname, title in specs:
        algos = [a for a in ALGO_ORDER if (sc, a) in primary]
        if not algos:
            continue
        fig, ax = plt.subplots(figsize=(7.2, 4.4))
        x = np.arange(len(algos))
        labels = [ALGO_STYLE[a][0] for a in algos]
        means = [float(np.mean([r["tcp"]["total_mbps"] for r in primary[(sc, a)]])) for a in algos]
        errs = [ci95([r["tcp"]["total_mbps"] for r in primary[(sc, a)]]) for a in algos]
        bars = ax.bar(x, means, yerr=errs, color="#1f77b4", alpha=0.88, capsize=3.5)
        ymax = max((m + e for m, e in zip(means, errs)), default=1.0)
        ax.set_ylim(0, ymax * 1.18)
        for b, e in zip(bars, errs):
            h = b.get_height()
            ax.text(b.get_x() + b.get_width() / 2, h + e + ymax * 0.02, f"{h:.1f}", ha="center", va="bottom", fontsize=9)
        ax.set_title(title, fontweight="bold")
        ax.set_ylabel("TCP Throughput (Mbps)")
        ax.set_xticks(x, labels, rotation=22, ha="right")
        ax.grid(True, axis="y", linestyle=":", alpha=0.6)
        fig.tight_layout()
        fig.savefig(out_dir / fname, dpi=200)
        plt.close(fig)
        print(f"[plot_realistic] Saved {out_dir / fname}")


def write_table2(primary: dict[tuple[str, str], list[dict]], out_dir: Path) -> None:
    lines = [
        "# Table 2: Phase 2 Realistic Scenarios Comprehensive QoE Summary (mean ± std)",
        "",
        "> Notes: `Bulk TCP (Mbps)` excludes 4K chunk streaming traffic. VoIP P95 is computed from exact pooled packets (`up` / `down` shown separately) and includes the 1 ms wired backbone delay. For `s3`, A-MPDU oscillation is measured only on the AP currently serving the roaming phone.",
        "",
        "| Scenario | Algorithm | Bulk TCP (Mbps) | Neighbor TCP (Mbps) | VoIP Up P95 (ms) | VoIP Down P95 (ms) | VoIP >4ms (%) | VoIP Loss (%) | Game P99 (ms) | 4K No-Rebuf (%) | A-MPDU Osc (B) |",
        "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |",
    ]
    for sc in ["s1", "s2a", "s2b", "s3", "s4"]:
        for algo in ALGO_ORDER:
            runs = primary.get((sc, algo), [])
            if not runs:
                continue
            tcp = mean_std_str([r["tcp"]["total_mbps"] for r in runs], ".1f")
            nbr_vals = [r["tcp"].get("neighbor_mbps", 0.0) for r in runs]
            nbr = mean_std_str(nbr_vals, ".1f") if sc == "s4" else "—"
            p95_up = mean_std_str([voip_metric(r, "p95_delay_ms", "voip_up_all") for r in runs], ".2f")
            p95_dn = mean_std_str([voip_metric(r, "p95_delay_ms", "voip_down_all") for r in runs], ".2f")
            o4 = mean_std_str([voip_metric(r, "over_4ms_pct", "voip_all") for r in runs], ".1f")
            loss = mean_std_str([voip_metric(r, "loss_rate_pct", "voip_all") for r in runs], ".2f")
            g99_vals = [game_metric(r, "p99_delay_ms") for r in runs]
            g99_vals = [v for v in g99_vals if not math.isnan(v)]
            g99 = mean_std_str(g99_vals, ".1f") if g99_vals else "—"
            c4k_vals = [r["chunks_4k"]["rebuffer_free_pct"] for r in runs if r["chunks_4k"]["total"] > 0]
            c4k = mean_std_str(c4k_vals, ".1f") if c4k_vals else "—"
            osc = "N/A" if algo.startswith("vaaa") else mean_std_str([r["ampdu"]["oscillation_bytes"] for r in runs], ".0f")
            lines.append(
                f"| `{sc}` | {ALGO_STYLE[algo][0]} | {tcp} | {nbr} | {p95_up} | {p95_dn} | {o4} | {loss} | {g99} | {c4k} | {osc} |"
            )

    table_path = out_dir / "table2_realistic.md"
    table_path.write_text("\n".join(lines) + "\n")
    print(f"[plot_realistic] Saved {table_path}")


def main() -> None:
    parser = argparse.ArgumentParser(description="Plot VAAA and matched baselines for S1–S4")
    parser.add_argument("--input-dir", type=Path, default=Path("out/vaaa-study/realistic"))
    parser.add_argument(
        "--extra-dir",
        type=Path,
        action="append",
        default=[],
        help="Optional extra directory containing <scenario>/*_summary.json (e.g. vaaa-window extension)",
    )
    parser.add_argument(
        "--algos",
        type=str,
        default="",
        help="Optional comma-separated whitelist of algorithms to include (e.g. noagg,always,m1,m2,four-delay,vaaa)",
    )
    parser.add_argument("--output-dir", type=Path, default=Path("out/vaaa-study/figures"))
    args = parser.parse_args()

    args.output_dir.mkdir(parents=True, exist_ok=True)
    runs_by_path = load_runs(args.input_dir)
    for extra in args.extra_dir:
        runs_by_path.extend(load_runs(extra))
    if args.algos:
        allowed = {a.strip() for a in args.algos.split(",") if a.strip()}
        runs_by_path = [(p, r) for p, r in runs_by_path if r["algo"] in allowed]
    if not runs_by_path:
        raise SystemExit(f"No summaries in {args.input_dir}. Run tools/vaaa_study.py collect first.")

    commits = {r.get("git_commit", "unknown") for _, r in runs_by_path}
    if len(commits) > 1:
        print(f"[plot_realistic] WARNING: mixed git commits detected across runs: {sorted(commits)}")
    else:
        print(f"[plot_realistic] All {len(runs_by_path)} runs from git commit: {next(iter(commits))}")

    primary: dict[tuple[str, str], list[dict]] = defaultdict(list)
    ablation_ap_only: dict[str, list[dict]] = defaultdict(list)
    for _, r in runs_by_path:
        if r["control_stas"] and r["reset_on_handoff"]:
            primary[(r["scenario"], r["algo"])].append(r)
        elif r["algo"] == "vaaa-window" and r["reset_on_handoff"]:
            primary[(r["scenario"], r["algo"])].append(r)
        elif r["scenario"] == "s1" and not r["control_stas"]:
            ablation_ap_only[r["algo"]].append(r)

    write_table2(primary, args.output_dir)
    plot_fig3_pareto(primary, args.output_dir)
    plot_fig4_s1_waveform(runs_by_path, args.output_dir)
    plot_fig5_s1_qoe(primary, ablation_ap_only, args.output_dir)
    plot_fig6_s2_cdf(runs_by_path, args.output_dir)
    plot_fig7_s3_handoff(runs_by_path, args.output_dir)
    plot_fig8_s4_obss(primary, args.output_dir)
    plot_per_scenario_tcp(primary, args.output_dir)


if __name__ == "__main__":
    main()
