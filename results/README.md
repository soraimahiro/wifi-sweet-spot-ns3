# VAAA results

[Methods](../docs/vaaa-family.md) · [Experiment definitions](../docs/extension.md) · [Study log](../docs/extension-results.md)

## Choose the comparison

Start with the [complete five-method comparison](five-method/README.md) for both refined Window variants, VAAA, Practical and Four-Delay. The 650 runs include the three-method subsets below.

| Research question | Evidence |
|---|---|
| How do the four VAAA methods compare with one another and Four-Delay? | [Five-method means](core-c10c8b657524/summary.csv) · 525 original AP-only cases, before the silence refinement |
| How does the latest Window Practical compare with VAAA Practical and Four-Delay? | [Summary](refined-20545bf132e6/summary.csv) · [315 runs](refined-20545bf132e6/runs.csv) · [855 flow records](refined-20545bf132e6/flows.csv) · [Paired differences](refined-20545bf132e6/paired.csv) |
| How does voice protection change with load? | [Focused B results](refined-20545bf132e6/B-focused/README.md) · 75 runs, 900 flow records, five loads |
| What changed when silence detection started waiting for five observations? | [Window Practical before and after](refined-20545bf132e6/guard-effect.csv) · 105 matched pairs |

**Release history matters.** The [original AP-only release](https://github.com/soraimahiro/wifi-sweet-spot-ns3/commit/ebae4d4) used fingerprint `c10c8b657524`. The [refinement](https://github.com/soraimahiro/wifi-sweet-spot-ns3/commit/fdfa913) changed both Window controllers, with fingerprint `20545bf132e6`. The initial three-method comparison reran Window Practical. The five-method comparison also reran ideal Window at full duration. The refined core table combines 105 new cases with 210 existing controls whose release IDs are retained in runs.csv. Those controls also appear in the original study. Do not count them twice or label the earlier ideal Window results as refined.

## How the four variants handle jitter

This comparison holds the scenario and controller release fixed. It uses **the original Window rule** throughout S2a. Voice has priority and all methods use AP-only control. Values are mean 4 ms miss percentages. Compare the three spurt rows to separate timing offsets from silence.

| S2a source | VAAA | VAAA Window | VAAA Practical | VAAA Window Practical | Four-Delay |
|---|---:|---:|---:|---:|---:|
| Continuous | 0.00% | 0.00% | 0.00% | 0.26% | 34.54% |
| Spurts, 0 ms | 1.26% | 0.61% | 1.88% | 1.57% | 34.06% |
| Spurts, ±1 ms | 21.37% | 2.95% | 2.10% | 2.73% | 34.66% |
| Spurts, ±3 ms | 25.86% | 3.27% | 13.78% | 2.64% | 34.80% |

## Refined full-duration comparison

Each cell gives **miss percentage / TCP Mbps**. Bold indicates the lowest unrounded mean miss rate. Higher TCP throughput is preferable. Each row averages the five per-run measurements equally, pairing RngRun 6–10 by voice creation schedule. The three profiles with pauses have different packet offsets. Continuous is coded as −1 in phase_us. The other values are microseconds.

| Scenario | Source | Window Practical | Practical | Four-Delay |
|---|---|---:|---:|---:|
| A | Continuous | **23.30** / 31.51 | 24.11 / 33.62 | 36.84 / 28.68 |
| S1 | Continuous | **13.57** / 32.65 | 16.43 / 34.98 | 35.62 / 40.15 |
| S1 | Spurts, 0 ms | **14.12** / 33.77 | 18.22 / 36.51 | 35.82 / 40.94 |
| S1 | Spurts, ±1 ms | **15.32** / 33.50 | 18.20 / 36.46 | 35.97 / 40.84 |
| S1 | Spurts, ±3 ms | **14.60** / 33.12 | 21.85 / 36.27 | 36.53 / 40.82 |
| S2A | Continuous | 0.26 / 48.77 | **0.00** / 49.31 | 34.54 / 57.52 |
| S2A | Spurts, 0 ms | **1.57** / 53.07 | 1.88 / 53.54 | 34.06 / 58.76 |
| S2A | Spurts, ±1 ms | 2.73 / 51.03 | **2.10** / 52.79 | 34.66 / 58.61 |
| S2A | Spurts, ±3 ms | **2.64** / 48.87 | 13.78 / 52.11 | 34.80 / 58.73 |
| S2B | Continuous | 52.0875 / 48.17 | **50.6075** / 49.81 | 50.6125 / 22.89 |
| S2B | Spurts, 0 ms | 54.49 / 52.60 | 54.20 / 54.00 | **51.00** / 23.13 |
| S2B | Spurts, ±1 ms | 54.60 / 51.32 | 54.44 / 53.59 | **50.86** / 23.14 |
| S2B | Spurts, ±3 ms | 54.67 / 49.46 | 60.31 / 53.32 | **50.98** / 23.16 |
| S3 | Continuous | **35.98** / 107.18 | 37.38 / 107.96 | 42.80 / 106.17 |
| S3 | Spurts, 0 ms | 36.60 / 109.13 | **36.41** / 109.40 | 37.84 / 107.56 |
| S3 | Spurts, ±1 ms | 38.77 / 108.64 | 38.44 / 109.34 | **37.50** / 106.91 |
| S3 | Spurts, ±3 ms | **35.50** / 108.15 | 41.53 / 109.25 | 37.66 / 107.17 |
| S4 | Continuous | 50.38 / 4.68 | 50.20 / 4.67 | **50.09** / 1.68 |
| S4 | Spurts, 0 ms | 49.53 / 4.07 | 49.52 / 6.72 | **48.46** / 2.27 |
| S4 | Spurts, ±1 ms | 49.17 / 3.56 | 49.05 / 6.53 | **48.28** / 1.05 |
| S4 | Spurts, ±3 ms | 50.01 / 3.55 | 49.92 / 6.13 | **48.71** / 1.26 |

## What changes with the workload?

- **A** exposed repeated false silence detection. Window Practical improved from 74.29% to 23.30% misses. Its received P95 of 34.20 ms still exceeded Four-Delay's 21.86 ms.
- **S1** favored Window Practical on deadline misses across all four profiles. It also gave up TCP throughput.
- **S2a** shows the role of jitter. Practical had fewer misses with continuous voice. Window Practical had fewer at ±3 ms. All 20 Window Practical outcomes were identical before and after the guard. Its advantage in this case was already present.
- **S2b** exposes a limit of aggregation control. Without voice priority, each method missed over 99.8% of downlink deadlines across the tested flows. Look at the per-flow CSV alongside the scenario mean.
- **S3** includes six handoffs per run. Window Practical led at ±3 ms, while Four-Delay led at ±1 ms.
- **S4** had roughly half the voice packets miss their deadlines under neighbor interference. Only study-network TCP counts toward throughput.

## Reading the files

A miss counts a first receipt later than 4 ms or a packet missing when observation ended. Missing packets may include packets still in flight. P95 covers received packets only. The summary averages per-run percentiles. Worst-flow miss rate takes the largest flow miss percentage in each run before averaging. In paired.csv, differences are refined minus control, in percentage points for rates. The five seeds were reused during diagnosis, so the results describe these simulations and do not establish independent validation.

The tracked CSVs contain derived metrics. Raw member ZIPs and packet traces remain outside Git. The original core summary averages the five collected rows for each scenario, phase and method. For the refined comparison, join on scenario, phase and RngRun, check tx_hash and attempts, and retain the method and release. The same AP-only control is used throughout, though the methods have different measurement inputs.

## Separate data

The [earlier 715-case design](../docs/vaaa-study.md) has [451 verified cases](../docs/original-batch-means.csv), including 176 of 440 B cases. S-scenario lateness in that table uses received packets only. The [development pilots](../docs/extension-pilots.csv) have shorter durations. Neither is pooled into the tables above. The [focused B study](refined-20545bf132e6/B-focused/README.md) completed all 75 planned cases on the refined release. The five-method table covers 125 of the broader 275 B cases.
