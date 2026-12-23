# Experimental Setup and Results

This report documents the full experimental design, measurement definitions, and verified results of `wifi-sweet-spot`, spanning:
1. **Phase 1 — Reference Paper Benchmarks**: Single-AP time series (Experiment A) and 16-AP multi-user scaling (Experiment B), reproducing J. Saldana et al., *"Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs,"* IEEE Commun. Lett., 2021.
2. **Phase 2 — Realistic Wi-Fi Scenarios (`s1`, `s2a`, `s2b`, `s3`, `s4`)**: Five home and office topologies evaluating mixed traffic, QoS isolation, dual-AP roaming, and co-channel neighbor interference.
3. **Phase 3 — Practical Extensions (AP-Only Control, Voice Jitter, and Focused B Scaling)**: Evaluating AP-only deployment (`controlStas=0`), talk spurts with ±0/±1/±3 ms release jitter, the five-observation silence guard refinement, and a 75-run AP-only Experiment B load sweep.

For detailed controller rules and mathematical definitions, see [algorithm.md](algorithm.md). For raw derived CSV tables and release provenance, see [results/README.md](../results/README.md).

---

## 1. Key Concepts

- **A-MPDU (Frame Aggregation)**: Packing multiple small Wi-Fi frames into one large transmission. Larger aggregates boost bulk TCP throughput, but force latency-sensitive VoIP packets to wait until the transmission finishes.
- **4 ms Latency Budget**: The end-to-end one-way VoIP delay threshold used across all experiments. Because the wired AP-to-server hop consumes ~1 ms, roughly 3 ms of wireless slack remains.
- **Airtime Cap vs. Byte Cap**: Periodic controllers (`Method #1`, `Method #2`, `Four-Delay`) adjust a byte ceiling every 0.25 s. The `VAAA` family limits PPDU airtime directly (in nanoseconds) at each A-MPDU build so competing traffic does not cross an upcoming voice arrival.
- **EDCA QoS (`AC_VO` vs. `AC_BE`)**: Wi-Fi access categories. Marking voice as `AC_VO` gives it priority channel access over best-effort downloads (`AC_BE`).
- **Queue Disc (`FqCoDel` vs. `FIFO`) & Bufferbloat**: `FIFO` places all flows in one queue, allowing saturated downloads to trap voice packets behind a long backlog (bufferbloat). `FqCoDel` isolates flows into separate queues.
- **P95 / P99 & CDF**: P95 captures the slowest 5% tail of received packets; P99 captures the slowest 1% (online gaming latency spikes). On a CDF plot, curves further toward the top-left indicate lower latency.
- **Talk Spurts & Jitter**: Real calls alternate between active speech bursts and silence pauses, with packet release times fluctuating around a nominal 20 ms cadence.
- **OBSS (Overlapping BSS)**: Neighboring Wi-Fi networks sharing the same channel and competing for airtime without coordination.

---

## 2. Simulation Environment and Control Variables

- **Runtime**: All experiments run on ns-3.48 (`optimized`). Phase 1 Experiment A, Phase 2 (`s1`–`s4`, 235 runs across 8 algorithm settings), and Phase 3 (650 five-method AP-only runs: 525 core + 125 Experiment B) use ns-3.48 patched with [runtime/ns-3.48.patch](../runtime/ns-3.48.patch). Phase 1 Experiment B (73 runs) uses unpatched ns-3.48.
- **Phase 2 Unified Radio & Network Controls**:
  - PHY/MAC: IEEE 802.11ac, 5 GHz, 20 MHz, 1 spatial stream, `SpectrumWifiPhy`, `LogDistance` ($\gamma = 3.0$), `IdealWifiManager`. Transmit power is `16 dBm` by default; `s3` is calibrated to `8.5 dBm` with `RxSensitivity = -84 dBm`.
  - Transport & Queues: `TcpCubic` (MSS 1448 B), wired backbone `1 Gbps / 1 ms` (`s3` traverses a 10 Gbps CSMA bridge before the 1 Gbps / 1 ms link), `WifiMacQueue` fixed at `500p / 500ms`, and `0–20 ms` random start offset per UDP flow.
  - Controllers & Statistics: Periodic controllers sample `FlowMonitor` every `0.25 s` and tune `AC_BE | AC_BK` within `1,600–65,535 B` (`Method #1` uses the paper's corrected symmetric ±3,000 B step via `--algo=m1`, rather than the legacy v199 script's −30,000 B / +3,000 B step preserved under `--algo=m1-orig`). `VAAA` caps `AC_BE | AC_BK` airtime per build. Phase 2 runs 5 seeds (`RngRun = 1–5`, excluding a 5 s warmup). Error bars in figures denote 95% confidence intervals (Student-$t$); table `±` values denote sample standard deviations.
- **Metric Definitions (Do Not Pool Across Phases)**:
  - In Phase 2 (`s1`–`s4`), `VoIP >4ms (%)` measures received voice packets exceeding 4 ms; packet loss is reported separately.
  - In Phase 3 (`results/`), `miss_pct` counts both late first receipts (>4 ms) and missing packets among attempts whose 4 ms deadline falls before simulation stop. P95 is always computed over received packets only.

---

## 3. Phase 1: Reference Paper Benchmarks

