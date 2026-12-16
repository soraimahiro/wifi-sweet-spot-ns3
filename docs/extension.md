# Five-member VAAA extension

[繁體中文操作指南](extension-zh.md) · [Study log](extension-results.md) · [Historical results](history.md)

Use **tools/extension.py** for this package. Keep the earlier 715-case study separate. The new assignment compares three candidates with original VAAA and Four-Delay on the same traffic, AP-only settings and patched ns-3.48 runtime.

Both `vaaa-window` and `vaaa-window-practical` now require five prior observations before a gap longer than 2.5 estimated periods can reset the timing history. Forecasts still start after two observations. The refined simulation ID starts with `20545bf132e6`. Keep the archived `c10c8b657524` results separate.

## Who runs what

| Member | RngRun | Core cases | B cases |
|---|---:|---:|---:|
| 1 | 6 | 105 | 55 |
| 2 | 7 | 105 | 55 |
| 3 | 8 | 105 | 55 |
| 4 | 9 | 105 | 55 |
| 5 | 10 | 105 | 55 |

Core includes A and S1, S2a, S2b, S3 and S4. The five S scenarios each get continuous voice plus three spurt profiles. Run B separately to keep the heavier sweep out of the first return. Each member uses the same ID for both batches. Each ID gets its own random run. The first batch has 525 cases, followed by 275 for B. No old output belongs in either.

Use the same checkout across the team. A previous local kit used release 10aff9bd6874. This branch includes the newer original study runner from main, so its fingerprint differs. Keep output folders separate. Do not restart any older assignments.

Core has 5 A cases and 100 S cases per member. B has 11 loads per method (2 through 20 by twos, plus 40). The original eight-method study used runs 1–5. Only original VAAA and Four-Delay are carried forward as controls. The new study compares those with VAAA Practical, VAAA Window and VAAA Window Practical. Run numbers 6–10 keep the new data separate.

## Resume B after a zero forecast count

Keep all five **c10c8b657524** core ZIPs and the existing output tree. No core rerun, repack or runtime change is needed. For legacy collection or B recovery, use a separate checkout of commit `ebae4d4` (merged PR #11) for the entire procedure. The release ID now covers simulation sources, build and runtime inputs, and the effective command and assignment for every case. Only the exact original simulation digest maps to the full legacy release ID. Changes confined to validation do not invalidate the experiment.

Use recovery only for simulations known to have finished before the old `forecast=0` check failed. Missing completion records do not preserve the process exit status. Run from the same ns-3 root with the original member number and any original `--out` argument.

```bash
member=1
study=scratch/wifi-sweet-spot/tools/extension.py
python3 "$study" "$member" --scope B --recover-b
```

Recovery starts no simulations. It checks existing B Window Practical cases and only adds a missing `done.json` after validating the zero cap count, AP records, cohort counts and a verified original VAAA peer with matching initial STA positions and voice traffic. If checks fail, investigate first and preserve the incomplete folder outside the batch. Continue with the B commands below. Completed cases are rechecked and skipped.

## Set up once

Place the project in the scratch directory of a clean Linux or WSL ns-3.48 tree. Check that scratch/wifi-sweet-spot/CMakeLists.txt exists. Run commands from the ns-3 root. Use the same optimized shared-library configuration across members. Apply the runtime patch only on a clean tree. If it is already applied, skip the patch command. The runner checks the source hashes.

```bash
repo=scratch/wifi-sweet-spot
cat VERSION
git apply --check "$repo/runtime/ns-3.48.patch" && git apply "$repo/runtime/ns-3.48.patch"
./ns3 configure --build-profile=optimized --disable-werror
```

## Run and return

Set the member number once. Preview prints the commands and release fingerprint without running simulations. Verify that the fingerprint starts with **20545bf132e6** for the refined code. This is a source digest, independent of any enclosing Git repository.

```bash
member=1
study=scratch/wifi-sweet-spot/tools/extension.py
python3 "$study" "$member" --scope core
python3 "$study" "$member" --scope core --run --jobs 2
python3 "$study" "$member" --scope core --check
python3 "$study" "$member" --scope core --pack
```

Return the printed core ZIP. Retain the case folders. Then run the second batch.

```bash
python3 "$study" "$member" --scope B --run --jobs 2
python3 "$study" "$member" --scope B --check
python3 "$study" "$member" --scope B --pack
```

A repeated run validates and skips matching complete cases. If an interrupted folder lacks done.json, preserve it outside the batch directory before retrying. Check run.log for the failed command. Preserve prior ZIPs before repacking. The packer refuses an existing filename. Do not edit results or fabricate completion records.

## Coordinator

Extract the five original extension core ZIPs directly into out/vaaa-extension. Each ZIP includes its release directory. Preserve the same structure when adding B. Use the separate commands as returns arrive.

```bash
study=scratch/wifi-sweet-spot/tools/extension.py
python3 "$study" collect --scope core
python3 "$study" collect --scope B
python3 "$study" collect --scope all
```

Collection rechecks the case manifest, output hashes, controller audits and voice schedule before emitting per-run and per-flow CSVs under `out/vaaa-extension/<release-prefix>`. It rejects missing or changed cases. Compare methods within each scenario, profile and RngRun before averaging. A case with offset 0 still includes silence. Keep it separate from continuous voice. The S summary's git_commit field contains the source fingerprint. Old tools/vaaa_study.py and old sh launchers are retained for provenance only.
