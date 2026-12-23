#!/usr/bin/env python3
"""Unified plotting script for wifi-sweet-spot (Fig. 1-10 & per-scenario TCP charts).

By default, reads curated datasets from results/ and writes figures to out/figures/
(ignored by Git; pass --output-dir docs/figures or copy manually to update report figures).
Every subcommand also accepts custom input paths (e.g., raw ns-3 outputs under out/wifi-sweet-spot/).

Usage (from ns-3 root or wifi-sweet-spot repo):
  python3 plot.py all
  python3 plot.py exp1       # Fig. 1 (Experiment A time series)
  python3 plot.py exp2       # Fig. 2 (2x2: Phase 1 Exp B + Phase 3 Focused B)
  python3 plot.py realistic  # Fig. 3-8 + standalone fig_s*_tcp.png
  python3 plot.py extension  # Fig. 9-10 (AP-only jitter & cross-scenario overview)
"""

from __future__ import annotations

import argparse
import csv
import gzip
import json
import math
import re
from collections import defaultdict
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.ticker as mticker
import numpy as np
import pandas as pd

REPO_ROOT = Path(__file__).resolve().parent
DEFAULT_RESULTS = REPO_ROOT / "results"
DEFAULT_OUT = REPO_ROOT / "out" / "figures"

# Two-sided 95% Student-t critical values by degrees of freedom (df = n - 1)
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
    14: 2.145,
}


def ci95_t(vals: list[float]) -> float:
    n = len(vals)
    if n < 2:
        return 0.0
    sd = float(np.std(vals, ddof=1))
    return T_CRIT_95.get(n - 1, 1.96) * sd / math.sqrt(n)


def open_packet_csv(summary_path: Path):
    """Open *_packets.csv or *_packets.csv.gz paired with a *_summary.json file."""
    raw = Path(str(summary_path).replace("_summary.json", "_packets.csv"))
    if raw.exists():
        return raw.open("r")
    gz = Path(str(raw) + ".gz")
    if gz.exists():
        return gzip.open(gz, "rt")
    return None


# =============================================================================
# Phase 1 Experiment A (Fig. 1)
# =============================================================================

EXP1_X_MAX_S = 120
EXP1_TCP_YMAX = 70
EXP1_DELAY_YMAX = 0.2
EXP1_TCP_COLOR = "#ED7D31"
EXP1_UDP_COLOR = "#5B9BD5"


def read_kpis(path: Path) -> pd.DataFrame:
    df = pd.read_csv(path, sep="\t")
    df.columns = ["t", "flow", "app", "port", "delay", "jitter", "rx", "lost", "thr"]
    df["delay"] = pd.to_numeric(df["delay"], errors="coerce")
    df["thr"] = pd.to_numeric(df["thr"], errors="coerce")
    return df


def _plot_exp1_panel(ax, df: pd.DataFrame, title: str) -> None:
    voip = df[df["app"] == "VoIP_upload"]
    tcp = df[df["app"] == "TCP_download"].groupby("t")["thr"].sum() / 1e6

    ax.plot(tcp.index, tcp.values, color=EXP1_TCP_COLOR, lw=1.2, label="Throughput TCP")
    ax.set_xlim(0, EXP1_X_MAX_S)
    ax.set_ylim(0, EXP1_TCP_YMAX)
    ax.set_ylabel("Throughput [Mbps]", fontweight="bold")
    ax.set_xlabel("Simulation time [s]", fontweight="bold")
    ax.set_title(title, fontweight="bold", fontsize=11)
    ax.grid(color="#D9D9D9", lw=0.6)
    ax.set_axisbelow(True)

    ax2 = ax.twinx()
    for i, (_, flow) in enumerate(voip.groupby("flow")):
        ax2.plot(
            flow["t"],
            flow["delay"].clip(upper=EXP1_DELAY_YMAX),
            color=EXP1_UDP_COLOR,
            lw=1.0,
            label="delay UDP" if i == 0 else None,
        )
        over = flow[(flow["delay"] > EXP1_DELAY_YMAX) & (flow["t"] <= EXP1_X_MAX_S)]
        if not over.empty:
            ax2.plot(over["t"], [EXP1_DELAY_YMAX] * len(over), "^", color=EXP1_UDP_COLOR, ms=5, clip_on=False)
    ax2.set_ylim(0, EXP1_DELAY_YMAX)
    ax2.set_ylabel("Delay [s]", fontweight="bold")
    ax2.yaxis.set_major_locator(mticker.MultipleLocator(0.02))

    h1, l1 = ax.get_legend_handles_labels()
    h2, l2 = ax2.get_legend_handles_labels()
    ax2.legend(h1 + h2, l1 + l2, loc="upper right", fontsize=8, frameon=False)


