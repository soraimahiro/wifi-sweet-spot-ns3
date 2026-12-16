#!/usr/bin/env python3
"""Plot Fig. 2 of the paper (TCP throughput and UDP delay vs. time) from the
outputs of sh/exp1.sh, in the same style as the original figure.

Reads (from out/wifi-sweet-spot/exp1/ under the ns-3 root):
  fig2{a,b,c}_seed-2_KPIs.txt        per-interval KPIs of every flow
  fig2c_seed-2_AMPDUvalues.txt       A-MPDU size set by the dynamic algorithm
Writes:
  scratch/wifi-sweet-spot/fig2.png         panels (a), (b), (c) as in the paper
  scratch/wifi-sweet-spot/fig2c_ampdu.png  A-MPDU size of the AP in (c) (not in the paper)

Run from the ns-3 root (paths do not depend on the current directory):
  uv run --project scratch/lab python scratch/wifi-sweet-spot/plot_fig2.py
"""
import argparse
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.ticker as mticker
import pandas as pd

# Same scales as the original figure
X_MAX_S = 120          # the paper shows the first 120 s (the runs last 180 s)
TCP_YMAX_MBPS = 70
DELAY_YMAX_S = 0.2     # larger delays are marked on the top edge

TCP_COLOR = "#ED7D31"  # orange, as in the paper
UDP_COLOR = "#5B9BD5"  # blue, as in the paper

OUT_DIR = Path(__file__).resolve().parent  # scratch/wifi-sweet-spot
DATA_DIR = OUT_DIR.parents[1] / "out" / "wifi-sweet-spot" / "exp1"
RUNS = ["fig2a", "fig2b", "fig2c"]


def read_kpis(path):
    df = pd.read_csv(path, sep="\t")
    df.columns = ["t", "flow", "app", "port", "delay", "jitter", "rx", "lost", "thr"]
    df["delay"] = pd.to_numeric(df["delay"], errors="coerce")  # 'nan' when no packets
    df["thr"] = pd.to_numeric(df["thr"], errors="coerce")
    return df


def plot_panel(ax, df, label, show_label=True, title=None):
    voip = df[df["app"] == "VoIP_upload"]
    tcp = df[df["app"] == "TCP_download"].groupby("t")["thr"].sum() / 1e6

    ax.plot(tcp.index, tcp.values, color=TCP_COLOR, lw=1.2, label="Throughput TCP")
    ax.set_xlim(0, X_MAX_S)
    ax.set_ylim(0, TCP_YMAX_MBPS)
    ax.set_ylabel("Throughput [Mbps]", fontweight="bold")
    ax.set_xlabel("Simulation time [s]", fontweight="bold")
    ax.set_title(title if title else "Throughput TCP and Delay UDP", fontweight="bold", fontsize=11)
    ax.grid(color="#D9D9D9", lw=0.6)
    ax.set_axisbelow(True)

    ax2 = ax.twinx()
    for i, (_, flow) in enumerate(voip.groupby("flow")):
        ax2.plot(flow["t"], flow["delay"].clip(upper=DELAY_YMAX_S), color=UDP_COLOR, lw=1.0,
                 label="delay UDP" if i == 0 else None)
        # delays above the common scale: mark them on the top edge
        over = flow[(flow["delay"] > DELAY_YMAX_S) & (flow["t"] <= X_MAX_S)]
        if not over.empty:
            ax2.plot(over["t"], [DELAY_YMAX_S] * len(over), "^", color=UDP_COLOR, ms=5, clip_on=False)
            ax2.text(0.02, 0.97,
                     f"{len(over)} delay value(s) > {DELAY_YMAX_S} s "
                     f"(max {over['delay'].max():.2f} s)",
                     transform=ax2.transAxes, ha="left", va="top", fontsize=8, color=UDP_COLOR,
                     bbox=dict(facecolor="white", edgecolor="none", alpha=0.9))
    ax2.set_ylim(0, DELAY_YMAX_S)
    ax2.set_ylabel("Delay [s]", fontweight="bold")
    ax2.yaxis.set_major_locator(mticker.MultipleLocator(0.02))

    # One legend for both axes, upper right as in the paper
    h1, l1 = ax.get_legend_handles_labels()
    h2, l2 = ax2.get_legend_handles_labels()
    ax2.legend(h1 + h2, l1 + l2, loc="upper right", fontsize=8, frameon=False)

    # Panel label below the axes: (a), (b), (c) -- only in the combined figure
    if show_label:
        ax.text(0.5, -0.3, label, transform=ax.transAxes, ha="center", va="top", fontsize=11)

    shown_voip = voip[voip["t"] <= X_MAX_S]
    print(f"{label} first {X_MAX_S} s: mean TCP {tcp[tcp.index <= X_MAX_S].mean():.1f} Mbps, "
          f"mean UDP delay {shown_voip['delay'].mean() * 1e3:.2f} ms, "
          f"max UDP delay {shown_voip['delay'].max() * 1e3:.1f} ms")