Follows the paper's PHY/MAC settings (802.11ac, `FriisSpectrum`, `-3 dBm`, no QoS priority).

### 3.1 Experiment A: Single-AP Time Series (1 AP, 180 s, seed 2)

- **Goal**: Observe how periodic byte-cap control and per-build airtime control (`VAAA`) react over time as mobile users walk around a single AP.
- **Setup & Metrics**: 1 AP serving 1 TCP download STA and 1 VoIP uplink STA, both walking randomly at 1 m/s for 180 s. Every 0.25 s, TCP throughput (Fig. 1 left axis, orange) and mean VoIP delay (right axis, blue) are recorded; Fig. 1 displays the first 120 s.
- **Expected Outcome**: `Always-Agg` achieves peak throughput with severe delay spikes; `No-Agg` minimizes delay at heavy throughput loss; periodic algorithms sit in between; `VAAA` should preserve near-maximum throughput while keeping mean delay low.

![Experiment A Setup](figures/slides/setup_expA_en.svg)

Fig. 1 confirms this behavior: `Method #1`, `Method #2`, and `Four-Delay` all pull the 120 s mean VoIP delay down to ~6.4 ms while keeping 82%–84% of `Always-Agg` throughput (`Method #2` achieves the lowest peak spike at 25.9 ms). `VAAA` reduces mean delay even below `No-Agg` (4.99 ms over 120 s; 4.77 ms over 180 s) while retaining 96% of full TCP throughput (22.22 Mbps), though isolated contention/retransmission spikes can still reach 61.8 ms.

![Experiment A Time Series](figures/fig1_exp1_timeseries.png)

| Policy | First 120 s TCP (Mbps) | First 120 s VoIP Mean / Max (ms) | Full 180 s TCP (Mbps) | Full 180 s VoIP Mean (ms) |
| --- | ---: | ---: | ---: | ---: |
| (a) No-Agg | 13.43 | 6.11 / 32.2 | 14.03 | 5.88 |
| (b) Always-Agg | 23.08 | 10.68 / 64.8 | 25.28 | 11.91 |
| (c) Method #1 | 19.03 | 6.38 / 32.8 | 20.90 | 6.11 |
| (d) Method #2 | 19.40 | 6.39 / 25.9 | 21.11 | 6.24 |
| (e) Four-Delay | 19.03 | 6.42 / 28.6 | 20.74 | 6.11 |
| (f) VAAA | 22.22 | 4.99 / 61.8 | 24.34 | 4.77 |

### 3.2 Experiment B: 16-AP Multi-User Scaling (60 s, 3 seeds)

- **Goal**: Reproduce the paper's multi-user scalability sweep and verify whether periodic controllers maintain latency and aggregate throughput as load grows.
- **Setup & Metrics**: 16 APs in a 4×4 grid (50 m spacing, 16 non-overlapping channels), testing $N \in \{4, 8, 12, 16, 20\}$ mobile TCP download users and $N$ mobile VoIP uplink users for 60 s (three seeds requested, two completed for No-Agg at N=16 and N=20). Fig. 2(a)–(b) plots mean VoIP one-way delay and aggregate TCP throughput with 95% CI (the bottom row, Fig. 2(c)–(d), shows the Phase 3 AP-only `B-focused` VAAA sweep discussed in Section 9.2).
- **Expected Outcome**: `Always-Agg` delay climbs rapidly with $N$, `No-Agg` throughput drops by half, and dynamic methods cut delay while retaining most throughput.

![Experiment B Setup](figures/slides/setup_expB_en.svg)

In Fig. 2(a)–(b), `Always-Agg` delay escalates to 12.85 ms overall while `No-Agg` drops to 47.2% throughput. All three periodic dynamic methods retain 85%–86% of throughput and cut delay by more than half: `Method #2` achieves the lowest mean delay (5.12 ms, −60.2%), `Method #1` achieves slightly higher throughput (211.5 Mbps), and `Four-Delay` (5.98 ms / 209.9 Mbps) sits between them within one standard deviation of `Method #1`. For the AP-only `VAAA` multi-user load sweep in Fig. 2(c)–(d), see Section 9.2 (`B-focused`).

![Experiment B 16-AP Multi-User Scaling (Phase 1 Baseline & Phase 3 Focused B)](figures/fig2_exp2_scaling.png)

| Algorithm | Mean VoIP Delay (ms) | Aggregate TCP (Mbps) | Throughput Retention | Delay Reduction |
| --- | ---: | ---: | ---: | ---: |
| No-Agg\* | 4.52 ± 2.41 | 115.77 ± 39.60 | 47.2% | 64.8% |
| Always-Agg | 12.85 ± 7.53 | 245.07 ± 79.60 | 100.0% | 0.0% |
| Method #1 | 6.23 ± 3.23 | 211.48 ± 61.77 | 86.3% | 51.5% |
| Method #2 | 5.12 ± 2.37 | 208.23 ± 59.69 | 85.0% | 60.2% |
| Four-Delay | 5.98 ± 3.03 | 209.90 ± 59.00 | 85.6% | 53.5% |

*\*Pooled over completed stock runs. No-Agg has 13 runs. The other four methods have 15 each. No-Agg therefore gives less weight to the two highest loads.*