def run_exp1(input_dir: Path, output_dir: Path, seed: int = 2) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    specs = [
        ("noagg", "(a) No-Agg"),
        ("always", "(b) Always-Agg"),
        ("m1", "(c) Method #1"),
        ("m2", "(d) Method #2"),
        ("four-delay", "(e) Four-Delay"),
        ("vaaa", "(f) VAAA"),
    ]
    items: list[tuple[Path, str]] = []
    for algo, title in specs:
        kpi = input_dir / f"A_algo-{algo}_ctrlsta-1_resetho-1_seed-{seed}" / "run_paper_KPIs.txt"
        if kpi.is_file():
            items.append((kpi, title))
    # Fallback for standalone sh/exp1.sh layout (fig2a_seed-2_KPIs.txt, etc.)
    if not items:
        for name, title in [("fig2a", "(a) No-Agg"), ("fig2b", "(b) Always-Agg"), ("fig2c", "(c) Method #1"), ("fig2d", "(d) Four-Delay")]:
            kpi = input_dir / f"{name}_seed-{seed}_KPIs.txt"
            if kpi.is_file():
                items.append((kpi, title))
    if not items:
        raise SystemExit(f"[plot:exp1] No KPIs files found in {input_dir}")

    ncols = 2
    nrows = (len(items) + ncols - 1) // ncols
    fig, axes = plt.subplots(nrows, ncols, figsize=(12.5, 3.6 * nrows), squeeze=False)
    axes_flat = axes.flatten()
    for ax, (path, title) in zip(axes_flat, items):
        _plot_exp1_panel(ax, read_kpis(path), title)
    for unused in axes_flat[len(items) :]:
        unused.axis("off")

    fig.suptitle(
        f"Experiment A Single-AP Time Series (ns-3.48, Seed {seed}, First {EXP1_X_MAX_S} s)",
        fontsize=13,
        fontweight="bold",
    )
    fig.tight_layout(rect=(0, 0, 1, 0.96))
    out = output_dir / "fig1_exp1_timeseries.png"
    fig.savefig(out, dpi=180)
    plt.close(fig)
    print(f"[plot:exp1] Saved {out}")


# =============================================================================
# Experiment B Merged 2x2 Scaling (Fig. 2: Phase 1 Baseline + Phase 3 Focused B)
# =============================================================================

EXP2_PRESETS = {
    "test411": ("No-Agg", "#4D4D4D", "o"),
    "test412": ("Always-Agg", "#D55E00", "s"),
    "test431": ("Method #1", "#009E73", "^"),
    "test521": ("Method #2", "#E69F00", "D"),
    "test_four_delay": ("Four-Delay", "#CC79A7", "*"),
}

EXT_METHOD_STYLE = {
    "four-delay": ("Four-Delay (AP-only)", "#CC79A7", "*", "-"),
    "vaaa": ("VAAA (Original)", "#4D4D4D", "s", "--"),
    "vaaa-window": ("VAAA-Window", "#0072B2", "P", "-"),
    "vaaa-practical": ("VAAA-Practical", "#E69F00", "D", "-"),
    "vaaa-window-practical": ("VAAA-Window-Practical (Refined)", "#009E73", "^", "-"),
}

EXT_METHOD_ALIASES = {
    "Four-Delay": "four-delay",
    "VAAA Practical": "vaaa-practical",
    "Refined Window Practical": "vaaa-window-practical",
    "VAAA Window Practical": "vaaa-window-practical",
}


