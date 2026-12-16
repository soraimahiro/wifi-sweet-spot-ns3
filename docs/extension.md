# VAAA experiments on patched ns-3.48

[繁體中文](extension-zh.md) · [Algorithms](vaaa-family.md) · [Results and versions](../results/README.md)

The completed AP-only study uses a 4 ms budget. Its [five-method core](../results/core-c10c8b657524/summary.csv) and the [refined comparison](../results/refined-20545bf132e6/summary.csv) cover A and the S scenarios. The [focused B study](../results/refined-20545bf132e6/B-focused/README.md) is complete with 75 verified cases. The commands below reproduce it independently of the core.

## Choose a scope

| Scope | Traffic and methods | Cases per member | Five members |
|---|---|---:|---:|
| `B-focused` | B4, B8, B12, B16, B20 with Four-Delay, VAAA Practical and VAAA Window Practical | 15 | 75 |
| `core` (default) | A plus 5 S scenarios × 4 profiles, all five methods | 105 | 525 |
| `B` | B2 through B20 in steps of 2 plus B40, all five methods | 55 | 275 |
| `all` | Core plus full B | 160 | 800 |

Members 1–5 use RngRun 6–10 respectively. Keep the member number fixed. The five methods are the four [VAAA variants](vaaa-family.md) and the previously presented Four-Delay baseline. The original [715-case study](vaaa-study.md) used RngRun 1–5 and different controls.

**B-focused is a subset of B.** It asks how the two local controllers compare with Four-Delay as load rises. Each 60 s case uses 16 APs, N voice uplinks and N TCP downloads. B4 means four of each. The focused set shares the earlier team's five loads. Older results use different settings. Do not pool them or count a focused run twice. There is no B40 stress point in the focused set.

## Core design

A has one periodic voice uplink and one TCP download over 180 s. S1 mixes home traffic. S2a and S2b isolate voice priority. S3 includes roaming and S4 adds a co-channel neighbor. S3 lasts 120 s and the other S cases last 45 s, with 5 s of warm-up. Each S scenario includes continuous speech and talk spurts with packet offsets of 0, ±1 or ±3 ms. Zero offset still includes silence.

## Set up once

Place the project in the scratch directory of a clean Linux or WSL ns-3.48 tree. Check that scratch/wifi-sweet-spot/CMakeLists.txt exists. Run commands from the ns-3 root. Use the same optimized shared-library configuration across members. Apply the runtime patch only on a clean tree. If it is already applied, skip the patch command. The runner checks the source hashes.

```bash
repo=scratch/wifi-sweet-spot
cat VERSION
git apply --check "$repo/runtime/ns-3.48.patch" && git apply "$repo/runtime/ns-3.48.patch"
./ns3 configure --build-profile=optimized --disable-werror
```

## Preview and run

From the ns-3 root, preview your cases first. The refined fingerprint starts with `20545bf132e6`. The selector only filters existing cases, so choosing a scope does not change their fingerprint.

```bash
member=1
study=scratch/wifi-sweet-spot/tools/extension.py
scope=B-focused
python3 "$study" "$member" --scope "$scope"
```

To run an assigned block, use the same shell and scope for every command.

```bash
python3 "$study" "$member" --scope "$scope" --run --jobs 2
python3 "$study" "$member" --scope "$scope" --check
python3 "$study" "$member" --scope "$scope" --pack
```

Return the printed ZIP and retain the case folders. The runner checks completed records and skips matching cases. For an interrupted case, inspect its run.log and preserve the incomplete folder outside the batch before retrying. The packer refuses an existing ZIP.

## Coordinator

Extract the five ZIPs for one release and scope into `out/vaaa-extension`, preserving the release directory. For the focused experiment use the following command from the ns-3 root.

```bash
python3 scratch/wifi-sweet-spot/tools/extension.py collect --scope B-focused
```

Collection checks controller audits, manifests and voice creation schedules. It writes `B-focused-runs.csv` and `B-focused-flows.csv` in the release directory. For a different scope use its exact name throughout. Use `all` only if all 800 cases are complete. Compare within scenario, profile and RngRun before averaging. The summary field `git_commit` in S runs contains the simulation fingerprint.

## Resume B after a zero forecast count

Keep all five **c10c8b657524** core ZIPs and the existing output tree. No core rerun, repack or runtime change is needed. For legacy collection or B recovery, use a separate checkout of commit `ebae4d4` (merged PR #11) for the entire procedure. The release ID now covers simulation sources, build and runtime inputs, and the effective command and assignment for every case. Only the exact original simulation digest maps to the full legacy release ID. Changes confined to validation do not invalidate the experiment.

Use recovery only for simulations known to have finished before the old `forecast=0` check failed. Missing completion records do not preserve the process exit status. Run from the same ns-3 root with the original member number and any original `--out` argument.

```bash
member=1
study=scratch/wifi-sweet-spot/tools/extension.py
python3 "$study" "$member" --scope B --recover-b
```

Recovery starts no simulations. It checks existing B Window Practical cases and only adds a missing `done.json` after validating the zero cap count, AP records, cohort counts and a verified original VAAA peer with matching initial STA positions and voice traffic. If checks fail, investigate first and preserve the incomplete folder outside the batch. Continue on that legacy checkout with `--scope B`. Completed cases are rechecked and skipped.
