# Frame balanced team study

One matched block per member. Member 1 runs RngRun 1, member 2 runs 2, and so on through 5. Each runs 79 simulations on their own machine. Keep the same revision and patched ns-3.48 sources across machines. One member's machine and random run are confounded, so compare algorithms within each block before averaging. This protocol supersedes the older division by scenario only for this study.

## Setup once per member

Use a clean dedicated Linux or WSL ns-3.48 tree. Place this checkout at scratch/wifi-sweet-spot. Start in the ns-3 root. The patch adds the per-build airtime callback, optional final-build observer and stale PHY / channel-switch safeguards. It changes the common Wi-Fi runtime. Rebuild and rerun every comparator there. The new hook requires shared libraries on Linux. Stock ns-3 and 3.49 are outside this protocol.

```bash
REPO=scratch/wifi-sweet-spot
git -C "$REPO" rev-parse HEAD
git apply --check "$REPO/runtime/ns-3.48.patch"
git apply "$REPO/runtime/ns-3.48.patch"
./ns3 configure --build-profile=optimized
```

Apply once. Compare the printed commit with the team before running. The runner checks VERSION and the six patched source hashes and builds both targets. Do not reuse old build directories. Keep the repo clean and use the same compiler and environment where practical.

## Assignments

Use the row matching your member number. Omit `--run` to print the plan. Adjust `--jobs 4` for available memory and cores.

| Member | Command from the ns-3 root | Runs |
|---|---|---:|
| 1 | `python3 scratch/wifi-sweet-spot/tools/frame_study.py 1 --run --jobs 4` | 79 |
| 2 | `python3 scratch/wifi-sweet-spot/tools/frame_study.py 2 --run --jobs 4` | 79 |
| 3 | `python3 scratch/wifi-sweet-spot/tools/frame_study.py 3 --run --jobs 4` | 79 |
| 4 | `python3 scratch/wifi-sweet-spot/tools/frame_study.py 4 --run --jobs 4` | 79 |
| 5 | `python3 scratch/wifi-sweet-spot/tools/frame_study.py 5 --run --jobs 4` | 79 |

The 8 configurations are no aggregation, maximum aggregation, symmetric M1, M2 (1.618, 0.618), four-delay, asymmetric m1-orig, M2 (2.0, 0.618) and Frame balanced. The second M2 is labelled `m2-double` in the collected plots. It invokes m2 with explicit factors. Both M1 variants use 3,000 bytes per upward step. The 4 ms voice budget is fixed. These are matched method comparisons. The previous parameter sweeps and the two rejected Frame variants are outside this matrix.

| Case | Duration | Per member | Across five |
|---|---:|---:|---:|
| A, 1 AP, 1 TCP download and 1 voice uplink | 180 s | 8 | 40 |
| B, 16 APs, N downlink TCP and N uplink voice network-wide at each N = 4, 20, 40 | 60 s each | 24 | 120 |
| S1 including six additional AP-only runs | 45 s | 14 | 70 |
| S2a and S2b | 45 s each | 16 | 80 |
| S3 including four-delay without reset | 120 s | 9 | 45 |
| S4 | 45 s | 8 | 40 |
| Total | | 79 | 395 |

S1 and S2 preserve the 90 original jobs, including both S1 control scopes for m1, m2 and four-delay. Original seed, duration, warmup, topology, traffic, QoS, queue, measurement and M2 defaults are retained. Only output organization and revision labels differ in the normalized launch comparison. Frame updates membership on handoff independently of the periodic manager, so there is no duplicate Frame reset ablation. The S3 check requires at least five handoffs. N is a load setting for B only. A includes the original illustrative run 2.

## Collection and analysis

Results go to out/frame-study, one directory per case. Keep all original directories locally. Frame diagnostics can be large. Copy each member's case directories into a common out/frame-study tree without overwriting another case. For a compact handoff retain done.json, run.log, run_summary.json, packets, chunks, handoffs and ampdu traces when present, all paper text and native audit outputs, and Frame's frame-summary.json and frame-builds.csv with their original prefixes. The remaining diagnostic traces may stay on the member machine. A rerun validates completed cases. Move an incomplete case directory aside before retrying. Never append to a previous average file.

```bash
python3 scratch/wifi-sweet-spot/tools/frame_study.py collect
python3 scratch/wifi-sweet-spot/plot_realistic.py --input-dir out/frame-study/realistic --output-dir out/frame-study/figures
```

Collection verifies the expected completion records, revision, runtime source fingerprint, parameters and key files. It writes index.json including the original paper average lines, and prepares the realistic plotting tree. For A plot the first 120 seconds of run 2 separately from whole-run results. For B compare each N separately. Paper application endpoint bytes and native deadline misses are supplemental. Native misses include packets created from application start with deadline strictly before stop that were late or absent. The realistic repo's over-4-ms percentage uses received packets only. Report loss separately. Never pool these metrics or the earlier development screens.

For each outcome report the five individual differences from four-delay, mean difference and paired 95% t interval (mean ± 2.776 × sample SD / √5). Show other baselines alongside. Compare throughput and delay separately. Include game, video and neighbor metrics where present. Per-build airtime cannot be interpreted as periodic byte-cap oscillation. Treat Frame's legacy byte fields as unavailable. Five runs give limited precision, especially across many comparisons.