def normalize_ext_method(raw: str) -> str:
    return EXT_METHOD_ALIASES.get(raw.strip(), raw.strip())


def load_ext_rows(csv_path: Path) -> dict[tuple[str, int, str], list[dict]]:
    groups: dict[tuple[str, int, str], list[dict]] = defaultdict(list)
    with csv_path.open() as f:
        for row in csv.DictReader(f):
            groups[(row["scenario"], int(row["phase_us"]), normalize_ext_method(row["method"]))].append(row)
    return groups


def _parse_exp2_average(path: Path) -> dict[int, list[tuple[float, float]]]:
    data: dict[int, list[tuple[float, float]]] = defaultdict(list)
    seen: set[tuple[int, int]] = set()
    for line in path.read_text().splitlines():
        if not line.strip():
            continue
        parts = line.split("\t")
        m = re.search(r"TcpDownUsers-(\d+)_seed-(\d+)", parts[0])
        if not m:
            continue
        n_users, seed = int(m.group(1)), int(m.group(2))
        if (n_users, seed) in seen:
            continue
        seen.add((n_users, seed))
        kv = {parts[i].strip(): parts[i + 1].strip() for i in range(1, len(parts) - 1, 2)}
        try:
            voip_ms = float(kv["Average VoIP upload latency [s]"]) * 1000.0
            tcp_mbps = float(kv["Total TCP download throughput [bps]"]) / 1e6
        except (KeyError, ValueError):
            continue
        data[n_users].append((voip_ms, tcp_mbps))
    return data


