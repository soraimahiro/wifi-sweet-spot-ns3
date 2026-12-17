# Original VAAA team study · 715 planned cases

For AP-only jitter experiments see [the extension](extension.md). To recover or verify the original returns, use the original simulator checkout at ccab8dd with its existing runtime and outputs. This branch changes simulator sources.

[繁體中文操作指南](TEAM_GUIDE.md) · [Algorithm and pilot results](vaaa.md)

One matched block per member. Member 1 runs RngRun 1, member 2 runs 2, and so on through 5. Each runs 143 simulations on their own machine. Keep the same revision and patched ns-3.48 sources across machines. One member's machine and random run are confounded, so compare algorithms within each block before averaging. This protocol supersedes the older division by scenario only for this study.

## Setup once per member

Use a clean dedicated Linux or WSL ns-3.48 tree. Place this checkout at scratch/wifi-sweet-spot. Start in the ns-3 root. The patch adds the per-build airtime callback, optional final-build observer and stale PHY / channel-switch safeguards. It changes the common Wi-Fi runtime. Rebuild and rerun every comparator there. The new hook requires shared libraries on Linux. Stock ns-3 and 3.49 are outside this protocol.

```bash
REPO=scratch/wifi-sweet-spot
git -C "$REPO" rev-parse HEAD
git apply --check "$REPO/runtime/ns-3.48.patch" && git apply "$REPO/runtime/ns-3.48.patch"
./ns3 configure --build-profile=optimized
```

Apply once. Compare the printed commit with the team before running. The runner checks VERSION and the six patched source hashes and builds both targets. Do not reuse old build directories. Keep the repo clean and use the same compiler and environment where practical.

The optional smoke test is `bash scratch/wifi-sweet-spot/run.sh`. It runs a short VAAA paper scenario under out/vaaa-smoke and contributes no team cases.

## Assignments

Use the row matching your member number. Omit `--run` to print the plan. Adjust `--jobs 4` for available memory and cores.

| Member | Command from the ns-3 root | Runs |
|---|---|---:|
| 1 | `python3 scratch/wifi-sweet-spot/tools/vaaa_study.py 1 --run --jobs 4` | 143 |
| 2 | `python3 scratch/wifi-sweet-spot/tools/vaaa_study.py 2 --run --jobs 4` | 143 |
| 3 | `python3 scratch/wifi-sweet-spot/tools/vaaa_study.py 3 --run --jobs 4` | 143 |
| 4 | `python3 scratch/wifi-sweet-spot/tools/vaaa_study.py 4 --run --jobs 4` | 143 |
| 5 | `python3 scratch/wifi-sweet-spot/tools/vaaa_study.py 5 --run --jobs 4` | 143 |

### Choosing scenarios

`--scenarios` selects part of the block. The default `all` is the full 143-case plan. `core` keeps A and S1–S4 (55 cases, 7 VAAA) and skips the B load sweep. B takes about 90% of the CPU time of a full block, and N = 40 alone takes roughly 40 minutes per case. `B` selects only the load sweep. Single names can also be combined, for example `--scenarios A,s3`. Pass the same value to `--run`, `--check`, `--pack` and `collect`. A partial ZIP is named with a suffix, for example `vaaa-member1-<revision>-core.zip`. A full block also passes a `core` check, so existing full runs need no new simulations.

~~~bash
python3 scratch/wifi-sweet-spot/tools/vaaa_study.py 1 --run --jobs 4 --scenarios core
~~~

### Revisions

Each completed case records the commit it ran at. A case from another commit stays valid when that commit and the current checkout have identical `CMakeLists.txt`, `cc/`, `lib/`, `runtime/` and `sh/`, and the case's arguments match apart from the `--gitCommit` label. Docs and tooling commits therefore do not invalidate finished cases. Any change to those simulation paths does, and the affected cases must be rerun. The commit must exist in the local checkout, so fetch before checking or collecting.

