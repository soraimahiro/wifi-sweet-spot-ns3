# VAAA for Wi-Fi A-MPDU aggregation

**New AP-only experiments** · [Jitter study and five-member assignments](docs/extension.md) · [Original results and pilot log](docs/extension-results.md) · [繁體中文](docs/extension-zh.md)

The original benchmark below uses a separate runner. Keep its returns with the original study revision.

[Research progression and presentation notes](docs/research-progression.md) — paper reproduction, Four-Delay and VAAA.

[繁體中文](README.zh-TW.md) · [Team instructions](docs/vaaa-study.md) · [Algorithm and pilots](docs/vaaa.md) · [Experiment design](docs/experiment_design.md)

[Original research](#paper) · [Standalone commands](#standalone) · [Paired Four-Delay study](#paired)

VAAA limits the airtime of competing aggregates when voice is waiting or expected soon. It estimates the next arrival from the last packet gap. The study measures the trade-off between voice deadlines and bulk throughput against Four-Delay and six other configurations.

## Run your assigned block

Use the **[patched ns-3.48 setup](docs/vaaa-study.md#setup-once-per-member)** first. Start in the ns-3 root. Replace 1 with your member number (1–5). Each member uses one RngRun for all methods and scenarios.

~~~bash
member=1
study=scratch/wifi-sweet-spot/tools/vaaa_study.py
python3 "$study" "$member"             # preview only
python3 "$study" "$member" --run --jobs 4
python3 "$study" "$member" --pack
~~~

Send the printed ZIP from `out/vaaa-study/`. The runner verifies **143 cases per member**, including 18 VAAA and 19 Four-Delay runs. Across five members the study covers 715 cases. Use `--check` to inspect a block without starting or packing any simulations.

## Research and reproduction

- [Controller](lib/vaaa.cc) and [runtime patch](runtime/ns-3.48.patch). Both simulators select VAAA with `--algo=vaaa`. The [study runner](tools/vaaa_study.py) sets every controller explicitly.
- [Paper A and B](cc/sweet-spot-paper.cc) cover one AP and 16 APs. B uses even N from 2 to 20 plus a separate N = 40 stress test.
- [S1–S4](cc/wifi-realistic-scenarios.cc) cover mixed traffic, priority isolation, roaming and co-channel interference.
- [Collection and plots](docs/vaaa-study.md#collection-and-analysis). [Pilot measurements](docs/vaaa.md#development-checks) are separate from the formal benchmark.
- [Historical experiments](docs/history.md) include the original paper launchers and earlier results. Keep their output separate from the VAAA study.

<a id="paper"></a>

## Original research and experiments

The [pre-VAAA README](https://github.com/soraimahiro/wifi-sweet-spot-ns3/blob/12f5bdc/README.md) records the original setup. The sections below retain its experiment descriptions, figure mappings and porting notes, with commands updated for this checkout.

ns3 scripts for simulating scenarios in which dynamic 802.11 frame aggregation is studied.

A previous version of this study can be found here: https://github.com/Wi5/ns3_802.11_frame_aggregation


## Citation

Please cite the original study when using this code.

Jose Saldana, Omer Topal, Jose Ruiz-Mas, Julian Fernandez-Navajas, "Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs," in IEEE Communications Letters, vol. 25, no. 4, pp. 1368-1372, April 2021, doi: [10.1109/LCOMM.2020.3044231](https://doi.org/10.1109/LCOMM.2020.3044231)

https://ieeexplore.ieee.org/document/9291427

Author's self-archive version: https://github.com/wifi-sweet-spot/ns3/blob/main/LCOMM3044231_authors_version.pdf


## Content of the repository

The VAAA extension adds the [controller](lib/vaaa.cc), [ns-3 patch](runtime/ns-3.48.patch) and [team runner](tools/vaaa_study.py).

```
CMakeLists.txt        builds every cc/*.cc as a program, linked with lib/*.cc
cc/
  sweet-spot-paper.cc         the experiments of the paper (refactored v199)
  wifi-realistic-scenarios.cc life-like scenarios (s1, s2a, s2b, s3, s4)
lib/                  reusable modules (no main)
  ampdu-controller            noagg, always, m1, m1-orig, m2, four-delay
  vaaa                        VAAA airtime controller
  ampdu-actuator              sets <AC>_MaxAmpduSize of a node (fails if nothing matched)
  association-tracker         STA -> AP association, multi-flow flags, handoff by channel switch
  flow-kpi-monitor            per-interval delay/jitter/throughput of each flow (FlowMonitor)
  central-aggregation-manager every interval: KPIs -> controller of each AP -> actuator
  packet-latency-recorder     per-packet app-layer latency CSV via RxWithSeqTsSize
  result-writer               <name>_<surname>_flows.txt and <name>_average.txt
sh/
  exp1.sh             experiment A: Fig. 2 of the paper (plotted by plot_fig2.py;
                      several seeds averaged by summarize_fig2.py)
  exp2.sh             experiment B: Fig. 4-9, one test of legacy/sh/ per argument
                      (plotted by plot_exp2.py)
  exp_realistic.sh    realistic scenarios runner (s1, s2a, s2b, s3, s4; plotted by
                      plot_realistic.py)
docs/
  PAPER_TESTS.md      each test of the paper and how to run it (Traditional Chinese)
  reproduce_report.md report of the ns-3.48 port and of Fig. 2 (Traditional Chinese)
  experiment_design.md experiment specification for Phase 1 & Phase 2 (Traditional Chinese)
  TEAM_GUIDE.md       5-person execution & result merging guide (Traditional Chinese)
  AGENT_GUIDE.md      instructions for teammates' AI coding agents (Traditional Chinese)
run.sh                VAAA smoke test (4 APs, 10 s)
legacy/               original programs and scripts, not built (see legacy/README.md)
```

The original programs (v199, v199b, v199b11-b16, v215; ns-3.48 port) are in
`legacy/cc/`; their ns-3.30 versions are in the git history.
`cc/sweet-spot-paper.cc` keeps only what the paper uses
(802.11ac, SpectrumWifiPhy, topology 2, no video). It creates the ns-3 objects
in the same order as v199, so for the same `RngRun` it writes exactly the same
`_KPIs.txt`, `_AMPDUvalues.txt`, `_flows.txt` and `_average.txt` files as v199
(checked with `legacy/verify.sh` for noagg, always, m1 and m2).

### A-MPDU algorithms (`--algo`)

| `--algo` | Paper | v199 parameters |
|---|---|---|
| `vaaa` | Bound aggregate airtime using pending and predicted voice arrivals | Added in this study |
| `noagg` | No aggregation | `--rateAPsWithAMPDUenabled=0.0` |
| `always` | Aggregation always active | `--rateAPsWithAMPDUenabled=1.0 --aggregationDynamicAlgorithm=0` |
| `m1` | Method #1 (paper text): symmetric linear decrease (`stepAdjustAmpdu`), linear increase (`stepAdjustAmpdu`) | — |
| `m1-orig` | Method #1 (v199 code): asymmetric decrease (10 x `stepAdjustAmpdu`), linear increase (`stepAdjustAmpdu`) | `--aggregationDynamicAlgorithm=1 --methodAdjustAmpdu=0` |
| `m2` | Method #2: x `m2Decrease` at or above the budget, x `m2Increase` below | `--aggregationDynamicAlgorithm=1 --methodAdjustAmpdu=3` |
| `four-delay` | 4-sample least-squares trend hold + symmetric ±`stepAdjustAmpdu` | — |

Paper simulator defaults: `--m2Increase=2.0 --m2Decrease=0.618` (v199). Note that the paper's
Fig. 4-7 curve of Method #2 (`test521.sh`) used v199b11, i.e. `--m2Increase=1.618`.

Other options of the controller: `--latencyBudget` (s), `--stepAdjustAmpdu`
(bytes), `--maxAmpduSize`, `--timeMonitorKPIs` (control interval, s) and
`--controlStas` (also apply the AP's size to its non-VoIP STAs, default 1 as
v199). New algorithms implement `AmpduController` in `lib/ampdu-controller.h`
and are added to `CreateController()`.

### Figures of the paper

`sweet-spot-paper` runs one simulation; `sh/exp1.sh` (Fig. 2) and
`sh/exp2.sh <test>` (Fig. 4-9) run it for every number of users and seed of
the original scripts in `legacy/sh/`. See [PAPER_TESTS.md](docs/PAPER_TESTS.md) for
each test, its options and the tests that are not ported (`test414`,
`test432`, `test434`).

v199 options that no longer exist: `wifiModel`, `version80211`,
`errorRateModel`, `topology`, `enablePcap`, `generateHistograms`,
`numberVideoDownload`, `aggregationDisableAlgorithm`, `rateAPsWithAMPDUenabled`,
`aggregationDynamicAlgorithm`, `methodAdjustAmpdu` (and the v215 dual-band
options).

<a id="standalone"></a>

## Reproduce individual experiments

> These commands run individual experiments. Use the [team runner](docs/vaaa-study.md) for formal submissions. The [original M1 smoke test](https://github.com/soraimahiro/wifi-sweet-spot-ns3/blob/12f5bdc/run.sh) is preserved at its original revision. The current `run.sh` runs VAAA on patched ns-3.48.

Run from the ns-3 root. Use the patched ns-3.48 setup for the VAAA smoke test.

```bash
./ns3 run "sweet-spot-paper --help"
bash scratch/wifi-sweet-spot/run.sh                           # VAAA smoke test (patched ns-3.48)
bash scratch/wifi-sweet-spot/sh/exp1.sh                       # Fig. 2 (3 runs of 180 s) and plot
bash scratch/wifi-sweet-spot/sh/exp2.sh test431 test521       # Fig. 4-9 runs
USERS=2 SEEDS=1 bash scratch/wifi-sweet-spot/sh/exp2.sh test431

# Realistic scenarios (s1, s2a, s2b, s3, s4)
./ns3 run "wifi-realistic-scenarios --help"
bash scratch/wifi-sweet-spot/sh/exp_realistic.sh s1 s4        # run selected scenarios
PILOT=1 SEEDS=1 bash scratch/wifi-sweet-spot/sh/exp_realistic.sh all

# Aggregate & plot (outputs to out/wifi-sweet-spot/figures/)
python3 scratch/wifi-sweet-spot/plot_exp2.py
python3 scratch/wifi-sweet-spot/plot_realistic.py --input-dir out/wifi-sweet-spot/realistic --output-dir out/wifi-sweet-spot/figures
```

`sweet-spot-paper` writes `<name>_<surname>_KPIs.txt`, `_AMPDUvalues.txt`,
`_positions.txt`, `_flows.txt` (appended) and `<name>_average.txt` (appended)
to `out/wifi-sweet-spot/<exp1|exp2|verify>/`.
`wifi-realistic-scenarios` writes independent per-run `_summary.json`,
`_packets.csv`, `_ampdu.txt`, `_chunks.csv` and `_handoffs.csv` files to
`out/wifi-sweet-spot/realistic/<scenario>/`.
See [TEAM_GUIDE.md](docs/archive/TEAM_GUIDE.md) and [experiment_design.md](docs/archive/experiment_design.md)
for the original experiment specification and historical team assignments.

## Ported to ns-3.48

The original programs were ported from ns-3.30.1 to ns-3.48 before the
refactoring (the ns-3.30 versions are in the git history). Changes:

| ns-3.30.1 | ns-3.48 |
|---|---|
| `YansWifiPhyHelper::Default ()`, `SpectrumWifiPhyHelper::Default ()` | plain constructors |
| `WIFI_PHY_STANDARD_80211n_5GHZ` / `_2_4GHZ` / `80211ac` / `80211g` / `80211a` | `WIFI_STANDARD_80211n` / `80211ac` / `80211g` / `80211a`; the band is now given by the channel |
| PHY attributes `ChannelNumber`, `ChannelWidth` (now read-only) and `WifiPhy::SetChannelNumber ()` (removed) | `ChannelSettings` attribute, built by `ChannelSettingsStr ()` (channels 1-14 -> 2.4 GHz / 20 MHz; others -> 5 GHz / `--channelWidth`) |
| PHY attribute `ShortGuardEnabled` | removed (short GI is disabled by default) |
| `ns3::WifiPhy::EnergyDetectionThreshold` | `ns3::WifiPhy::RxSensitivity` |
| Config paths with `$ns3::RegularWifiMac/` | removed from the path (`.../Mac/BE_MaxAmpduSize`, `.../Mac/$ns3::StaWifiMac/Assoc`) |
| `TcpWestwood` + `ProtocolType=WESTWOODPLUS` | `TcpWestwoodPlus` |
| `Ptr == 0`, `isnan` | `Ptr == nullptr`, `std::isnan` |
| `InetSocketAddress::SetTos ()` (removed) | `Tos` attribute of the client application (`UdpClient`, `BulkSend`) |
| VLA `FlowStatistics x[n]` passed to `Simulator::Schedule` | `static_cast<FlowStatistics*> (x)` |
| STA->AP matching with a hard-coded `"02-06-" << mac` prefix | `Address (mac)` (the `Address` type id of `Mac48Address` is 01 in ns-3.48, so the hard-coded prefix never matched: no STA was ever found under its AP and the algorithms saw a VoIP latency of 0). `lib/` compares `Mac48Address` values directly. |

Important: with `$ns3::RegularWifiMac` in the path, `Config::Set` matched no
object and silently did nothing, i.e. the dynamic A-MPDU algorithm had no
effect. `lib/ampdu-actuator.cc` uses `Config::SetFailSafe` and aborts if the
path matches nothing.

Note: the PHY/MAC models changed between ns-3.30 and ns-3.48, so the results
are expected to follow the same trends as the paper, not to be identical.

<a id="paired"></a>

## Paired four-delay study

The four-delay controller and its matched symmetric linear baseline are retained
in `cc/sweet-spot-delay-study.cc`, with the parallel runner `run_delay_study.py`.
This separate executable preserves the original single-AP experiment and its
packet-deadline, aggregation and decision logs. It is built by the same CMake
configuration as the modular programs. Its policies are selected with
`run_delay_study.py --policies linear four-delay`.

See [DELAY_HISTORY_STUDY.md](docs/DELAY_HISTORY_STUDY.md) for build commands,
parameters, controller rules and output definitions. The modular paper and realistic simulators also support `--algo=four-delay`. The paired study retains its own runner and logs.
The original `legacy/cc/` reference programs remain unchanged for regression
comparison, and `legacy/verify.sh` does not overwrite the delay-study source.

`plot_fig2.py` supports both workflows: without arguments it reads the paper
experiment under `out/wifi-sweet-spot/exp1/` and writes combined and individual
panels; `--study-dir <results> --run <RngRun>` plots the completed paired-study
policies in that results directory.