def run_exp2(exp2_dir: Path, b_focused_csv: Path | None, output_dir: Path) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    loaded: dict[str, dict[int, list[tuple[float, float]]]] = {}
    for preset in EXP2_PRESETS:
        fpath = exp2_dir / f"{preset}_average.txt"
        if fpath.exists():
            parsed = _parse_exp2_average(fpath)
            if parsed:
                loaded[preset] = parsed
    if not loaded:
        raise SystemExit(f"[plot:exp2] No *_average.txt found in {exp2_dir}")

    has_b = b_focused_csv is not None and b_focused_csv.exists()
    nrows = 2 if has_b else 1
    fig, axes = plt.subplots(nrows, 2, figsize=(12.2, 4.6 * nrows), squeeze=False)

    # Keep the stock comparison separate from the CCA-only retries.
    ax_lat, ax_thr = axes[0, 0], axes[0, 1]
    for preset, by_n in loaded.items():
        label, color, marker = EXP2_PRESETS[preset]
        if preset == "test411" and {n: len(v) for n, v in by_n.items()} == {4: 3, 8: 3, 12: 3, 16: 2, 20: 2}:
            label += " (2 seeds at 16, 20)"
        ns = sorted(by_n.keys())
        lat_m = [float(np.mean([v[0] for v in by_n[n]])) for n in ns]
        lat_e = [ci95_t([v[0] for v in by_n[n]]) for n in ns]
        thr_m = [float(np.mean([v[1] for v in by_n[n]])) for n in ns]
        thr_e = [ci95_t([v[1] for v in by_n[n]]) for n in ns]
        ax_lat.errorbar(ns, lat_m, yerr=lat_e, label=label, color=color, marker=marker, linewidth=1.8, capsize=3)
        ax_thr.errorbar(ns, thr_m, yerr=thr_e, label=label, color=color, marker=marker, linewidth=1.8, capsize=3)

    ax_lat.axhline(4.0, color="gray", linestyle="--", linewidth=1.2, label="Latency budget (4 ms)")
    ax_lat.set_title("(a) Phase 1 Baseline: VoIP Average Delay (stock ns-3.48)")
    ax_lat.set_xlabel("Concurrent Users per Traffic Type (N)")
    ax_lat.set_ylabel("VoIP Average Delay (ms)")
    ax_lat.set_xticks([4, 8, 12, 16, 20])
    ax_lat.set_ylim(bottom=0)
    ax_lat.grid(True, linestyle=":", alpha=0.6)
    ax_lat.legend(fontsize=8)

    ax_thr.set_title("(b) Phase 1 Baseline: Aggregate TCP Throughput")
    ax_thr.set_xlabel("Concurrent Users per Traffic Type (N)")
    ax_thr.set_ylabel("Total TCP Throughput (Mbps)")
    ax_thr.set_xticks([4, 8, 12, 16, 20])
    ax_thr.set_ylim(bottom=0)
    ax_thr.grid(True, linestyle=":", alpha=0.6)
    ax_thr.legend(fontsize=8)

    # Bottom row: Phase 3 AP-only Experiment B (patched ns-3.48, 5 seeds)
    if has_b and b_focused_csv is not None:
        b_groups = load_ext_rows(b_focused_csv)
        loads = [4, 8, 12, 16, 20]
        ax_miss, ax_btcp = axes[1, 0], axes[1, 1]
        has_ideal = any(b_groups.get((f"B{n}", -1, "vaaa"), []) for n in loads)
        b_methods = (["vaaa-window"] if has_ideal else []) + [
            "four-delay",
            "vaaa-practical",
            "vaaa-window-practical",
        ]
        for m in b_methods:
            label, color, marker, ls = EXT_METHOD_STYLE[m]
            if m == "vaaa-window" and has_ideal:
                label = "VAAA / VAAA-Window (Ideal)"
                ls = "--"
            miss_m, miss_e, tcp_m, tcp_e = [], [], [], []
            for n in loads:
                rs = b_groups.get((f"B{n}", -1, m), [])
                mv = [float(r["miss_pct"]) for r in rs]
                tv = [float(r["mbps"]) for r in rs]
                miss_m.append(float(np.mean(mv)) if mv else float("nan"))
                miss_e.append(ci95_t(mv))
                tcp_m.append(float(np.mean(tv)) if tv else float("nan"))
                tcp_e.append(ci95_t(tv))
            ax_miss.errorbar(loads, miss_m, yerr=miss_e, label=label, color=color, marker=marker, linestyle=ls, linewidth=2.0, markersize=7, capsize=3)
            ax_btcp.errorbar(loads, tcp_m, yerr=tcp_e, label=label, color=color, marker=marker, linestyle=ls, linewidth=2.0, markersize=7, capsize=3)

        ax_miss.set_title("(c) Phase 3 AP-Only Exp B: VoIP 4 ms Miss Rate (5 seeds)")
        ax_miss.set_xlabel("Concurrent Users per Traffic Type (N)")
        ax_miss.set_ylabel("VoIP Miss Rate (>4 ms + Loss, %)")
        ax_miss.set_xticks(loads)
        ax_miss.set_ylim(bottom=0)
        ax_miss.grid(True, linestyle=":", alpha=0.6)
        ax_miss.legend(fontsize=8)

        ax_btcp.set_title("(d) Phase 3 AP-Only Exp B: Aggregate TCP Throughput")
        ax_btcp.set_xlabel("Concurrent Users per Traffic Type (N)")
        ax_btcp.set_ylabel("Total TCP Throughput (Mbps)")
        ax_btcp.set_xticks(loads)
        ax_btcp.set_ylim(bottom=0)
        ax_btcp.grid(True, linestyle=":", alpha=0.6)
        ax_btcp.legend(fontsize=8)

    fig.suptitle("Experiment B 16-AP Multi-User Scaling (95% CI, Student-t)", fontsize=13, fontweight="bold", y=0.995)
    fig.tight_layout(rect=(0, 0, 1, 0.965))
    out = output_dir / "fig2_exp2_scaling.png"
    fig.savefig(out, dpi=200)
    plt.close(fig)
    print(f"[plot:exp2] Saved {out}")


