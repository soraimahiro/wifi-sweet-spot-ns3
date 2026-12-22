# Wi-Fi Frame Aggregation: Balancing Throughput and Latency

**A Voice-Aware Aggregation Algorithm for A-MPDU Control**

> Final Project — 2026 NTNU CSC0056: Data Communication

[繁體中文](README.zh-TW.md) · [Algorithms](docs/algorithm.md) · [Experiments & Results](docs/experiment.md) · [Result Datasets](results/README.md)

This repository is forked from and extends the ns-3 simulation code of J. Saldana et al., *"Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs,"* IEEE Communications Letters, 2021 ([DOI](https://doi.org/10.1109/LCOMM.2020.3044231) · [Author Manuscript](LCOMM3044231_authors_version.pdf)). The original monolithic scripts are preserved in [legacy/](legacy/README.md), refactored into a modular C++ library (`lib/`, `cc/`) for ns-3.48, and extended with realistic multi-application scenarios and two proposed controller families (`Four-Delay` and `VAAA`).

## Documentation

| Document | Contents |
| --- | --- |
| [docs/algorithm.md](docs/algorithm.md) | All algorithms: `No-Agg`, `Always-Agg`, Paper Methods #1–#4, `Four-Delay`, and the four `VAAA` variants (with MAC airtime patch details) |
| [docs/experiment.md](docs/experiment.md) | Full experimental setup, methodology, and results across Phase 1 (Exp A & B), Phase 2 (S1–S4), and Phase 3 (AP-only jitter & Focused B), with Fig. 1–10 |
| [results/README.md](results/README.md) | Verified CSV datasets, release provenance (`c10c8b657524` vs. `20545bf132e6`), and metric definitions |

## Project Overview

Wi-Fi A-MPDU frame aggregation improves bulk TCP throughput by packing multiple frames into one transmission, but long aggregates can block latency-sensitive VoIP traffic beyond its 4 ms budget. We evaluate this trade-off across three experimental phases:

1. **Phase 1 — Paper Benchmarks (`cc/sweet-spot-paper.cc`)**: Reproduces the paper's single-AP time series (Experiment A, 180 s) and 16-AP multi-user scaling sweep (Experiment B, $N = 4..20$), verifying baseline `No-Agg`, `Always-Agg`, `Method #1`, and `Method #2` alongside `Four-Delay` and `VAAA`.
2. **Phase 2 — Realistic Scenarios (`cc/wifi-realistic-scenarios.cc`)**: Evaluates five topologies on patched ns-3.48 (`RngRun = 1–5`):
   - `s1` (Living Room): Mixed bulk TCP, VoIP (`AC_VO`), 4K streaming, and unmarked gaming + AP-only vs. AP+STA ablation.
   - `s2a` / `s2b` (Single-Device Multitasking): Isolates EDCA QoS (`AC_VO` vs. unmarked shared `FIFO` bufferbloat).
   - `s3` (Office Corridor Roaming): Dual-AP handoff across non-overlapping channels (Ch 36 / Ch 149) with L2 bridge.
   - `s4` (Co-Channel OBSS): Uncontrolled neighbor AP sharing Ch 36.
3. **Phase 3 — Practical Extensions (`tools/extension.py`, `tools/five_methods.py`)**: Tests strict **AP-only control (`controlStas=0`)** across all five methods (650 runs: 525 core + 125 Experiment B `B4`–`B20`), including talk-spurt voice with ±0/±1/±3 ms release jitter (`RngRun = 6–10`) and the five-observation silence guard (`20545bf132e6`).

## Key Findings

- **Periodic byte-cap controllers (`Method #1`, `Method #2`, `Four-Delay`)**: Require no ns-3 core patch. In Phase 1 Experiment B, they retain 85%–86% of `Always-Agg` throughput while cutting VoIP delay by 52%–60%. `Four-Delay` reduces A-MPDU churn by >85% compared with `Method #2`, though all 0.25 s periodic methods remain limited to 7–9 ms VoIP P95 in `s1`, `s2a`, and `s3` and pin at `1,600 B` under OBSS (`s4`).
- **Per-build airtime control (`VAAA` family)**: Caps competing `AC_BE`/`AC_BK` PPDU duration in nanoseconds via `runtime/ns-3.48.patch`. Under bidirectional control with QoS (`s1`, `s2a`, `s3`), `VAAA` achieves 1.4–1.7 ms VoIP P95 (0%–0.5% >4 ms) while keeping 97%–99% of full TCP throughput, and avoids throughput collapse in `s2b` and `s4`.
- **AP-only deployment under voice jitter**: Single-gap `VAAA` degrades sharply under ±3 ms talk-spurt jitter (25.86% misses on `s2a`). Combining AP-local passive sensing with a 16-sample arrival window and five-observation silence guard (`VAAA-Window-Practical`, release `20545bf132e6`) achieves the lowest 4 ms miss rate across `s1` (13.6%–15.3%), `s2a` ±3 ms (2.64%), Experiment A (23.30%), and all five `B-focused` loads (10.94%–33.27%), trading moderate TCP throughput relative to `VAAA-Practical` while consistently outperforming `Four-Delay`.
- **Hard boundaries**: Unmarked shared FIFO queues (`s2b`) and heavy co-channel OBSS (`s4`) cannot be resolved by single-AP aggregation control alone.

## Usage & Reproduction

All ns-3 commands below are run from the **ns-3 root directory** (with this repository placed at `scratch/wifi-sweet-spot/`). Raw simulation outputs are written to `out/wifi-sweet-spot/` (not tracked in Git); curated datasets used for the report are stored in `results/`.

### 1. Prerequisites, Build Environment & MAC Patch

- **Dependencies**: [ns-3.48](https://www.nsnam.org/), `bash` (for batch scripts under `sh/` and `run.sh`), and `Python 3` (standard library for `tools/` runners; `matplotlib`, `numpy`, and `pandas` for `plot.py`).
- Periodic controllers (`noagg`, `always`, `m1`, `m1-orig`, `m2`, `four-delay`) build and run on stock ns-3.48.
- `VAAA` variants (`vaaa`, `vaaa-window`, `vaaa-practical`, `vaaa-window-practical`) require applying [runtime/ns-3.48.patch](runtime/ns-3.48.patch) onto ns-3.48 to enable the per-build MAC airtime hook:

```bash
# From ns-3.48 root (only required for VAAA variants)
git apply scratch/wifi-sweet-spot/runtime/ns-3.48.patch

# Configure and build (optimized recommended for full runs)
./ns3 configure --build-profile=optimized
./ns3 build sweet-spot-paper wifi-realistic-scenarios
```

### 2. Single Simulation Runs

```bash
# Quick smoke test (runs core sanity checks on patched ns-3.48)
bash scratch/wifi-sweet-spot/run.sh

# Phase 1: Paper Experiment A (1 AP, 180 s)
./ns3 run "sweet-spot-paper --algo=vaaa --RngRun=2"

# Phase 2: Realistic Scenarios (s1, s2a, s2b, s3, s4)
# Supported --algo: noagg | always | m1 | m1-orig | m2 | four-delay | vaaa | vaaa-window | vaaa-practical | vaaa-window-practical
./ns3 run "wifi-realistic-scenarios --scenario=s1 --algo=vaaa --controlStas=1 --RngRun=1"
./ns3 run "wifi-realistic-scenarios --scenario=s2a --algo=vaaa-window-practical --controlStas=0 --RngRun=6"
```

### 3. Batch Studies

```bash
# Phase 1: Experiment A (seed 2) and Experiment B (16 APs, N=4..20)
bash scratch/wifi-sweet-spot/sh/exp1.sh
bash scratch/wifi-sweet-spot/sh/exp2.sh test411 test412 test431 test521

# Phase 2: Realistic scenarios batch
bash scratch/wifi-sweet-spot/sh/exp_realistic.sh

# Phase 3: AP-only & voice jitter / Focused B runner (member 1..5)
python3 scratch/wifi-sweet-spot/tools/extension.py 1 --scope core        # preview shard
python3 scratch/wifi-sweet-spot/tools/extension.py 1 --scope B-focused   # preview Focused B shard
```

### 4. Plotting Figures (`plot.py`)

`plot.py` unifies all figure generation (requires Python 3 with `matplotlib`, `numpy`, and `pandas`). By default it reads the curated datasets in `results/` and writes Fig. 1–10 plus per-scenario TCP charts to `out/figures/` (pass `--output-dir docs/figures` to overwrite the tracked report figures):

```bash
# Regenerate all figures (Fig. 1-10 + fig_s*_tcp.png) from curated results/
python3 scratch/wifi-sweet-spot/plot.py all

# Or run individual subcommands (compatible with either results/ or raw out/wifi-sweet-spot/)
python3 scratch/wifi-sweet-spot/plot.py exp1 --input-dir out/wifi-sweet-spot/vaaa_study_core/exp1
python3 scratch/wifi-sweet-spot/plot.py exp2 --input-dir out/wifi-sweet-spot/exp2
python3 scratch/wifi-sweet-spot/plot.py realistic --input-dir out/wifi-sweet-spot/vaaa_study_core/realistic
python3 scratch/wifi-sweet-spot/plot.py extension --core-csv out/wifi-sweet-spot/task/core-runs.csv
```

## Citation

If you use the original benchmark or simulation framework, please cite:

> J. Saldana, J. Fernandez-Navajas, J. Ruiz-Mas, and E. Viruete, "Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs," *IEEE Communications Letters*, vol. 25, no. 3, pp. 1030–1034, Mar. 2021, doi: [10.1109/LCOMM.2020.3044231](https://doi.org/10.1109/LCOMM.2020.3044231).
