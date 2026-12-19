# Five-method AP-only comparison

[130 means](summary.csv) · [650 runs](runs.csv) · [2,925 flow records](flows.csv) · [Scenario definitions](../../docs/extension.md)

Each of the five methods has 130 full-length runs. A and the five S scenarios cover 21 settings. B adds five loads. Each setting uses RngRun 6–10. All five methods in each matched group passed the voice schedule and attempt-count checks. The B groups also matched on initial station positions.

## Experiment B

Each cell gives the mean 4 ms miss rate and TCP throughput in Mbps. Each load has N voice uploads and N TCP downloads across 16 APs.

| Load | VAAA | Window | Practical | Window Practical | Four-Delay |
|---|---:|---:|---:|---:|---:|
| B4 | 10.01% / 121.97 | 10.01% / 121.97 | 11.16% / 120.04 | 10.94% / 121.02 | 12.63% / 115.00 |
| B8 | 18.80% / 173.27 | 18.80% / 173.27 | 22.84% / 174.60 | 21.42% / 171.48 | 21.93% / 162.27 |
| B12 | 15.30% / 252.27 | 15.30% / 252.27 | 19.97% / 249.49 | 18.42% / 240.14 | 20.39% / 231.27 |
| B16 | 24.77% / 290.46 | 24.77% / 290.46 | 30.96% / 288.67 | 28.52% / 269.89 | 31.09% / 235.38 |
| B20 | 31.59% / 324.25 | 31.59% / 324.25 | 36.13% / 330.12 | 33.27% / 298.75 | 36.03% / 263.36 |

The original three-method [focused study](../refined-20545bf132e6/B-focused/README.md) is a subset. The six other loads in the 11-load design remain outside this comparison.

## Reading the data

- Join by scenario, phase_us and run, retaining method and release. Phase −1 denotes continuous speech. For talk spurts, 0, 1000 and 3000 indicate the maximum absolute timing offset in microseconds.
- Miss rate includes late and missing attempts. Missing rate counts only missing attempts. P95 uses received packets. Summary values average five run metrics equally, including the five individual P95 values.
- The two Window methods use the refined silence rule. The three unchanged core methods use the archived release. These runs overlap previous tables and reuse seeds from development. Count each case once. The comparison is descriptive.

| Source | Release | Cases |
|---|---|---:|
| Core VAAA, Practical and Four-Delay | c10c8b657524 | 315 |
| Core Window Practical | 20545bf132e6 | 105 |
| Core Window | 20545bf132e6 | 105 |
| B, all five methods | 20545bf132e6 | 125 |

The completion batch ran 105 ideal Window core cases and 48 ideal B cases. The two full B4 ideal cases from timing at RngRun 6 passed verification and are included once. Compared with the archived ideal Window core, 0 of 105 cases changed in at least one collected metric.

## Rebuild from raw results

Use the four directories containing case folders with done.json and traces. The original core directory supplies the three unchanged methods. The next two supply refined ideal Window and refined Window Practical. The last supplies all five B methods. Specify a new output directory. Raw files stay outside Git.

```sh
python3 tools/five_methods.py "$ORIGINAL_CORE" "$WINDOW" "$WINDOW_PRACTICAL" "$B_ALL_METHODS" rebuilt
```