# =============================================================================
# Phase 2 Realistic Scenarios (Fig. 3-8 + fig_s*_tcp.png)
# =============================================================================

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
    fig.suptitle("Cross-Scenario VoIP Delay & Bulk TCP Throughput Overview (5 seeds, 95% CI)", y=0.995)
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
        pkt_ctx = open_packet_csv(p)
        ts_raw, d_raw = [], []
        if pkt_ctx is not None:
            with pkt_ctx as f:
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

    fig.suptitle("Scenario 1 Per-Packet VoIP Delay by Strategy (Seed 1, 10–35 s)", fontsize=13, fontweight="bold", y=0.99)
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

    fig.suptitle("Scenario 1 Multi-Application QoE & Control Ablation (5 seeds, 95% CI)")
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
                pkt_ctx = open_packet_csv(p)
                if pkt_ctx is None:
                    continue
                with pkt_ctx as f:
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
    fig.suptitle("Scenario 2 Single-Device Multitasking Delay CDF")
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
            pkt_ctx = open_packet_csv(p)
            if not ho_csv.exists() or pkt_ctx is None:
                continue
            ho_times = []
            with ho_csv.open() as f:
                for row in csv.DictReader(f):
                    ho_times.append(float(row["time_s"]))
            if not ho_times:
                continue
            with pkt_ctx as f:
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

    fig.suptitle("Scenario 3 Office Roaming Handoff Recovery & Throughput (5 seeds)")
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

    fig.suptitle("Scenario 4 Co-Channel Neighbor OBSS Robustness (5 seeds)")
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




def run_realistic(input_dir: Path, output_dir: Path, write_table: bool = False) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    runs_by_path = load_runs(input_dir)
    if not runs_by_path:
        raise SystemExit(f"[plot:realistic] No *_summary.json found under {input_dir}")

    primary: dict[tuple[str, str], list[dict]] = defaultdict(list)
    ablation_ap_only: dict[str, list[dict]] = defaultdict(list)
    for _, r in runs_by_path:
        if r["control_stas"] and r["reset_on_handoff"]:
            primary[(r["scenario"], r["algo"])].append(r)
        elif r["scenario"] == "s1" and not r["control_stas"]:
            ablation_ap_only[r["algo"]].append(r)

    plot_fig3_pareto(primary, output_dir)
    plot_fig4_s1_waveform(runs_by_path, output_dir)
    plot_fig5_s1_qoe(primary, ablation_ap_only, output_dir)
    plot_fig6_s2_cdf(runs_by_path, output_dir)
    plot_fig7_s3_handoff(runs_by_path, output_dir)
    plot_fig8_s4_obss(primary, output_dir)
    plot_per_scenario_tcp(primary, output_dir)
    if write_table:
        write_table2(primary, output_dir)


# =============================================================================
# Phase 3 AP-Only & Voice Jitter Extension (Fig. 9-10)
# =============================================================================


def _overlay_refined(groups: dict[tuple[str, int, str], list[dict]], refined_csv: Path) -> None:
    for key, rows in load_ext_rows(refined_csv).items():
        if key[2] == "vaaa-window-practical":
            groups[key] = rows


