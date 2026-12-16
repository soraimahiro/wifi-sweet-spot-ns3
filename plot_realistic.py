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

ALGO_ORDER = ["vaaa", "four-delay", "noagg", "always", "m1", "m1-orig", "m2", "m2-double"]
ALGO_STYLE = {
    "noagg": ("No-Agg", "#1f77b4", "o"),
    "always": ("Always-Agg", "#d62728", "s"),
    "m1": ("Method #1 (±3k)", "#2ca02c", "^"),
    "m1-orig": ("Method #1 v199 (-30k/+3k)", "#8c564b", "v"),
    "m2": ("M2 (1.618)", "#ff7f0e", "D"),
    "vaaa": ("VAAA", "#008080", "P"),
    "m2-double": ("M2 (2.0)", "#555555", "x"),
    "four-delay": ("Four-Delay", "#9467bd", "*"),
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
    if not scenarios:
        return
    titles = {
        "s1": "S1: Living Room (Mixed)",
        "s2a": "S2a: Multitasking (AC_VO + FIFO)",
        "s2b": "S2b: Multitasking (AC_BE + FIFO)",
        "s3": "S3: Office Roaming (2 AP)",
        "s4": "S4: Neighbor OBSS (Ch 36)",
    }
    fig, axes = plt.subplots(2, 3, figsize=(15, 8.5))
    axes_flat = axes.flatten()
    handles = {}
    for idx, sc in enumerate(scenarios):
        ax = axes_flat[idx]
        ax.set_title(titles[sc])
        plotted = False
        for algo in ALGO_ORDER:
            runs = primary.get((sc, algo), [])
            if not runs:
                continue
            xs = [voip_metric(r, "p95_delay_ms") for r in runs]
            ys = [r["tcp"]["total_mbps"] for r in runs]
            xs = [x for x in xs if not math.isnan(x)]
            if not xs:
                continue
            label, color, marker = ALGO_STYLE[algo]
            ax.errorbar(
                float(np.mean(xs)),
                float(np.mean(ys)),
                xerr=ci95(xs),
                yerr=ci95(ys),
                label=label,
                color=color,
                marker=marker,
                markersize=10 if algo == "vaaa" else 8,
                zorder=5 if algo == "vaaa" else 2,
                capsize=3,
            )
            plotted = True
        ax.axvline(4.0, color="gray", linestyle="--", linewidth=1.0, alpha=0.7)
        ax.set_xlabel("VoIP P95 Delay (ms)  [Lower is Better]")
        ax.set_ylabel("TCP Throughput (Mbps)  [Higher is Better]")
        ax.grid(True, linestyle=":", alpha=0.6)
        if plotted:
            symbols, labels = ax.get_legend_handles_labels()
            handles.update(zip(labels, symbols))
    for unused in axes_flat[len(scenarios):]:
        unused.axis("off")
    if handles:
        axes_flat[-1].legend(handles.values(), handles.keys(), loc="center", frameon=False)
    fig.suptitle("Voice delay and bulk TCP throughput by scenario (upper left is better)")
    fig.tight_layout()
    fig.savefig(out_dir / "fig3_pareto.png", dpi=200)
    plt.close(fig)
    print(f"[plot_realistic] Saved {out_dir / 'fig3_pareto.png'}")


def plot_fig4_s1_waveform(runs_by_path: list[tuple[Path, dict]], out_dir: Path) -> None:
    # Pick seed 1 dynamic runs from s1
    s1_runs = [
        (p, r)
        for p, r in runs_by_path
        if r["scenario"] == "s1"
        and r["control_stas"]
        and r["rng_run"] == 1
        and r["algo"] in ("m1", "m1-orig", "m2", "four-delay", "m2-double", "vaaa")
    ]
    if not s1_runs:
        return
    fig, (ax_delay, ax_ampdu) = plt.subplots(2, 1, figsize=(11, 6.5), sharex=True)
    for p, r in s1_runs:
        algo = r["algo"]
        label, color, _ = ALGO_STYLE[algo]
        pkt_csv = Path(str(p).replace("_summary.json", "_packets.csv"))
        if pkt_csv.exists():
            ts_list, d_list = [], []
            with pkt_csv.open() as f:
                for row in csv.DictReader(f):
                    if "voip" in row["flow"]:
                        t = float(row["rx_s"])
                        if 10.0 <= t <= 35.0:
                            ts_list.append(t)
                            d_list.append(float(row["delay_ms"]))
            if ts_list:
                ax_delay.plot(ts_list, d_list, label=label, color=color, alpha=0.75, linewidth=0.9)

        amp_txt = Path(str(p).replace("_summary.json", "_ampdu.txt"))
        if algo != "vaaa" and amp_txt.exists():
            ts_a, bytes_a = [], []
            for line in amp_txt.read_text().splitlines()[1:]:
                parts = line.split("\t")
                if len(parts) >= 5 and parts[2].strip() == "AP":
                    t = float(parts[0])
                    if 10.0 <= t <= 35.0:
                        ts_a.append(t)
                        bytes_a.append(int(parts[4]))
            if ts_a:
                ax_ampdu.step(ts_a, bytes_a, where="post", label=label, color=color, linewidth=1.3)

    ax_delay.axhline(4.0, color="red", linestyle="--", linewidth=1.0, label="4 ms reference")
    ax_delay.set_ylabel("VoIP Packet Delay (ms)")
    ax_delay.set_title("Fig. 4: Scenario 1 Microscopic Waveform (Seed 1)")
    ax_delay.grid(True, linestyle=":", alpha=0.6)
    ax_delay.legend(fontsize=8)

    ax_ampdu.set_xlabel("Simulation Time (s)")
    ax_ampdu.set_ylabel("AP Max A-MPDU (bytes)")
    ax_ampdu.grid(True, linestyle=":", alpha=0.6)
    ax_ampdu.legend(fontsize=8)

    fig.tight_layout()
    fig.savefig(out_dir / "fig4_s1_waveform.png", dpi=200)
    plt.close(fig)
    print(f"[plot_realistic] Saved {out_dir / 'fig4_s1_waveform.png'}")


def plot_fig5_s1_qoe(primary: dict[tuple[str, str], list[dict]], ablation_ap_only: dict[str, list[dict]], out_dir: Path) -> None:
    algos = [a for a in ALGO_ORDER if ("s1", a) in primary]
    if not algos:
        return
    fig, axes = plt.subplots(1, 3, figsize=(13, 4.3))
    x = np.arange(len(algos))
    labels = [ALGO_STYLE[a][0] for a in algos]
    colors = [ALGO_STYLE[a][1] for a in algos]

    # (a) VoIP >4ms violation rate
    vals = [[voip_metric(r, "over_4ms_pct") for r in primary[("s1", a)]] for a in algos]
    axes[0].bar(x, [np.mean(v) for v in vals], yerr=[ci95(v) for v in vals], color=colors, capsize=3)
    axes[0].set_title("VoIP >4 ms Violation (%)")
    axes[0].set_xticks(x, labels, rotation=35, ha="right")
    axes[0].grid(True, axis="y", linestyle=":", alpha=0.6)

    # (b) Gaming P99 delay
    vals = [[game_metric(r, "p99_delay_ms") for r in primary[("s1", a)]] for a in algos]
    axes[1].bar(x, [np.mean(v) for v in vals], yerr=[ci95(v) for v in vals], color=colors, capsize=3)
    axes[1].set_title("Gaming UDP P99 Delay (ms)")
    axes[1].set_xticks(x, labels, rotation=35, ha="right")
    axes[1].grid(True, axis="y", linestyle=":", alpha=0.6)

    # (c) 4K Rebuffer-free ratio OR AP-only vs bidirectional ablation
    if ablation_ap_only:
        ab_algos = [a for a in algos if a in ablation_ap_only]
        xa = np.arange(len(ab_algos))
        w = 0.35
        bi = [float(np.mean([voip_metric(r, "p95_delay_ms") for r in primary[("s1", a)]])) for a in ab_algos]
        ap = [float(np.mean([voip_metric(r, "p95_delay_ms") for r in ablation_ap_only[a]])) for a in ab_algos]
        axes[2].bar(xa - w / 2, ap, w, label="AP-only control", color="#8c564b")
        axes[2].bar(xa + w / 2, bi, w, label="AP + STA control", color="#17becf")
        axes[2].set_title("Ablation: VoIP P95 Delay (ms)")
        axes[2].set_xticks(xa, [ALGO_STYLE[a][0] for a in ab_algos], rotation=35, ha="right")
        axes[2].legend(fontsize=8)
    else:
        vals = [[r["chunks_4k"]["rebuffer_free_pct"] for r in primary[("s1", a)]] for a in algos]
        axes[2].bar(x, [np.mean(v) for v in vals], yerr=[ci95(v) for v in vals], color=colors, capsize=3)
        axes[2].set_title("4K Rebuffer-free Ratio (%)")
        axes[2].set_xticks(x, labels, rotation=35, ha="right")
    axes[2].grid(True, axis="y", linestyle=":", alpha=0.6)

    fig.suptitle("Fig. 5: Scenario 1 Multi-Application QoE & Control Ablation")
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
            ax.plot(arr, cdf, label=label, color=color, linewidth=1.4)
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
    s3_runs = [(p, r) for p, r in runs_by_path if r["scenario"] == "s3"]
    if not s3_runs:
        return
    bins = np.linspace(-3.0, 5.0, 33)  # 0.25 s bins
    centers = 0.5 * (bins[:-1] + bins[1:])

    groups: dict[str, list[tuple[Path, dict]]] = defaultdict(list)
    for p, r in s3_runs:
        key = f"{r['algo']}_reset{int(r['reset_on_handoff'])}"
        groups[key].append((p, r))

    fig, ax = plt.subplots(figsize=(9.5, 4.8))
    plotted = False
    for key, items in sorted(groups.items()):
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
            ax.plot(centers, means, marker="o", markersize=3, label=key)
            plotted = True

    if not plotted:
        plt.close(fig)
        return
    ax.axvline(0.0, color="red", linestyle="--", linewidth=1.2, label="Handoff event (t = 0)")
    ax.axhline(4.0, color="gray", linestyle=":", linewidth=1.0, label="4 ms budget")
    ax.set_title("Fig. 7: Scenario 3 Event-Aligned VoIP Uplink Delay Around Handoff")
    ax.set_xlabel("Time Relative to Handoff Δt (s)")
    ax.set_ylabel("VoIP Uplink Delay (ms)")
    ax.grid(True, linestyle=":", alpha=0.6)
    ax.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(out_dir / "fig7_s3_handoff.png", dpi=200)
    plt.close(fig)
    print(f"[plot_realistic] Saved {out_dir / 'fig7_s3_handoff.png'}")


def plot_fig8_s4_obss(primary: dict[tuple[str, str], list[dict]], out_dir: Path) -> None:
    algos = [a for a in ALGO_ORDER if ("s4", a) in primary]
    if not algos:
        return
    fig, (ax_thr, ax_lat) = plt.subplots(1, 2, figsize=(11, 4.5))
    x = np.arange(len(algos))
    w = 0.35
    labels = [ALGO_STYLE[a][0] for a in algos]

    s1_thr = [float(np.mean([r["tcp"]["total_mbps"] for r in primary.get(("s1", a), [])])) if ("s1", a) in primary else 0.0 for a in algos]
    s4_thr = [float(np.mean([r["tcp"]["total_mbps"] for r in primary[("s4", a)]])) for a in algos]
    ax_thr.bar(x - w / 2, s1_thr, w, label="S1 (No neighbor)", color="#4c72b0")
    ax_thr.bar(x + w / 2, s4_thr, w, label="S4 (Co-channel OBSS)", color="#dd8452")
    ax_thr.set_title("Home TCP Throughput: S1 vs. S4")
    ax_thr.set_ylabel("TCP Throughput (Mbps)")
    ax_thr.set_xticks(x, labels, rotation=35, ha="right")
    ax_thr.grid(True, axis="y", linestyle=":", alpha=0.6)
    ax_thr.legend(fontsize=8)

    s4_p95 = [float(np.mean([voip_metric(r, "p95_delay_ms") for r in primary[("s4", a)]])) for a in algos]
    s4_min = [float(np.mean([r["ampdu"]["min_ratio_pct"] for r in primary[("s4", a)]])) for a in algos]
    bars = ax_lat.bar(x, s4_p95, color=[ALGO_STYLE[a][1] for a in algos])
    for bar, mr, algo in zip(bars, s4_min, algos):
        if algo == "vaaa":
            continue
        ax_lat.text(bar.get_x() + bar.get_width() / 2, bar.get_height() + 0.3, f"min:{mr:.0f}%", ha="center", fontsize=8)
    ax_lat.set_title("S4 VoIP P95 Delay & Time at minAmpdu (%)")
    ax_lat.set_ylabel("VoIP P95 Delay (ms)")
    ax_lat.set_xticks(x, labels, rotation=35, ha="right")
    ax_lat.grid(True, axis="y", linestyle=":", alpha=0.6)

    fig.suptitle("Fig. 8: Scenario 4 Co-Channel Neighbor OBSS Robustness")
    fig.tight_layout()
    fig.savefig(out_dir / "fig8_s4_obss.png", dpi=200)
    plt.close(fig)
    print(f"[plot_realistic] Saved {out_dir / 'fig8_s4_obss.png'}")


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
            osc = "N/A" if algo == "vaaa" else mean_std_str([r["ampdu"]["oscillation_bytes"] for r in runs], ".0f")
            lines.append(
                f"| `{sc}` | {ALGO_STYLE[algo][0]} | {tcp} | {nbr} | {p95_up} | {p95_dn} | {o4} | {loss} | {g99} | {c4k} | {osc} |"
            )

    table_path = out_dir / "table2_realistic.md"
    table_path.write_text("\n".join(lines) + "\n")
    print(f"[plot_realistic] Saved {table_path}")


def main() -> None:
    parser = argparse.ArgumentParser(description="Plot VAAA and matched baselines for S1–S4")
    parser.add_argument("--input-dir", type=Path, default=Path("out/vaaa-study/realistic"))
    parser.add_argument("--output-dir", type=Path, default=Path("out/vaaa-study/figures"))
    args = parser.parse_args()

    args.output_dir.mkdir(parents=True, exist_ok=True)
    runs_by_path = load_runs(args.input_dir)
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
        elif r["scenario"] == "s1" and not r["control_stas"]:
            ablation_ap_only[r["algo"]].append(r)

    write_table2(primary, args.output_dir)
    plot_fig3_pareto(primary, args.output_dir)
    plot_fig4_s1_waveform(runs_by_path, args.output_dir)
    plot_fig5_s1_qoe(primary, ablation_ap_only, args.output_dir)
    plot_fig6_s2_cdf(runs_by_path, args.output_dir)
    plot_fig7_s3_handoff(runs_by_path, args.output_dir)
    plot_fig8_s4_obss(primary, args.output_dir)


if __name__ == "__main__":
    main()