VAAA is the proposed method. Four-Delay is the primary comparator. The six additional configurations are no aggregation, maximum aggregation, symmetric M1, asymmetric m1-orig, M2 (1.618, 0.618) and M2 (2.0, 0.618). The second M2 is labelled `m2-double` in the collected plots. It invokes m2 with explicit factors. M1 and m1-orig add 3,000 bytes at or below budget. Above budget they subtract 3,000 and 30,000 bytes respectively. M2 grows only strictly below budget. Both M2 variants shrink by multiplying by 0.618 otherwise. The 4 ms voice budget is fixed. These are matched method comparisons. Use only --algo=vaaa for the proposed method. Historical pilots and prior batch folders are excluded.

| Case | Duration | Per member | Across five |
|---|---:|---:|---:|
| A, 1 AP, 1 TCP download and 1 voice uplink | 180 s | 8 | 40 |
| B, 16 APs, N downlink TCP and N uplink voice network-wide at each N = 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 40 | 60 s each | 88 | 440 |
| S1 including six additional AP-only runs | 45 s | 14 | 70 |
| S2a and S2b | 45 s each | 16 | 80 |
| S3 including four-delay without reset | 120 s | 9 | 45 |
| S4 | 45 s | 8 | 40 |
| Total | | 143 | 715 |

B follows the [original launcher](../legacy/sh/test431.sh) from N = 2 through 20 in steps of two (400 runs). Report N = 40 separately as an extra stress test (40 runs). Each load uses all eight methods and five matched runs.

S1 and S2 preserve the 90 original jobs, including both S1 control scopes for m1, m2 and four-delay. Original seed, duration, warmup, topology, traffic, QoS, queue, measurement and M2 defaults are retained. Only output organization and revision labels differ in the normalized launch comparison. VAAA updates membership on handoff independently of the periodic manager, so there is no duplicate VAAA reset ablation. The S3 check requires at least five handoffs. N is a load setting for B only. A includes the original illustrative run 2.

## Verify and send your block

Run these from the same ns-3 root, replacing 1 with your number. Neither command launches simulations. Each member should see 143 cases including 18 VAAA and 19 Four-Delay. A missing or incompatible case blocks packaging.

~~~bash
python3 scratch/wifi-sweet-spot/tools/vaaa_study.py 1 --check
python3 scratch/wifi-sweet-spot/tools/vaaa_study.py 1 --pack
~~~

Send the printed `out/vaaa-study/vaaa-member1-<revision>.zip` and keep the source directories locally. The archive contains only that member's case folders with completion records, logs and run outputs. Leave room for the ZIP. Move a previous ZIP aside before repacking.

If verification fails, check the output path and version before starting any new simulations. A complete matching case is skipped on resume. Inspect run.log and move any incomplete case directory aside before retrying. Preserve results from earlier commits separately. A legacy export with just scenario folders cannot establish runtime or parameter equivalence.

## Collection and analysis

From the ns-3 root unpack the five trusted member ZIPs directly into the same empty `out/vaaa-study/` directory. Keep the individual case folders directly below that directory. For example, one expected path is `out/vaaa-study/A_algo-vaaa_ctrlsta-1_resetho-1_seed-1/done.json`. Use the same checkout as all five members. Plotting needs NumPy and Matplotlib.

```bash
python3 scratch/wifi-sweet-spot/tools/vaaa_study.py collect
python3 scratch/wifi-sweet-spot/plot_realistic.py --input-dir out/vaaa-study/realistic --output-dir out/vaaa-study/figures
```

For a partial study pass the same selection, for example `collect --scenarios core`. Collection verifies the expected completion records, revision, runtime source fingerprint, parameters and key files. It writes index.json including the original paper average lines, and prepares the realistic plotting tree. For A plot the first 120 seconds of run 2 separately from whole-run results. For B compare each N separately. Paper application endpoint bytes and native deadline misses are supplemental. Native misses include packets created from application start with deadline strictly before stop that were late or absent. The realistic repo's over-4-ms percentage uses received packets only. Report loss separately. Never pool these metrics or the earlier development screens.

For each outcome report the five individual differences from four-delay, mean difference and paired 95% t interval (mean ± 2.776 × sample SD / √5). Show other baselines alongside. Compare throughput and delay separately. Include game, video and neighbor metrics where present. Per-build airtime cannot be interpreted as periodic byte-cap oscillation. Treat VAAA's legacy byte fields as unavailable. Five runs give limited precision, especially across many comparisons.