#### No-Agg retries on ns-3.48

Stock ns-3.48 reproduced both failures in `WifiPhyStateHelper::SwitchToRx` with the message `Invalid WifiPhy state RX`. The simulations stopped at 4.120369584 s (N=16) and 28.700025087 s (N=20). Both completed with the same RngRun after applying only the [CCA guard](../runtime/replication/cca-only.patch) from the project's Wi-Fi patch. It prevents clearing the busy indication while a reception is active. The VAAA hooks were disabled.

| N | RngRun | Runtime | Mean VoIP delay (ms) | VoIP loss | TCP (Mbps) |
|---:|---:|---|---:|---:|---:|
| 4 | 3 | Stock control | 2.54756 | 0.500% | 63.7711 |
| 4 | 3 | CCA-only control | 2.50542 | 0.475% | 60.6487 |
| 16 | 1 | CCA-only retry | 6.80542 | 15.0521% | 128.317 |
| 20 | 2 | CCA-only retry | 6.04880 | 10.3767% | 178.756 |

The stock control reproduced the archived row exactly. The guard also changed that successful case, so the [three supplemental rows](../results/exp2/cca-only/test411_average.txt) are excluded from the stock table and Figure 2 confidence intervals. [Retry instructions](../results/README.md#no-agg-retries).

---

## 4. Scenario 1 (`s1`): Living Room Mixed Traffic

- **Goal**: Evaluate stability under realistic mixed home traffic (bidirectional bulk TCP + bursty 4K streaming + voice + unmarked gaming) and ablate AP-only vs. AP+STA bidirectional control.
- **Setup & Metrics**: 1 AP (`FqCoDel`) with 4 STAs for 45 s (last 40 s scored):
  - Laptop (bidirectional bulk TCP, `AC_BE`): total background TCP throughput (standalone TCP chart below and Fig. 3).
  - Phone (bidirectional VoIP UDP, `AC_VO`): per-packet delay plotted as 0.5 s sliding-window means (Fig. 4), >4 ms violation rate (Fig. 5a), and ablation P95 (Fig. 5d).
  - TV (4 MB 4K chunk every 2 s over TCP, `AC_BE`): stall-free ratio within 2 s (Fig. 5c, excluded from bulk TCP).
  - Desktop (bidirectional gaming UDP, unmarked `AC_BE`): per-packet P99 latency (Fig. 5b).
- **Expected Outcome**: `No-Agg` should stall 4K streaming; `VAAA` should cut voice delay and jitter well below 0.25 s periodic controllers; controlling both AP and uploading STAs should outperform AP-only control.

![Scenario 1 Setup](figures/slides/setup_s1_en.svg)

In Fig. 4 (10–35 s sliding-window mean delay), `Always-Agg` fluctuates around 4–6 ms (mean 4.34 ms, jitter SD 2.76 ms). `Method #1`, `Method #2`, and `Four-Delay` reduce the mean to 3.63–3.71 ms but still cross the 4 ms budget with 2.22–2.28 ms jitter SD. `VAAA` tracks the `No-Agg (ref)` dashed line closely (mean 1.19 ms vs. 1.21 ms; jitter SD 0.16 ms vs. 0.15 ms).

![Scenario 1 Voice Latency Waveform](figures/fig4_s1_waveform.png)

Fig. 5 shows the application QoE and ablation results: `No-Agg` yields 0% voice violations but 0% 4K playback (complete stall). All dynamic methods maintain 97%–100% 4K smoothness and ~40 Mbps laptop throughput. `VAAA` reduces voice >4 ms violations to 0.0%; among periodic controllers, `Method #2` is lowest (33.4%, 100% 4K) while `Four-Delay` (36.6%) has the smoothest A-MPDU control (2,855 B vs. 19,351 B for `Method #2`). Unmarked gaming shares `AC_BE` with bulk TCP (Fig. 5b), so P99 remains 388–430 ms whenever aggregation is enabled (`VAAA` lowest at 388.4 ms vs. `No-Agg` 141.5 ms). The ablation (Fig. 5d) highlights `VAAA`'s sensitivity to uplink bulk traffic: AP-only control yields 6.6 ms P95 because laptop uplink TCP blocks voice, whereas enabling AP+STA control restores 1.5 ms P95.

![Scenario 1 QoE and Ablation](figures/fig5_s1_qoe_ablation.png)
![Scenario 1 Bulk TCP Throughput](figures/fig_s1_tcp.png)

| Algorithm | Bulk TCP (Mbps) | VoIP Up / Down P95 (ms) | VoIP >4ms (%) | Gaming P99 (ms) | 4K Stall-Free (%) | A-MPDU Churn (B) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| No-Agg | 15.0 ± 0.0 | 1.53 / 1.46 | 0.0 ± 0.0 | 141.5 ± 0.2 | 0.0 ± 0.0 | 0 |
| Always-Agg | 41.0 ± 0.2 | 10.63 / 8.97 | 48.1 ± 1.1 | 430.4 ± 9.6 | 93.0 ± 2.7 | 0 |
| Method #1 | 40.1 ± 0.2 | 8.68 / 7.50 | 37.4 ± 1.3 | 405.4 ± 49.7 | 99.0 ± 2.2 | 3,000 ± 0 |
| Method #2 | 40.0 ± 0.1 | 8.63 / 7.53 | 33.4 ± 1.3 | 413.9 ± 16.2 | 100.0 ± 0.0 | 19,351 ± 612 |
| Four-Delay | 40.3 ± 0.2 | 8.61 / 7.55 | 36.6 ± 0.9 | 408.8 ± 6.3 | 97.0 ± 2.7 | 2,855 ± 48 |
| VAAA | 40.7 ± 0.1 | 1.55 / 1.48 | 0.0 ± 0.0 | 388.4 ± 25.5 | 99.0 ± 2.2 | N/A |

**Takeaway**: Under QoS-isolated mixed home traffic, bidirectional `VAAA` achieves 0.0% voice violations with 40.7 Mbps TCP and 99% 4K smoothness. Among periodic methods, `Method #2` has the lowest voice violation rate at the cost of high A-MPDU churn, whereas `Four-Delay` is the most stable.

---

## 5. Scenario 2 (`s2a` / `s2b`): Single-Device Multitasking and QoS Isolation

- **Goal**: Isolate the impact of Wi-Fi EDCA QoS (`AC_VO` vs. `AC_BE`) when the same devices simultaneously run saturated downlink TCP and bidirectional VoIP.
- **Setup & Metrics**: 1 AP with 2 static STAs (at `±8 m`), each running downlink TCP and bidirectional VoIP for 45 s. Both `s2a` and `s2b` use `FIFO 1000p`; the sole difference is voice marking (`AC_VO` in `s2a`, `AC_BE` in `s2b`). Fig. 6 plots the pooled per-packet delay CDF across all 4 voice flows.
- **Expected Outcome**: Dynamic aggregation should work cleanly in `s2a`, but shrinking A-MPDU in `s2b` should slow FIFO draining and trigger downlink bufferbloat.

![Scenario 2 Topology](figures/slides/setup_s2_topo_en.svg)
![Scenario 2 Queue Comparison](figures/slides/setup_s2_queue_en.svg)

Fig. 6 shows a sharp split between the two configurations:
- **`s2a` (with QoS, left)**: `VAAA` overlaps `No-Agg` almost completely (1.42 ms P95 on both links, 0.0% >4 ms) while delivering 56.8 Mbps TCP (97% of `Always-Agg`). Periodic controllers achieve 57.6–57.8 Mbps (~1 Mbps higher than `VAAA`) but incur 32.9%–35.7% >4 ms violations (`Method #2` lowest; `Four-Delay` lowest churn).
- **`s2b` (no QoS + FIFO, right)**: Above the 50th percentile (downlink voice), `Method #1`, `Method #2`, `Four-Delay`, and `No-Agg` throttle aggregation so heavily that FIFO draining stalls—TCP collapses from 61 to ~22 Mbps and downlink P95 worsens to 95.8 ms. `VAAA` only caps airtime briefly around voice arrivals and exempts the voice-carrying queue, preserving 57.3 Mbps and keeping downlink P95 at 38.7 ms (near `Always-Agg`'s 34.3 ms), but violations still reach 54.2% because shared FIFO queueing cannot be solved by aggregation control alone.

![Scenario 2 Latency CDF](figures/fig6_s2_cdf.png)
![Scenario 2a Bulk TCP Throughput](figures/fig_s2a_tcp.png)
![Scenario 2b Bulk TCP Throughput](figures/fig_s2b_tcp.png)

| Scenario | Algorithm | Bulk TCP (Mbps) | VoIP Up / Down P95 (ms) | VoIP >4ms (%) | A-MPDU Churn (B) |
| --- | --- | ---: | ---: | ---: | ---: |
| `s2a` | No-Agg / Always-Agg | 21.3 / 58.5 | 1.44 / 1.42 vs. 9.63 / 7.37 | 0.0 / 46.5 | 0 / 0 |
| `s2a` | Method #1 | 57.8 ± 0.2 | 8.02 / 6.24 | 35.7 ± 1.1 | 3,000 ± 0 |
| `s2a` | Method #2 | 57.7 ± 0.1 | 8.05 / 6.50 | 32.9 ± 1.1 | 20,584 ± 799 |
| `s2a` | Four-Delay | 57.6 ± 0.1 | 7.93 / 6.10 | 34.7 ± 1.3 | 2,843 ± 65 |
| `s2a` | VAAA | 56.8 ± 0.6 | 1.42 / 1.42 | 0.0 ± 0.0 | N/A |
| `s2b` | Always-Agg | 61.2 ± 0.1 | 26.47 / 34.27 | 86.1 ± 0.3 | 0 |
| `s2b` | Method #1 / #2 / Four-Delay | 22.0–22.9 | 2.3–2.5 / 95.82 | 50.4–50.7 | 0–99 |
| `s2b` | VAAA | 57.3 ± 1.8 | 7.67 / 38.73 | 54.2 ± 2.2 | N/A |

**Takeaway**: EDCA QoS queue separation is a prerequisite for meeting the 4 ms voice budget; without it (`s2b`), `VAAA` avoids throughput collapse and 95 ms tail latency but still misses over half of voice deadlines.

---

## 6. Scenario 3 (`s3`): Office Corridor Roaming (Dual-AP Handoff)

- **Goal**: Measure post-handoff latency recovery and background throughput as a voice STA roams across two non-overlapping APs, and test `Four-Delay`'s handoff reset (`reset=0` vs. `reset=1`).
- **Setup & Metrics**: Two APs at `0 m` (Ch 36) and `50 m` (Ch 149) joined via an L2 bridge, each serving 1 downlink and 1 uplink bulk TCP STA. One roaming phone walks back and forth between `5 m` and `45 m` at `2.0 m/s` for 120 s (5–6 handoffs per run). Fig. 7a aligns all handoffs at $\Delta t = 0$ to plot uplink recovery; Fig. 7b compares aggregate background TCP throughput.
- **Expected Outcome**: Re-association produces an unavoidable brief latency spike and ~5% packet loss; in steady state after handoff, `VAAA` should recover to `No-Agg`-level delay while keeping full throughput.

![Scenario 3 Topology](figures/slides/setup_s3_topo_en.svg)
![Scenario 3 Mobility Pattern](figures/slides/setup_s3_mobility_en.svg)

In Fig. 7a, every policy—including `No-Agg`—exhibits a 25–37 ms transient spike during the 0.1–0.6 s after handoff and 4.9%–5.5% loss (`Always-Agg` reaches 14.0% loss). After ~0.6 s, `VAAA` settles cleanly onto the `No-Agg (ref)` baseline (~1.3 ms mean; 0.5% >4 ms overall; 1.64 / 1.73 ms P95) while preserving 108.7 Mbps aggregate TCP (Fig. 7b)—2.5× `No-Agg`'s 42.9 Mbps. Periodic controllers also keep 106.5–107.6 Mbps with 34.4%–38.8% >4 ms (`Four-Delay` shows identical results for `reset=0` and `reset=1`, with the lowest churn at 2,784 B).

![Scenario 3 Handoff Recovery](figures/fig7_s3_handoff.png)

| Algorithm | Bulk TCP (Mbps) | VoIP Up / Down P95 (ms) | VoIP >4ms (%) | Packet Loss (%) | A-MPDU Churn (B) |
| --- | ---: | ---: | ---: | ---: | ---: |
| No-Agg | 42.9 ± 0.2 | 1.60 / 1.58 | 0.8 ± 0.1 | 4.86 ± 0.25 | 0 |
| Always-Agg | 109.4 ± 2.8 | 12.00 / 10.08 | 51.5 ± 1.3 | 14.04 ± 19.97 | 0 |
| Method #1 | 107.6 ± 0.3 | 9.24 / 8.20 | 38.8 ± 0.7 | 5.44 ± 0.49 | 3,178 ± 34 |
| Method #2 | 107.4 ± 0.3 | 9.11 / 7.98 | 34.4 ± 1.3 | 5.46 ± 0.71 | 18,360 ± 458 |
| Four-Delay | 106.5 ± 0.4 | 8.79 / 7.79 | 35.5 ± 1.4 | 5.18 ± 0.31 | 2,784 ± 40 |
| VAAA | 108.7 ± 0.1 | 1.64 / 1.73 | 0.5 ± 0.1 | 5.30 ± 0.18 | N/A |

**Takeaway**: Handoff transients (~5% loss and brief spikes) stem from 802.11 roaming and L2 bridge re-learning; during steady state, `VAAA` combines `No-Agg` latency (1.6–1.7 ms P95) with `Always-Agg` throughput (108.7 Mbps).

---

## 7. Scenario 4 (`s4`): Apartment Co-Channel OBSS Interference

- **Goal**: Test whether dynamic controllers fall into an ineffective backoff trap when voice delay is driven by an uncontrolled co-channel neighbor.
- **Setup & Metrics**: Home AP #1 (`0 m`, identical 4-device mix to `s1`, controlled) and Neighbor AP #2 (`20 m`, separate SSID, uncontrolled `65,535 B` serving 2 saturated TCP downloads) share Channel 36. Fig. 8 compares home TCP collapse from `s1` to `s4` (8a), channel bandwidth split (8b), and VoIP P95 plus time spent pinned at `1,600 B` (8c).
- **Expected Outcome**: Neighbor transmissions should prevent any single-AP controller from keeping voice below 4 ms; delay-driven periodic controllers risk pinning at minimum aggregation and surrendering airtime to the neighbor, whereas `VAAA` should retain more home throughput.

![Scenario 4 Setup](figures/slides/setup_s4_en.svg)

Fig. 8c confirms the physical limit: VoIP P95 is stuck at 9.9–10.9 ms across all 6 policies (>4 ms violation rate 45.4%–51.2%). However, in Fig. 8a–b, `Method #1`, `Method #2`, and `Four-Delay` remain pinned at `1,600 B` for 78%–84% of the run, collapsing home TCP to 0.3–0.5 Mbps while the neighbor claims 54.1–54.5 Mbps. Because `VAAA` only caps aggregation briefly around expected voice arrivals, it retains 6.4 Mbps of home throughput (>12× the periodic controllers; neighbor gets 47.0 Mbps), though still below unthrottled `Always-Agg` (9.8 Mbps).

![Scenario 4 OBSS Robustness](figures/fig8_s4_obss.png)

| Algorithm | Home TCP (Mbps) | Neighbor TCP (Mbps) | VoIP Up / Down P95 (ms) | VoIP >4ms (%) | Gaming P99 (ms) |
| --- | ---: | ---: | ---: | ---: | ---: |
| No-Agg | 0.1 ± 0.0 | 55.3 ± 0.3 | 10.19 / 9.92 | 48.8 ± 1.0 | 499.7 ± 0.5 |
| Always-Agg | 9.8 ± 1.7 | 43.6 ± 2.0 | 11.28 / 10.55 | 51.2 ± 1.2 | 475.6 ± 5.0 |
| Method #1 | 0.5 ± 0.1 | 54.1 ± 0.3 | 10.07 / 9.71 | 48.3 ± 1.8 | 480.4 ± 1.6 |
| Method #2 | 0.3 ± 0.1 | 54.5 ± 0.4 | 9.95 / 9.78 | 48.4 ± 1.3 | 479.0 ± 4.1 |
| Four-Delay | 0.5 ± 0.1 | 54.2 ± 0.2 | 9.96 / 9.72 | 48.3 ± 1.8 | 479.1 ± 1.3 |
| VAAA | 6.4 ± 1.3 | 47.0 ± 1.9 | 10.45 / 9.91 | 45.4 ± 2.4 | 474.8 ± 2.3 |

**Takeaway**: Co-channel OBSS is a shared ceiling for single-AP aggregation control (voice P95 stays ~10 ms), but `VAAA` avoids the periodic backoff trap that hands virtually the entire channel to an aggressive neighbor.

---

## 8. Phase 2 Cross-Scenario Summary

Fig. 3 aligns VoIP P95 latency (top row, log scale, red dashed line at 4 ms) and bulk TCP throughput (bottom row) across all five realistic scenarios:
- **QoS-enabled topologies (`s1`, `s2a`, `s3`)**: Periodic algorithms retain near-`Always-Agg` throughput, but VoIP P95 remains at 7–9 ms. `VAAA` lowers P95 to 1.4–1.7 ms (matching `No-Agg`) while keeping 97%–99% of full TCP throughput.
- **Unmarked shared FIFO (`s2b`)**: Periodic controllers repeatedly shrink A-MPDU, dragging throughput down to ~22 Mbps and worsening downlink P95 to 95.8 ms. `VAAA` preserves 57.3 Mbps and lowers P95 to 38.7 ms, yet still cannot meet the 4 ms target without QoS separation.
- **Co-channel neighbor interference (`s4`)**: VoIP P95 stalls near ~10 ms for every algorithm, but `VAAA` avoids locking at minimum aggregation and retains 6.4 Mbps home throughput versus 0.3–0.5 Mbps for periodic controllers.

![Cross-Scenario Summary](figures/fig3_pareto.png)

---

## 9. Phase 3: AP-Only Control, Voice Jitter, and Focused Experiment B

Phase 2 assumed bidirectional AP+STA control and perfectly regular 20 ms continuous voice. Phase 3 tests two real-world constraints under strict **AP-only control (`controlStas=0`)** using fresh seeds `RngRun = 6–10`:
1. **Irregular speech**: Talk spurts (160 B UDP, 13–80 nominal frames per spurt, 60–650 ms silence) with uniform per-packet release offsets of ±0 ms, ±1 ms, and ±3 ms (yielding inter-packet gaps of 14–26 ms at ±3 ms).
2. **No remote oracle**: AP-local passive sensing (`VAAA-Practical` and `VAAA-Window-Practical`).

All 650 matched AP-only runs (525 core + 125 Experiment B) are unified in [results/five-method/](../results/README.md):
- **`c10c8b657524` (315 core runs)**: Unchanged core methods (`VAAA`, `VAAA-Practical`, `Four-Delay`).
- **`20545bf132e6` (210 core + 125 Experiment B runs)**: Adds the five-observation silence guard to `ArrivalWindow`. Both `VAAA-Window` and `VAAA-Window-Practical` were rerun across all 105 core cases (0 of 105 ideal `VAAA-Window` cases changed in any collected metric), and all five methods completed all 125 Experiment B cases (`B4`–`B20`).

![Phase 3 Extension Setup](figures/slides/setup_extension_en.svg)

### 9.1 Voice Jitter and Cross-Scenario AP-Only Evaluation

- **Goal**: Measure how single-gap `VAAA` degrades under talk spurts and jitter, quantify the gain from windowing (`VAAA-Window`) and AP-local sensing (`VAAA-Practical`), and verify the five-observation silence guard in `VAAA-Window-Practical (Refined)`.
- **Metrics**: Voice 4 ms miss rate (`miss_pct`, combining >4 ms late arrivals and missing packets) and bulk TCP throughput across Experiment A and `s1`–`s4` (Fig. 9 and Fig. 10).
- **Expected Outcome**: Single-gap `VAAA` should degrade sharply under ±1–±3 ms jitter; windowed predictors should absorb jitter at some TCP throughput cost; the silence guard should eliminate false restarts in Experiment A and `s1`.

Fig. 9 shows the jitter sensitivity on `s1` and `s2a`:
- On `s2a` (right column, downlink bulk TCP), original `VAAA` jumps from 0.00% misses (continuous) to 21.37% (±1 ms) and 25.86% (±3 ms). `VAAA-Window` holds misses to 2.95% (±1 ms) and 3.27% (±3 ms), trading TCP throughput from 57.17 to 51.08 Mbps. Purely AP-local `VAAA-Practical` achieves 2.10% at ±1 ms and 13.78% at ±3 ms. `VAAA-Window-Practical (Refined)` achieves the lowest miss rate at ±3 ms (2.64%) with 48.87 Mbps TCP (identical before and after the silence guard on `s2a`).
- On `s1` (left column, AP-only cannot throttle the uploading laptop), original `VAAA` degrades from 20.08% to 35.16% at ±3 ms (nearly matching `Four-Delay`'s 36.53%). `VAAA-Window-Practical (Refined)` achieves the lowest miss rate across all four profiles (13.57%–15.32%, down from ~30%–34% before the silence guard), trading bulk TCP down to 32.65–33.77 Mbps versus 34.98–36.51 Mbps for `VAAA-Practical` and ~40.8 Mbps for `Four-Delay`.

![Voice Jitter and Talk-Spurt Sensitivity](figures/fig9_jitter_sensitivity.png)

Fig. 10 summarizes all six scenarios under AP-only control (Continuous vs. Talk Spurts ±3 ms):
- **Effect of the silence guard**: On Experiment A, `VAAA-Window-Practical` drops from 74.29% misses (7,740 false restarts/run) to 23.30% (297 restarts/run), outperforming `VAAA-Practical` (24.11%) and `Four-Delay` (36.84%), though its received P95 (34.20 ms) still exceeds `Four-Delay`'s 21.86 ms.
- **Roaming (`s3`, AP-only)**: Without STA uplink control, miss rates cluster around 35%–43%; `VAAA-Window-Practical (Refined)` leads at ±3 ms (35.50% vs. 37.66% for `Four-Delay` and 41.53% for `VAAA-Practical`), while `Four-Delay` edges out at ±1 ms (37.50% vs. 38.77%).
- **Structural limits (`s2b` and `s4`)**: Unmarked `s2b` misses >99.8% of downlink deadlines across all methods (overall ~50%–60%), and `s4` OBSS sits near ~48%–50%, though all VAAA variants still preserve 2×–5× more bulk TCP throughput than `Four-Delay`.

![AP-Only Cross-Scenario Comparison](figures/fig10_extension_overview.png)

| Scenario (AP-only) | Profile | Four-Delay (Miss% / Mbps) | VAAA-Window\* (Miss% / Mbps) | VAAA-Practical (Miss% / Mbps) | VAAA-Window-Practical Refined (Miss% / Mbps) |
| --- | --- | ---: | ---: | ---: | ---: |
| Exp A | Continuous | 36.84 / 28.68 | 11.73 / 34.03 | 24.11 / 33.62 | 23.30 / 31.51 |
| `s1` | Cont. / ±3 ms | 35.62 / 36.53 (40.15 / 40.82) | 20.08 / 22.39 (40.54 / 39.21) | 16.43 / 21.85 (34.98 / 36.27) | 13.57 / 14.60 (32.65 / 33.12) |
| `s2a` | Cont. / ±3 ms | 34.54 / 34.80 (57.52 / 58.73) | 0.00 / 3.27 (57.17 / 51.08) | 0.00 / 13.78 (49.31 / 52.11) | 0.26 / 2.64 (48.77 / 48.87) |
| `s2b` | Cont. / ±3 ms | 50.61 / 50.98 (22.89 / 23.16) | 51.28 / 54.45 (60.13 / 56.34) | 50.61 / 60.31 (49.81 / 53.32) | 52.09 / 54.67 (48.17 / 49.46) |
| `s3` | Cont. / ±3 ms | 42.80 / 37.66 (106.17 / 107.17) | 32.89 / 37.24 (108.60 / 109.02) | 37.38 / 41.53 (107.96 / 109.25) | 35.98 / 35.50 (107.18 / 108.15) |
| `s4` | Cont. / ±3 ms | 50.09 / 48.71 (1.68 / 1.26) | 50.14 / 50.32 (7.41 / 7.26) | 50.20 / 49.92 (4.67 / 6.13) | 50.38 / 50.01 (4.68 / 3.55) |

*\*Both `VAAA-Window` and `VAAA-Window-Practical` use the refined `20545bf132e6` release (all 105 ideal `VAAA-Window` core cases were identical before and after the silence guard); all rows come from the unified 650-run table in [results/five-method/summary.csv](../results/five-method/summary.csv).*

### 9.2 Five-Method AP-Only Experiment B Load Sweep (16 APs, 125 Verified Cases)

- **Goal**: Evaluate how all five AP-only controllers (both ideal and practical VAAA variants plus `Four-Delay`) scale under increasing multi-user load across 16 APs without voice priority.
- **Setup & Metrics**: 16 APs, 60 s continuous traffic without QoS priority, $N \in \{4, 8, 12, 16, 20\}$ mobile voice uplinks and $N$ TCP downloads, `RngRun = 6–10` (125 matched cases across all five methods, release `20545bf132e6`). Fig. 2(c)–(d) above plots mean 4 ms miss rate and aggregate TCP throughput with 95% CI alongside the Phase 1 baseline.
- **Expected Outcome**: Ideal-information `VAAA` and `VAAA-Window` should form the lower miss-rate bound; among AP-local practical methods, `VAAA-Window-Practical` should achieve lower miss rates than `VAAA-Practical` and `Four-Delay`, trading some TCP throughput at higher loads.

In Fig. 2(c)–(d), ideal `VAAA` and `VAAA-Window` produce identical results on continuous voice without jitter and set the overall lower miss-rate bound (10.01% at B4 to 31.59% at B20, with 121.97–324.25 Mbps TCP). Among AP-local practical controllers, `VAAA-Window-Practical (Refined)` achieves the lowest mean 4 ms miss rate at all five loads (10.94% to 33.27%—within 0.9–3.7 percentage points of the ideal bound) and consistently outperforms `Four-Delay` on aggregate TCP throughput (+6.0 Mbps at B4 to +35.4 Mbps at B20). Compared with `VAAA-Practical`, `VAAA-Window-Practical` cuts miss rate by 1.4–2.9 percentage points from B8 to B20 while trading TCP throughput (298.75 vs. 330.12 Mbps at B20). Notably, at B20 `VAAA-Window-Practical` has a higher missing-packet share (11.96% vs. 8.96% for `VAAA-Practical`) even as its combined late-or-missing rate is lower, and `Four-Delay` maintains lower received-packet P95 across loads (36.94 ms vs. 60.02 ms at B20).

| Load | VAAA / VAAA-Window (Ideal) | VAAA-Window-Practical | VAAA-Practical | Four-Delay |
| --- | ---: | ---: | ---: | ---: |
| B4 | 10.01% / 121.97 | 10.94% / 121.02 | 11.16% / 120.04 | 12.63% / 115.00 |
| B8 | 18.80% / 173.27 | 21.42% / 171.48 | 22.84% / 174.60 | 21.93% / 162.27 |
| B12 | 15.30% / 252.27 | 18.42% / 240.14 | 19.97% / 249.49 | 20.39% / 231.27 |
| B16 | 24.77% / 290.46 | 28.52% / 269.89 | 30.96% / 288.67 | 31.09% / 235.38 |
| B20 | 31.59% / 324.25 | 33.27% / 298.75 | 36.13% / 330.12 | 36.03% / 263.36 |

**Takeaway**: Across both single-AP jitter tests and 16-AP multi-user scaling under AP-only control, `VAAA-Window-Practical (Refined)` provides the strongest overall deadline protection among practical methods while preserving substantial throughput gains over `Four-Delay`, at a moderate throughput trade-off relative to `VAAA-Practical`.

---

## 10. Summary, Applicability, and Limitations

### Objective Positioning of Controllers

- **Method #1 (`m1`)**: Simplest periodic byte-cap rule, no MAC patch required, strong throughput in Experiment B (211.5 Mbps) and `s2a` (57.8 Mbps), but slow linear descent and prone to pinning at `1,600 B` under OBSS (`s4`).
- **Method #2 (`m2`)**: Fastest periodic reaction, lowest mean delay in Phase 1 Experiment B (5.12 ms), and lowest voice violation rate among periodic methods in `s1`, `s2a`, and `s3` (with 100% 4K in `s1`), at the expense of severe A-MPDU churn (16,000–20,500 B).
- **Four-Delay (`four-delay`)**: Reduces periodic A-MPDU churn by >85% versus `Method #2` without modifying ns-3, and maintains lower received-packet P95 in unprioritized Experiment B, but remains limited by the 0.25 s control loop and −3,000 B descent.
- **VAAA Family**: Replacing periodic byte caps with per-build airtime caps achieves near-`No-Agg` latency (1.4–1.7 ms P95, 0%–0.5% >4 ms) and near-`Always-Agg` throughput in QoS-enabled `s1`, `s2a`, and `s3` under bidirectional control, while avoiding throughput collapse in `s2b` and `s4`. Under realistic AP-only control and ±3 ms talk-spurt jitter, `VAAA-Window-Practical (Refined)` leads all five methods in `s2a` at ±3 ms. In A and at all five B loads it leads the two practical variants and Four-Delay on miss rate. Both ideal controllers have lower miss rates in A and B.

### Applicability and Limitations

- **Effective domain**: QoS-enabled mixed home networks (`s1`), multitasking devices (`s2a`), multi-AP roaming steady state (`s3`), and multi-AP AP-only scaling (`B-focused`).
- **Hard boundaries**: Unmarked shared FIFO queues (`s2b` bufferbloat) and heavy co-channel OBSS (`s4`), where aggregation control alone cannot meet a 4 ms voice target.
- **Simulation caveats**: Uses `IdealWifiManager` and 1 spatial stream (no rate-adaptation errors or MIMO); `VAAA` requires the `runtime/ns-3.48.patch` MAC-layer callback (commercial chipset feasibility untested); the five seeds (`RngRun = 6–10`) were reused across diagnosis and refinement, so results characterize these paired simulations rather than independent out-of-sample validation.
- **Reproducing figures**: All plots in `docs/figures/` (Fig. 1–10 and per-scenario TCP charts) can be regenerated from `results/` via `python3 plot.py all` (outputs to `out/figures/` by default). Full run datasets and provenance live in [results/README.md](../results/README.md).