def plot_fig9_jitter(groups: dict[tuple[str, int, str], list[dict]], out_dir: Path) -> None:
    phases = [-1, 0, 1000, 3000]
    phase_labels = ["Continuous", "Spurt ±0 ms", "Spurt ±1 ms", "Spurt ±3 ms"]
    methods = ["four-delay", "vaaa", "vaaa-window", "vaaa-practical", "vaaa-window-practical"]
    scenarios = [("s1", "S1: Living Room (Mixed)"), ("s2a", "S2a: Multitasking (AC_VO)")]

    fig, axes = plt.subplots(2, 2, figsize=(12.0, 7.4), sharex=True)
    x = np.arange(len(phases))

    for col, (sc, title) in enumerate(scenarios):
        ax_miss, ax_tcp = axes[0, col], axes[1, col]
        for m in methods:
            label, color, marker, ls = EXT_METHOD_STYLE[m]
            miss_m, miss_e, tcp_m, tcp_e = [], [], [], []
            for ph in phases:
                rs = groups.get((sc, ph, m), [])
                mv = [float(r["miss_pct"]) for r in rs]
                tv = [float(r["mbps"]) for r in rs]
                miss_m.append(float(np.mean(mv)) if mv else float("nan"))
                miss_e.append(ci95_t(mv))
                tcp_m.append(float(np.mean(tv)) if tv else float("nan"))
                tcp_e.append(ci95_t(tv))
            ax_miss.errorbar(x, miss_m, yerr=miss_e, label=label, color=color, marker=marker, linestyle=ls, linewidth=1.8, markersize=7, capsize=3)
            ax_tcp.errorbar(x, tcp_m, yerr=tcp_e, label=label, color=color, marker=marker, linestyle=ls, linewidth=1.8, markersize=7, capsize=3)
        ax_miss.set_title(title)
        ax_miss.set_ylabel("VoIP Miss Rate (>4 ms + Loss, %)")
        ax_miss.grid(True, linestyle=":", alpha=0.6)
        ax_miss.set_ylim(bottom=0)
        ax_tcp.set_ylabel("Bulk TCP Throughput (Mbps)")
        ax_tcp.set_xticks(x, phase_labels)
        ax_tcp.grid(True, linestyle=":", alpha=0.6)
        ax_tcp.set_ylim(bottom=0)

    handles, labels = axes[0, 0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper center", ncol=3, frameon=False, bbox_to_anchor=(0.5, 0.965))
    fig.suptitle("Voice Jitter & Talk-Spurt Sensitivity (AP-only, 5 seeds, 95% CI)", y=0.995)
    fig.tight_layout(rect=(0, 0, 1, 0.89))
    out_path = out_dir / "fig9_jitter_sensitivity.png"
    fig.savefig(out_path, dpi=200)
    plt.close(fig)
    print(f"[plot:extension] Saved {out_path}")


def plot_fig10_overview(groups: dict[tuple[str, int, str], list[dict]], out_dir: Path) -> None:
    scenarios = ["A", "s1", "s2a", "s2b", "s3", "s4"]
    sc_labels = ["Exp A\n(1 AP)", "S1\n(Home)", "S2a\n(AC_VO)", "S2b\n(AC_BE)", "S3\n(Roam)", "S4\n(OBSS)"]
    methods = ["four-delay", "vaaa-window", "vaaa-practical", "vaaa-window-practical"]

    fig, axes = plt.subplots(2, 2, figsize=(13.5, 7.6))
    x = np.arange(len(scenarios))
    w = 0.20

    for col, (phase, phase_title) in enumerate([(-1, "Continuous Voice"), (3000, "Talk Spurts ±3 ms Jitter")]):
        ax_miss, ax_tcp = axes[0, col], axes[1, col]
        for idx, m in enumerate(methods):
            label, color, _, _ = EXT_METHOD_STYLE[m]
            offset = (idx - 1.5) * w
            miss_m, miss_e, tcp_m, tcp_e = [], [], [], []
            for sc in scenarios:
                ph = -1 if sc == "A" else phase
                rs = groups.get((sc, ph, m), [])
                mv = [float(r["miss_pct"]) for r in rs]
                tv = [float(r["mbps"]) for r in rs]
                miss_m.append(float(np.mean(mv)) if mv else 0.0)
                miss_e.append(ci95_t(mv))
                tcp_m.append(float(np.mean(tv)) if tv else 0.0)
                tcp_e.append(ci95_t(tv))
            ax_miss.bar(x + offset, miss_m, w, yerr=miss_e, label=label, color=color, capsize=2.2)
            ax_tcp.bar(x + offset, tcp_m, w, yerr=tcp_e, label=label, color=color, capsize=2.2)

        ax_miss.set_title(f"{phase_title} — VoIP Miss Rate (%)")
        ax_miss.set_ylabel("VoIP Miss Rate (>4 ms + Loss, %)")
        ax_miss.set_xticks(x, sc_labels)
        ax_miss.grid(True, axis="y", linestyle=":", alpha=0.6)
        ax_miss.set_ylim(0, 75)
        ax_tcp.set_title(f"{phase_title} — Bulk TCP Throughput (Mbps)")
        ax_tcp.set_ylabel("TCP Throughput (Mbps)")
        ax_tcp.set_xticks(x, sc_labels)
        ax_tcp.grid(True, axis="y", linestyle=":", alpha=0.6)
        if phase == 3000:
            ax_miss.text(0, 65, "*Exp A:\ncont. only", ha="center", fontsize=7.5, color="#555555")

    handles, labels = axes[0, 0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper center", ncol=4, frameon=False, bbox_to_anchor=(0.5, 0.96))
    fig.suptitle("AP-Only Cross-Scenario Comparison (5 seeds, RngRun 6–10, 95% CI)", y=0.995)
    fig.tight_layout(rect=(0, 0, 1, 0.91))
    out_path = out_dir / "fig10_extension_overview.png"
    fig.savefig(out_path, dpi=200)
    plt.close(fig)
    print(f"[plot:extension] Saved {out_path}")


def run_extension(core_csv: Path, refined_csv: Path | None, output_dir: Path) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    groups = load_ext_rows(core_csv)
    if not groups:
        raise SystemExit(f"[plot:extension] No rows found in {core_csv}")
    if refined_csv is not None and refined_csv.exists():
        _overlay_refined(groups, refined_csv)
    plot_fig9_jitter(groups, output_dir)
    plot_fig10_overview(groups, output_dir)


# =============================================================================
# CLI Entrypoint
# =============================================================================


def main() -> None:
    parser = argparse.ArgumentParser(description="Unified plotting script for wifi-sweet-spot (Fig. 1-10)")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_all = sub.add_parser("all", help="Generate all figures (Fig. 1-10 + fig_s*_tcp.png) from results/")
    p_all.add_argument("--results-dir", type=Path, default=DEFAULT_RESULTS)
    p_all.add_argument("--output-dir", type=Path, default=DEFAULT_OUT)

    p_e1 = sub.add_parser("exp1", help="Plot Fig. 1 (Experiment A time series)")
    p_e1.add_argument("--input-dir", type=Path, default=DEFAULT_RESULTS / "exp1")
    p_e1.add_argument("--output-dir", type=Path, default=DEFAULT_OUT)
    p_e1.add_argument("--seed", type=int, default=2)

    p_e2 = sub.add_parser("exp2", help="Plot Fig. 2 (2x2: Phase 1 Exp B + Phase 3 AP-only Exp B)")
    p_e2.add_argument("--input-dir", type=Path, default=DEFAULT_RESULTS / "exp2")
    p_e2.add_argument("--b-focused-csv", type=Path, default=DEFAULT_RESULTS / "five-method/runs.csv")
    p_e2.add_argument("--output-dir", type=Path, default=DEFAULT_OUT)

    p_r = sub.add_parser("realistic", help="Plot Fig. 3-8 + standalone TCP charts")
    p_r.add_argument("--input-dir", type=Path, default=DEFAULT_RESULTS / "realistic")
    p_r.add_argument("--output-dir", type=Path, default=DEFAULT_OUT)
    p_r.add_argument("--write-table", action="store_true")

    p_x = sub.add_parser("extension", help="Plot Fig. 9-10 (AP-only jitter & overview)")
    p_x.add_argument("--core-csv", type=Path, default=DEFAULT_RESULTS / "five-method/runs.csv")
    p_x.add_argument("--refined-csv", type=Path, default=None)
    p_x.add_argument("--output-dir", type=Path, default=DEFAULT_OUT)

    args = parser.parse_args()
    if args.cmd == "all":
        res = args.results_dir
        five_csv = res / "five-method/runs.csv"
        run_exp1(res / "exp1", args.output_dir)
        run_exp2(res / "exp2", five_csv if five_csv.exists() else res / "refined-20545bf132e6/B-focused/runs.csv", args.output_dir)
        run_realistic(res / "realistic", args.output_dir)
        if five_csv.exists():
            run_extension(five_csv, None, args.output_dir)
        else:
            run_extension(res / "core-c10c8b657524/core-runs.csv", res / "refined-20545bf132e6/runs.csv", args.output_dir)
    elif args.cmd == "exp1":
        run_exp1(args.input_dir, args.output_dir, seed=args.seed)
    elif args.cmd == "exp2":
        run_exp2(args.input_dir, args.b_focused_csv, args.output_dir)
    elif args.cmd == "realistic":
        run_realistic(args.input_dir, args.output_dir, write_table=args.write_table)
    elif args.cmd == "extension":
        run_extension(args.core_csv, args.refined_csv, args.output_dir)


if __name__ == "__main__":
    main()
