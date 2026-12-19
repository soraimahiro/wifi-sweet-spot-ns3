# VAAA experiment log

[Focused B results](../results/refined-20545bf132e6/B-focused/README.md) · [Current results](../results/README.md) · [Four variants](vaaa-family.md) · [Experiment guide](extension.md)

## What the earlier batch tested

The original study compared VAAA and Four-Delay with six other configurations (no aggregation, maximum aggregation, M1, original M1 and two M2 growth factors). Controls used the original station and handoff settings. Each run number covered the same matrix. The extension has its own [AP-only protocol](extension.md).

## Archived coverage

| Experiment | Design | Unique cases available | Planned |
|---|---|---:|---:|
| A | Single AP, mobile voice uplink and TCP download, 180 s | 40 | 40 |
| B | 16 APs, 11 network-wide loads, 60 s each | 176 | 440 |
| S1 | Home with voice, gaming, TCP and video, including AP-only variants | 70 | 70 |
| S2a and S2b | Voice and TCP on the same devices, with and without marking | 80 | 80 |
| S3 | Roaming including a Four-Delay handoff reset comparison | 45 | 45 |
| S4 | Co-channel neighbor contention | 40 | 40 |
| Total | | 451 | 715 |

The team reported completion. Available files covered all five core blocks and B runs 2 and 5. Look for the existing B archives for runs 1, 3 and 4 before considering reruns. There are 88 unverified B records in each of those three blocks. We counted 55 overlapping cases once after comparing their packet trace hashes. Two source revisions were recorded, f449b4e and ccab8dd. Their simulator, scripts and runtime sources matched. Raw archives remain outside Git.

### Findings from the available data

[Original means by method and setting](original-batch-means.csv) contains 143 rows. Each row averages the available runs equally. For A and B the deadline metric includes missing attempts with a complete 4 ms deadline. For S it measures only received voice arriving after 4 ms. Legacy loss estimates are separate. Do not combine these percentages.

| Case | Runs | VAAA deadline % | Four-Delay deadline % | VAAA TCP Mbps | Four-Delay TCP Mbps |
|---|---:|---:|---:|---:|---:|
| A | 5 | 15.32 | 36.57 | 34.37 | 29.12 |
| B, N=4 | 2 | 14.66 | 13.78 | 103.37 | 101.26 |
| B, N=40 | 2 | 49.73 | 51.21 | 359.51 | 254.09 |
| S1 | 5 | 0.00 | 36.55 | 40.73 | 40.35 |
| S2a | 5 | 0.00 | 34.75 | 56.79 | 57.62 |
| S2b | 5 | 54.22 | 50.69 | 57.29 | 22.88 |
| S3 | 5 | 0.48 | 35.52 | 108.74 | 106.50 |
| S4 | 5 | 45.45 | 48.25 | 6.44 | 0.54 |

These rows use station control and handoff reset enabled. The low S3 late rate coexisted with estimated loss of 5.30% for VAAA and 5.18% for Four-Delay. Unmarked S2b showed a throughput versus deadline trade-off. B is partial and cannot support a five-run conclusion.

## Short development experiments, 14–15 December 2026

The [pilot ledger](extension-pilots.csv) records 177 short simulations outside the formal studies. Repeated control runs are checks, not independent samples. The S pilots count missing attempts as deadline failures. A and B use the native complete deadline cohort. The deadline clock starts at actual application release.

| Stage | Runs | Question |
|---|---:|---|
| Practical v1 | 64 | How do local gap forecasts compare with local reactive protection, original VAAA and Four-Delay? |
| Practical v2 | 16 | Does a median slope across recent local arrivals improve timing? |
| Jitter with regular and ±3 ms releases | 48 | How do original VAAA, pending-only, local v2 and Four-Delay react to irregular timing? |
| Mild jitter | 8 | How sensitive is marked S2a to ±1 ms offsets? |
| VAAA Window | 14 | Does a learned window improve the original controller? |
| Fresh seeds | 8 | Does the S2a result persist on runs 73 and 94? |
| Combined pilot | 19 | Do the three variants work in the same build, including a five-way S2a check? |

In the early ledger, local-vaaa identifies the practical version under test. Pending-only uses the original controller with its forecast line disabled. That diagnostic used a separate executable. Its results remain in the ledger. The two practical versions use observations from each managed AP, with no remote timestamps or outstanding events. Small UDP traffic also includes game packets. On the same v2 local observations, the fraction of uplink forecasts within 1 ms rose from 45.59% to 52.73% versus v1.

