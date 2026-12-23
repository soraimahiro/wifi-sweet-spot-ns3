# Curated Experiment Datasets

[Project Overview](../README.md) · [Algorithms](../docs/algorithm.md) · [Experimental Report](../docs/experiment.md)

This directory contains **curated datasets exported from ns-3 simulation outputs** (`out/wifi-sweet-spot/`). Running ns-3 scripts writes raw outputs (including large per-packet traces and logs) to `out/wifi-sweet-spot/`, not directly into `results/`. The curated files tracked here retain only what is needed to reproduce every table in [docs/experiment.md](../docs/experiment.md) and regenerate every figure in `docs/figures/` via `python3 plot.py all`.

## Directory Layout & Provenance

| Directory | Phase & Figures | Contents & Export Method |
| --- | --- | --- |
| `exp1/` | Phase 1 Exp A (Fig. 1) | Direct ns-3 outputs (`run_paper_KPIs.txt`, `run_average.txt`) for seed 2 across the 6 primary policies (`noagg`, `always`, `m1`, `m2`, `four-delay`, `vaaa`) on patched ns-3.48 |
| `exp2/` | Phase 1 Exp B (Fig. 2 top row) | Direct ns-3 outputs (`*_average.txt`) for five presets (N = 4, 8, 12, 16, 20, three seeds requested, 73/75 stock runs). [CCA-only retries](#no-agg-retries) are separate |
| `realistic/` | Phase 2 S1–S4 (Fig. 3–8, `fig_s*_tcp.png`) | Direct ns-3 outputs: all 235 `*_summary.json` and 45 `*_handoffs.csv` (`RngRun = 1–5`, patched ns-3.48), plus 96 VoIP-filtered gzipped `*_packets.csv.gz` traces (keeping only VoIP rows for `s1` seed 1, `s2a`, `s2b`, and `s3` `reset=1`) |
| `five-method/` | Phase 3 Complete 5-Method AP-Only (Fig. 2 bottom row, Fig. 9–10) | Unified 650-run AP-only comparison (525 core + 125 Experiment B across all five methods, built by `tools/five_methods.py`): [runs.csv](five-method/runs.csv), [summary.csv](five-method/summary.csv) (130 means), and [flows.csv](five-method/flows.csv) (2,925 flow records) |
| `core-c10c8b657524/` | Phase 3 Archive (pre-guard) | Original 525 AP-only runs (`RngRun = 6–10`, release `c10c8b657524`): [core-runs.csv](core-c10c8b657524/core-runs.csv) and [summary.csv](core-c10c8b657524/summary.csv) |
| `refined-20545bf132e6/` | Phase 3 Paired Diagnostics & Focused B Subset | Guard before/after and paired tables (`20545bf132e6`): 315 core runs ([runs.csv](refined-20545bf132e6/runs.csv), [flows.csv](refined-20545bf132e6/flows.csv), [summary.csv](refined-20545bf132e6/summary.csv), [paired.csv](refined-20545bf132e6/paired.csv), [guard-effect.csv](refined-20545bf132e6/guard-effect.csv)) and 75-run `B-focused` 3-method subset ([B-focused/runs.csv](refined-20545bf132e6/B-focused/runs.csv), [B-focused/flows.csv](refined-20545bf132e6/B-focused/flows.csv), [B-focused/summary.csv](refined-20545bf132e6/B-focused/summary.csv), [B-focused/paired.csv](refined-20545bf132e6/B-focused/paired.csv), [B-focused/timing.csv](refined-20545bf132e6/B-focused/timing.csv)) |

All plotting subcommands in `plot.py` accept custom input paths so anyone running ns-3 locally can point `plot.py` directly at `out/wifi-sweet-spot/...` (which uses uncompressed `*_packets.csv`) and produce identical plots.

## Phase 3 Release Provenance

- **Original AP-only release (`c10c8b657524`, commit `ebae4d4`)**: Introduced `VAAA-Window`, `VAAA-Practical`, `VAAA-Window-Practical`, and the talk-spurt jitter generator.
- **Refined release (`20545bf132e6`, commit `fdfa913`)**: Added the `n >= 5` five-observation silence guard to `ArrivalWindow` (`lib/arrival-window.h`). Both `VAAA-Window` and `VAAA-Window-Practical` were rerun across all 105 core cases (0 of 105 ideal `VAAA-Window` cases changed in any collected metric), and all five methods completed all 125 Experiment B cases (`B4`–`B20`). The unified 650-run table lives in [five-method/runs.csv](five-method/runs.csv) (315 unchanged core runs from `c10c8b657524` + 210 refined Window core runs + 125 Experiment B runs from `20545bf132e6`); `core-c10c8b657524/` and `refined-20545bf132e6/` overlap with it—count each case once.

## Phase 3 Summary Tables

### 1. S2a Jitter Sensitivity (Original 5-Method Release `c10c8b657524`)

Mean 4 ms voice miss rates (`%`) on `s2a` (voice priority `AC_VO`, AP-only control, `RngRun = 6–10`). On `s2a`, all 20 `VAAA-Window-Practical` runs were unchanged by the silence guard.

| S2a Voice Profile | VAAA | VAAA-Window | VAAA-Practical | VAAA-Window-Practical | Four-Delay |
| --- | ---: | ---: | ---: | ---: | ---: |
| Continuous | 0.00% | 0.00% | 0.00% | 0.26% | 34.54% |
| Spurts, ±0 ms | 1.26% | 0.61% | 1.88% | 1.57% | 34.06% |
| Spurts, ±1 ms | 21.37% | 2.95% | 2.10% | 2.73% | 34.66% |
| Spurts, ±3 ms | 25.86% | 3.27% | 13.78% | 2.64% | 34.80% |

### 2. Refined Core Comparison (`refined-20545bf132e6/summary.csv`)

Each cell reports `miss_pct / TCP Mbps` (equal average across `RngRun = 6–10`, paired by voice creation schedule `tx_hash`). Lower miss rate and higher TCP throughput are preferable.

| Scenario | Source (`phase_us`) | VAAA-Window-Practical (Refined) | VAAA-Practical | Four-Delay |
| --- | --- | ---: | ---: | ---: |
| A | Continuous (`-1`) | 23.30 / 31.51 | 24.11 / 33.62 | 36.84 / 28.68 |
| S1 | Continuous (`-1`) | 13.57 / 32.65 | 16.43 / 34.98 | 35.62 / 40.15 |
| S1 | Spurts, ±0 ms (`0`) | 14.12 / 33.77 | 18.22 / 36.51 | 35.82 / 40.94 |
| S1 | Spurts, ±1 ms (`1000`) | 15.32 / 33.50 | 18.20 / 36.46 | 35.97 / 40.84 |
| S1 | Spurts, ±3 ms (`3000`) | 14.60 / 33.12 | 21.85 / 36.27 | 36.53 / 40.82 |
| S2a | Continuous (`-1`) | 0.26 / 48.77 | 0.00 / 49.31 | 34.54 / 57.52 |
| S2a | Spurts, ±0 ms (`0`) | 1.57 / 53.07 | 1.88 / 53.54 | 34.06 / 58.76 |
| S2a | Spurts, ±1 ms (`1000`) | 2.73 / 51.03 | 2.10 / 52.79 | 34.66 / 58.61 |
| S2a | Spurts, ±3 ms (`3000`) | 2.64 / 48.87 | 13.78 / 52.11 | 34.80 / 58.73 |
| S2b | Continuous (`-1`) | 52.09 / 48.17 | 50.61 / 49.81 | 50.61 / 22.89 |
| S2b | Spurts, ±0 ms (`0`) | 54.49 / 52.60 | 54.20 / 54.00 | 51.00 / 23.13 |
| S2b | Spurts, ±1 ms (`1000`) | 54.60 / 51.32 | 54.44 / 53.59 | 50.86 / 23.14 |
| S2b | Spurts, ±3 ms (`3000`) | 54.67 / 49.46 | 60.31 / 53.32 | 50.98 / 23.16 |
| S3 | Continuous (`-1`) | 35.98 / 107.18 | 37.38 / 107.96 | 42.80 / 106.17 |
| S3 | Spurts, ±0 ms (`0`) | 36.60 / 109.13 | 36.41 / 109.40 | 37.84 / 107.56 |
| S3 | Spurts, ±1 ms (`1000`) | 38.77 / 108.64 | 38.44 / 109.34 | 37.50 / 106.91 |
| S3 | Spurts, ±3 ms (`3000`) | 35.50 / 108.15 | 41.53 / 109.25 | 37.66 / 107.17 |
| S4 | Continuous (`-1`) | 50.38 / 4.68 | 50.20 / 4.67 | 50.09 / 1.68 |
| S4 | Spurts, ±0 ms (`0`) | 49.53 / 4.07 | 49.52 / 6.72 | 48.46 / 2.27 |
| S4 | Spurts, ±1 ms (`1000`) | 49.17 / 3.56 | 49.05 / 6.53 | 48.28 / 1.05 |
| S4 | Spurts, ±3 ms (`3000`) | 50.01 / 3.55 | 49.92 / 6.13 | 48.71 / 1.26 |

### 3. Five-Method Experiment B Load Sweep (`five-method/summary.csv`)

16 APs, AP-only control, 60 s continuous traffic without voice priority, `RngRun = 6–10` (all 125 runs on release `20545bf132e6`). Each cell reports `miss_pct / aggregate TCP Mbps`.

| Load | VAAA | VAAA-Window | VAAA-Window-Practical | VAAA-Practical | Four-Delay |
| --- | ---: | ---: | ---: | ---: | ---: |
| B4 | 10.01% / 121.97 | 10.01% / 121.97 | 10.94% / 121.02 | 11.16% / 120.04 | 12.63% / 115.00 |
| B8 | 18.80% / 173.27 | 18.80% / 173.27 | 21.42% / 171.48 | 22.84% / 174.60 | 21.93% / 162.27 |
| B12 | 15.30% / 252.27 | 15.30% / 252.27 | 18.42% / 240.14 | 19.97% / 249.49 | 20.39% / 231.27 |
| B16 | 24.77% / 290.46 | 24.77% / 290.46 | 28.52% / 269.89 | 30.96% / 288.67 | 31.09% / 235.38 |
| B20 | 31.59% / 324.25 | 31.59% / 324.25 | 33.27% / 298.75 | 36.13% / 330.12 | 36.03% / 263.36 |

## No-Agg retries

The [stock No-Agg file](exp2/test411_average.txt) has 13 rows. The [CCA-only file](exp2/cca-only/test411_average.txt) holds two recovered load/seed pairs and one repeated control. The [report](../docs/experiment.md#no-agg-retries-on-ns-348) explains why these are separate. Figure 2 reads only the top-level stock files for Phase 1 B.

Use a separate clean stock ns-3.48 tree, with the repository at `scratch/wifi-sweet-spot`. Do not apply the full VAAA patch to this tree. The one-line patch below isolates the CCA change. Each invocation writes a single No-Agg case and keeps the seed in the output filename. Start with an empty Phase 1 B output directory.

```bash
set -e
repo=scratch/wifi-sweet-spot
git apply --check "$repo/runtime/replication/cca-only.patch"
git apply "$repo/runtime/replication/cca-only.patch"
./ns3 configure --build-profile=optimized
out=out/wifi-sweet-spot/exp2
for pair in 4:3 16:1 20:2; do
  n=${pair%:*}
  seed=${pair#*:}
  result="$out/cca-only-N$n-run$seed.txt"
  test ! -e "$result"
  USERS="$n" SEEDS="$seed" JOBS=1 bash "$repo/sh/exp2.sh" test411
  grep -q "^TcpDownUsers-${n}_seed-${seed}[[:space:]]" "$out/test411_average.txt"
  mv "$out/test411_average.txt" "$result"
done
```

## Column & Metric Definitions

- `phase_us`: `-1` denotes continuous 20 ms voice; `0`, `1000`, `3000` denote talk spurts with uniform ±0 ms, ±1 ms, or ±3 ms release offsets.
- `miss_pct`: Percentage of voice attempts (whose 4 ms deadline falls before stop) that either arrived after 4 ms or were missing at observation end.
- `missing_pct`: Missing-packet subset of `miss_pct` (may include packets still in flight at stop).
- `p95_ms`: Mean of per-run 95th-percentile latencies computed over received packets only.
- `worst_flow_miss_pct`: Maximum per-flow miss rate within each run, averaged across runs.
- `paired.csv`: Within-seed difference (`refined - control`), in percentage points for rates.
- `timing.csv` (in `B-focused/`): Per-process wall seconds, CPU seconds, and peak RSS (KiB) measured with up to four concurrent workers on one host.
- **Validation note**: The five seeds (`RngRun = 6–10`) were reused across diagnosis and refinement, so these tables characterize paired simulation behavior rather than independent out-of-sample validation.