def plot_ampdu(name, label):
    path = DATA_DIR / f"{name}_seed-2_AMPDUvalues.txt"
    if not path.exists():
        return
    df = pd.read_csv(path, sep="\t")
    df.columns = ["t", "id", "type", "ap", "ampdu"]
    df = df[df["type"].str.strip() == "AP"]
    fig, ax = plt.subplots(figsize=(6, 2.6))
    for ap_id, ap in df.groupby("id"):
        ax.step(ap["t"], ap["ampdu"], where="post", lw=0.8, label=f"AP #{ap_id}")
    ax.set_xlim(0, X_MAX_S)
    ax.set_ylim(bottom=0)
    ax.set_xlabel("Simulation time [s]")
    ax.set_ylabel("A-MPDU [bytes]")
    ax.set_title(f"{label} A-MPDU size of the AP", fontsize=10)
    ax.grid(color="#D9D9D9", lw=0.6)
    fig.tight_layout()
    out = OUT_DIR / f"{name}_ampdu.png"
    fig.savefig(out, dpi=150)
    plt.close(fig)
    print(f"saved {out}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--study-dir", type=Path)
    parser.add_argument("--vaaa-dir", type=Path, help="Directory with A_algo-*_seed-<run>/run_paper_KPIs.txt")
    parser.add_argument("--output", type=Path, help="Output PNG path (for --vaaa-dir mode)")
    parser.add_argument("--run", type=int, default=2)
    args = parser.parse_args()
    if args.vaaa_dir:
        specs = [
            ("noagg", "(a) No-Agg"),
            ("always", "(b) Always-Agg"),
            ("m1", "(c) Method #1"),
            ("m2", "(d) Method #2"),
            ("four-delay", "(e) Four-Delay"),
            ("vaaa", "(f) VAAA"),
        ]
        items = []
        for algo, title in specs:
            kpi = args.vaaa_dir / f"A_algo-{algo}_ctrlsta-1_resetho-1_seed-{args.run}" / "run_paper_KPIs.txt"
            if kpi.is_file():
                items.append((kpi, title))
        if not items:
            parser.error(f"No A_algo-*_seed-{args.run}/run_paper_KPIs.txt found in {args.vaaa_dir}")
        ncols = 2
        nrows = (len(items) + ncols - 1) // ncols
        fig, axes = plt.subplots(nrows, ncols, figsize=(12.5, 3.6 * nrows), squeeze=False)
        axes_flat = axes.flatten()
        for ax, (path, title) in zip(axes_flat, items):
            plot_panel(ax, read_kpis(path), title, show_label=False, title=title)
        for unused in axes_flat[len(items):]:
            unused.axis("off")
        fig.suptitle(f"Fig. 1: Experiment A Single-AP Time Series (ns-3.48, Seed {args.run}, First {X_MAX_S} s)", fontsize=13, fontweight="bold")
        fig.tight_layout(rect=(0, 0, 1, 0.96))
        out = args.output if args.output else (OUT_DIR / "fig1_exp1_timeseries.png")
        out.parent.mkdir(parents=True, exist_ok=True)
        fig.savefig(out, dpi=180)
        print(f"saved {out}")
        plt.close(fig)
        return
    if args.study_dir:
        labels = ["off", "max", "geometric", "linear", "four-delay"]
        labels = [p for p in labels if
                  (args.study_dir / f"run-{args.run:03d}-{p}" / "result.json").is_file()]
        if not labels:
            parser.error(f"No completed policies for RNG run {args.run} in {args.study_dir}")
        paths = [args.study_dir / f"run-{args.run:03d}-{p}" / "study_run_KPIs.txt" for p in labels]
        out = args.study_dir / f"fig2-run-{args.run:03d}.png"
    else:
        runs = list(RUNS)
        labels = ["(a)", "(b)", "(c)"]
        if (DATA_DIR / "fig2d_seed-2_KPIs.txt").exists():
            runs.append("fig2d")
            labels.append("(d)")
        paths = [DATA_DIR / f"{name}_seed-2_KPIs.txt" for name in runs]
        out = OUT_DIR / "fig2.png"
    fig, axes = plt.subplots(len(paths), 1, figsize=(6, 4.3 * len(paths)), squeeze=False)
    for ax, path, label in zip(axes[:, 0], paths, labels):
        plot_panel(ax, read_kpis(path), label)
    fig.tight_layout(h_pad=3.0)
    fig.savefig(out, dpi=150)
    print(f"saved {out}")
    plt.close(fig)

    if not args.study_dir:
        for name, path, label in zip(runs, paths, labels):
            fig, ax = plt.subplots(figsize=(6, 4))
            plot_panel(ax, read_kpis(path), label, show_label=False)
            fig.tight_layout()
            out = OUT_DIR / f"{name}.png"
            fig.savefig(out, dpi=150)
            print(f"saved {out}")
            plt.close(fig)
        plot_ampdu("fig2c", "(c)")
        plot_ampdu("fig2d", "(d)")


if __name__ == "__main__":
    main()