The spurt source sends 160-byte UDP packets, 13–80 nominal frames per spurt and 60–650 ms of additional silence. Independent uniform offsets from a 20 ms clock yield gaps of 18–22 ms or 14–26 ms. Zero offset still includes silence. This synthetic release model does not characterize a measured call.

* Original VAAA sees remote creation and pending state, yet it extrapolates just the last gap. Its S2a miss rate rose from 1.17% at zero offset to 24.40% at ±3 ms.
* VAAA Window uses up to 16 creation times, median pairwise slopes and a bounded forecast window. It retains cadence through silence and re-anchors on resumption. S2a at ±3 ms improved to 3.08%, while bulk TCP fell from 58.66 to 51.48 Mbps. On the fresh runs the corresponding rates were 27.57% and 3.02%.
* VAAA Practical uses the v2 local estimate on up to nine observations. VAAA Window Practical runs the window on AP-local observations, with a quarter-budget lead for received uplink traffic and a half-budget downlink guard. Neither practical method reads application headers, packet identities or future schedules for decisions.
* In the combined S2a ±3 ms check, run 31 had 1,010 scored attempts per method. Miss rates were 35.94% for Four-Delay, 26.73% for original VAAA, 14.16% for VAAA Practical, 3.56% for VAAA Window and 3.76% for VAAA Window Practical. The latter missed all 484 unmarked S2b downlink deadlines in the corresponding short test.

## 2026-12-16 · Extension handoff and B validation

The team reported five core archives for release `c10c8b657524`, RngRun 6–10, and a successful `collect --scope core` covering 525 cases. The 275-case B sweep remains incomplete. Keep all five methods in the raw data. For a shorter presentation, compare Window Practical with Four-Delay in the main plots and label Window as an ideal-information reference if shown. Keep earlier variants and per-flow exceptions available in the appendix.

For compatibility testing, we unpacked synthetic member ZIPs produced by `c0dab8a` and ran the updated collector. All 525 core and 800 combined cases passed. The core and combined runs and flows CSVs matched the old collector byte for byte. These fixtures are separate from the team's five actual core archives, which were not independently rechecked here.

Two matched ns-3.48 checks at RngRun 6 used original VAAA and Window Practical with unchanged settings. These four diagnostic runs are separate from member returns.

| Load | Window Practical builds | Scored predictions (forecasts) | Builds offered a finite forecast cap (forecast) |
|---|---:|---:|---:|
| B2 | 21,925 | 5,446 | 0 |
| B4 | 32,570 | 11,992 | 0 |

The old check rejected both cases. A radio scoring voice predictions may have no bulk builds during the relevant windows. Zero finite caps alone cannot establish whether an aggregation would have been shortened. Window Practical still requires observations, builds and scored predictions. Each radio's cap count must lie between zero and its build count. Both cases passed recovery against their matched peers. Repeating recovery added no records. No simulator, traffic or controller changes were needed. See [recovery instructions](extension.md#resume-b-after-a-zero-forecast-count).

## Five-observation silence guard

Release `20545bf132e6` replaces the reset rule in both Window methods under their existing names. A short gap between adjacent AP receptions can underestimate the period and cause repeated false resets. Silence detection now waits until the four-sample smoothing stage has ended. The predictor can miss a real pause during those first four observations.

The full-duration comparison used 105 refined Window Practical runs paired with the previous core at RngRun 6–10. The A mean 4 ms miss rate, including missing packets, fell from 74.29% to 23.30% versus the earlier Window Practical. All 20 S2a outcomes were unchanged. Only the practical variant received a full-duration rerun at that stage. The archived core remains identified by `c10c8b657524`.

## Focused Experiment B · 16 December 2026

All 75 cases of the [five-load comparison](../results/refined-20545bf132e6/B-focused/README.md) passed collection on release `20545bf132e6`. Each load has five matched runs of VAAA Practical, VAAA Window Practical and Four-Delay. The 10 practical cases used for timing on RngRun 6 are counted once. The ideal B4 timing runs remain separate. This experiment does not complete the earlier B matrices.

## Five-method completion · 19 December 2026

The [combined comparison](../results/five-method/README.md) adds 105 full-duration ideal Window core runs and 48 ideal B runs. Both ideal B4 timing runs passed the same checks and count once. All 650 cases passed collection, including traffic matching within each of 130 groups. The original three-method B scope remains unchanged.
