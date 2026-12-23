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
- **AP-only control**: Window Practical had the lowest mean miss rate among the two practical variants and Four-Delay in A (23.30%) and at all five B loads (10.94%–33.27%). Both ideal controllers achieved lower miss rates in A and B. In S2a at ±3 ms, Window Practical led all five methods (2.64%).
- **Hard boundaries**: Unmarked shared FIFO queues (`s2b`) and heavy co-channel OBSS (`s4`) cannot be resolved by single-AP aggregation control alone.

## Usage & Reproduction

### 1. Regenerate figures without ns-3

From the repository root, in a Python 3.10+ virtual environment, run

```bash
python3 -m pip install matplotlib numpy pandas
python3 plot.py all
```

This reads the checked-in tables and writes 15 PNGs to `out/figures/` in this repository. It does not start simulations. Use `python3 plot.py all --output-dir docs/figures` only when updating the report.

### 2. Phase 1 B on stock ns-3.48

Use Linux or WSL with Bash, Git and [ns-3.48](https://www.nsnam.org/) build prerequisites. For all simulation commands start at the ns-3 root with this Git checkout at `scratch/wifi-sweet-spot`. Use separate clean stock and patched trees, or finish stock B first. Use fresh output directories to avoid appending to previous results.

```bash
repo=scratch/wifi-sweet-spot
./ns3 configure --build-profile=optimized
USERS="4 8 12 16 20" SEEDS="1 2 3" JOBS=4 \
  bash "$repo/sh/exp2.sh" test411 test412 test431 test521 test_four_delay
```

This requests 75 cases. Check the per-case logs in `out/wifi-sweet-spot/exp2/` and count distinct load/seed pairs in each average file. A completed shell script does not guarantee every simulator process succeeded. See [Phase 1 B](docs/experiment.md#32-experiment-b-16-ap-multi-user-scaling-60-s-3-seeds) for the two stock failures and [retry instructions](results/README.md#no-agg-retries) for the isolated CCA fix.

### 3. Patched build and quick demonstration

Start from clean ns-3.48 and apply the patch once. This enables the VAAA airtime hook.

```bash
repo=scratch/wifi-sweet-spot
git apply --check "$repo/runtime/ns-3.48.patch"
git apply "$repo/runtime/ns-3.48.patch"
./ns3 configure --build-profile=optimized
./ns3 build scratch/wifi-sweet-spot/cc/sweet-spot-paper.cc
./ns3 build scratch/wifi-sweet-spot/cc/wifi-realistic-scenarios.cc
```

For a short continuous-voice demonstration with original VAAA, run

```bash
bash "$repo/run.sh"
```

The smoke test uses 10 simulated seconds and a separate folder under `out/vaaa-smoke/`. Show the [airtime decision](lib/vaaa.cc#L120) and the generated controller audit. Exclude this run from the report.

### 4. Phase 1 A and Phase 2 on patched ns-3.48

Use the study runner for the paper's seed 2 and the full eight-policy realistic matrix. Figure 1 selects six policies from the eight A runs. The S batch includes the station-control and handoff ablations (235 cases). Keep the same Git revision through collection.

```bash
python3 "$repo/tools/vaaa_study.py" 2 --scenarios A --run
python3 "$repo/plot.py" exp1 --input-dir out/vaaa-study
scenarios=s1,s2a,s2b,s3,s4
for member in 1 2 3 4 5; do
  python3 "$repo/tools/vaaa_study.py" "$member" --scenarios "$scenarios" --run || break
done
python3 "$repo/tools/vaaa_study.py" collect --scenarios "$scenarios"
python3 "$repo/plot.py" realistic --input-dir out/vaaa-study/realistic
```

### 5. Phase 3 on patched ns-3.48

The first line previews one assignment. The loop runs all five assignments (130 each, RngRun 6–10). On five machines, run one member per machine and combine their case directories under the same release before collecting.

```bash
python3 "$repo/tools/extension.py" 1 --scope report
for member in 1 2 3 4 5; do
  python3 "$repo/tools/extension.py" "$member" --scope report --run || break
done
python3 "$repo/tools/extension.py" collect --scope report
csv=out/vaaa-extension/20545bf132e6/report-runs.csv
python3 "$repo/plot.py" extension --core-csv "$csv"
python3 "$repo/plot.py" exp2 --b-focused-csv "$csv"
```

The `report` scope selects 525 core and 125 B cases. `B-focused` alone covers 75 cases across three methods. The fresh run uses the current release for all methods. The published comparison reuses unchanged controls from the original core, as detailed in [results](results/README.md). The final command uses the published Phase 1 B data for the top panels. Add `--input-dir out/wifi-sweet-spot/exp2` to use your own baseline files.

## Citation

If you use the original benchmark or simulation framework, please cite:

> J. Saldana, J. Fernandez-Navajas, J. Ruiz-Mas, and E. Viruete, "Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs," *IEEE Communications Letters*, vol. 25, no. 3, pp. 1030–1034, Mar. 2021, doi: [10.1109/LCOMM.2020.3044231](https://doi.org/10.1109/LCOMM.2020.3044231).
