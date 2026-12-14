# Archive of retired Frame balanced results

These historical measurements and frame-development.json belong to the retired controller. See [VAAA](vaaa.md) for current results.

Short paired development checks on the research branch derived from d2195e0. Each cell below is the average of RngRun 21 and 22. S1, both S2 cases and S4 ran 20 s. S3 ran 32 s with one handoff per run. Warmup was 5 s and voice budget 4 ms. These runs predate the upstream S3 changes integrated in this branch. The selected policy survived both attempts to simplify it. The later implementation cleanup reused identical deadline bounds and matched 15 decision replays.

| Case | Frame balanced | Remove release bridge | Replace bridge with a single forecast margin |
|---|---:|---:|---:|
| s1 | 40.413 / 0.433% | 40.413 / 0.433% | 40.413 / 0.433% |
| s2a | 57.816 / 0.500% | 57.816 / 0.500% | 57.816 / 0.500% |
| s2b | 55.819 / 51.533% | 55.819 / 51.533% | 55.819 / 51.533% |
| s3 | 110.423 / 3.981% | 110.634 / 3.963% | 110.087 / 5.963% |
| s4 | 6.779 / 44.133% | 4.971 / 51.767% | 5.150 / 44.867% |

Cells show bulk TCP Mbps / voice misses including late and missing attempts. Neither change improved all cases. S4 throughput fell in both variants. In the second, S3 voice misses also rose. S2b remains unresolved. All S4 video overlap cohorts scored zero on-time delivery. See [paired data](frame-development.json) for per-run values in run order 21, 22. Delay p99 is in ms, throughput in Mbps and miss and on-time rates in percent.

Earlier exploratory checks used runs 11 and 12. In A, Frame averaged 30.75 Mbps whole-application goodput and 17.46% voice misses versus 21.49 Mbps and 26.27% for asymmetric M1. Received voice delay increased from 6.58 to 9.92 ms. Ten A runs completed, four planned cases were interrupted and 22 never started. In a separate 12-second B pilot at N=4, Frame reached 116.68 Mbps post-warmup IP throughput and 6.05% misses versus 115.19 Mbps and 8.90% for four-delay. One pair tied. Four N=20 attempts stopped at the compute limit. There was no completed N=40 comparison. No significance claim follows from these pilots.

Earlier stationary development screens varied voice budgets from 1 to 32 ms. Archived 282-run and 104-run analyses used different development versions and overlapping settings. Older roaming results used a related variant. They are not independent replications of this study.

[Previous five-method team benchmark and archive coverage](previous-team-results.md)
