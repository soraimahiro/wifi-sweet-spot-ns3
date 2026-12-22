# Frame Aggregation Control Algorithms

This document describes all A-MPDU frame aggregation controllers evaluated in `wifi-sweet-spot`, covering the fixed baselines, reference paper methods, and our two proposed controller families (`Four-Delay` and `VAAA`).

## Overview

| Algorithm | CLI Flag (`--algo`) | Control Unit | Update Cadence | Observation Scope | ns-3 Core Patch |
| --- | --- | --- | --- | --- | --- |
| No Aggregation | `noagg` | Fixed 0 B | Static | None | No |
| Always Aggregation | `always` | Fixed 65,535 B | Static | None | No |
| Paper Method #1 | `m1` (`m1-orig`) | Byte cap (B) | Every 0.25 s | End-to-end VoIP delay | No |
| Paper Method #2 | `m2` | Byte cap (B) | Every 0.25 s | End-to-end VoIP delay | No |
| Paper Method #3 / #4 | — (see paper) | Byte cap (B) | Periodic | End-to-end VoIP delay | No |
| Four-Delay (Proposed 1) | `four-delay` | Byte cap (B) | Every 0.25 s | End-to-end VoIP delay (4-sample history) | No |
| VAAA (Proposed 2a) | `vaaa` | Airtime cap (ns) | Per A-MPDU build | Ideal source creation & pending state | Yes (`ns-3.48.patch`) |
| VAAA-Window (Proposed 2b) | `vaaa-window` | Airtime cap (ns) | Per A-MPDU build | Ideal source creation & pending state | Yes (`ns-3.48.patch`) |
| VAAA-Practical (Proposed 2c) | `vaaa-practical` | Airtime cap (ns) | Per A-MPDU build | AP-local IPv4/UDP timestamps only | Yes (`ns-3.48.patch`) |
| VAAA-Window-Practical (Proposed 2d) | `vaaa-window-practical` | Airtime cap (ns) | Per A-MPDU build | AP-local IPv4/UDP timestamps only | Yes (`ns-3.48.patch`) |

---

## 1. Fixed Baselines & Reference Paper Methods

All reference algorithms below originate from J. Saldana et al., *"Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs,"* IEEE Communications Letters, 2021 ([author manuscript](../LCOMM3044231_authors_version.pdf)). Refer to the paper for full design rationale and parameter sensitivity studies.

- **No-Agg (`noagg`)**: Disables A-MPDU aggregation (`0 B`) on controlled nodes. Serves as the lower bound on VoIP latency and the lower bound on bulk TCP throughput.
- **Always-Agg (`always`)**: Fixes the maximum A-MPDU size at `65,535 B`. Serves as the upper bound on bulk TCP throughput and exposes worst-case channel-hogging delay for VoIP.
- **Paper Method #1 (`m1`, `m1-orig`)**: Linear additive adjustment evaluated every 0.25 s against the 4 ms VoIP latency budget (`1,600–65,535 B`). `m1` uses the paper's symmetric ±3,000 B step; `m1-orig` reproduces the original v199 script's asymmetric −30,000 B / +3,000 B step (`aggressiveness = 10`). See the paper for details.
- **Paper Method #2 (`m2`)**: Geometric multiplicative adjustment evaluated every 0.25 s. When delay is strictly below 4 ms, the cap is multiplied by `--m2Increase` (`1.618` in paper Fig. 4–7; `2.0` default from v199); otherwise it is multiplied by `--m2Decrease` (`0.618`). See the paper for details.
- **Paper Method #3 & Method #4**: Additional periodic byte-cap variants described in Saldana et al. (2021) (e.g., `legacy/cc/wifi-central-controlled-aggregation_v215.cc`). They are not ported to the modular C++ library; refer directly to the paper and `legacy/` for their definitions.

---

## 2. Proposed Method 1: Four-Delay (`--algo=four-delay`)

Implementation: [lib/ampdu-controller.cc](../lib/ampdu-controller.cc) (`FourDelayController`), [lib/central-aggregation-manager.cc](../lib/central-aggregation-manager.cc).

### Motivation

Periodic byte-cap controllers face a trade-off between reaction speed and stability: `Method #2` reacts quickly to delay spikes but produces severe A-MPDU oscillation (16,000–20,500 B per interval), whereas `Method #1` steps linearly but keeps increasing aggregation right up until a violation occurs. `Four-Delay` adds a short-horizon linear trend brake on top of symmetric linear stepping without requiring any modification to the ns-3 MAC layer.

### State and Inputs

Every `0.25 s`, the central manager queries `FlowMonitor` for the interval mean one-way delay of every active VoIP flow associated with a given AP and passes `maxVoipDelay` (the maximum across those flow means) to that AP's `FourDelayController`.

Each controller maintains a sliding window of up to 4 consecutive valid delay samples $d_0, d_1, d_2, d_3$ (`m_values[0..3]`, count `m_count`). The initial A-MPDU cap is `maxAmpdu` (`65,535 B`), clamped to `[1,600 B, 65,535 B]` with step size `step = 3,000 B` and latency budget $B = 4\text{ ms}$.

### Trend Score and Decision Rule

When 4 consecutive samples are available (`m_count == 4`), `Four-Delay` computes the ordinary least-squares slope over sample indices $0, 1, 2, 3$ and projects one interval ahead (clamping negative slopes to zero so falling delays do not accelerate growth):

$$\text{slope} = \frac{-3 d_0 - d_1 + d_2 + 3 d_3}{10}$$

$$\text{score} = d_3 + \max(0, \text{slope})$$

At each 0.25 s interval, the A-MPDU cap adjustment $\Delta$ is selected as follows:

1. **No VoIP samples (`voipDelays.empty()`)**: Reset history (`m_count = 0`) and hold the current cap ($\Delta = 0$).
2. **Budget exceeded ($d_3 > B$)**: Decrease linearly ($\Delta = -3,000\text{ B}$).
3. **Exact budget ($d_3 = B$)**: Hold ($\Delta = 0$).
4. **Warmup (`m_count < 4`)**: Hold ($\Delta = 0$) until 4 consecutive valid samples are collected.
5. **Rising trend brake (`score >= B`)**: Even though $d_3 < B$, the upward trend predicts a budget violation on the next interval; hold ($\Delta = 0$) instead of increasing.
6. **Safe region (`score < B`)**: Increase linearly ($\Delta = +3,000\text{ B}$).

The updated cap is clamped to `[minAmpdu, maxAmpdu]`. An optional `Reset()` hook clears `m_count = 0` upon STA handoff (evaluated in Scenario 3 via `--resetOnHandoff=0|1`).

### Characteristics and Limitations

- Requires no ns-3 core or Wi-Fi driver patch; operates purely through the standard `BE_MaxAmpduSize` / `BK_MaxAmpduSize` attributes.
- Reduces A-MPDU step-to-step oscillation below both `Method #1` and `Method #2`.
- Still fundamentally bounded by the 0.25 s sampling interval, end-to-end delay feedback requirement, and slow −3,000 B linear descent; it cannot shorten an A-MPDU already being assembled when a voice packet arrives between control ticks.

---

## 3. Proposed Method 2: VAAA Family (Voice Arrival-Aware Aggregation)

Implementations: [lib/vaaa.cc](../lib/vaaa.cc), [lib/arrival-window.h](../lib/arrival-window.h), [lib/local-vaaa.cc](../lib/local-vaaa.cc), [lib/local-policy.h](../lib/local-policy.h), and [runtime/ns-3.48.patch](../runtime/ns-3.48.patch).

### Core Paradigm: Per-Build Airtime Cap

A fixed byte limit cannot directly express channel occupancy time because the same number of bytes takes vastly different airtime at different MCS transmission rates. Furthermore, periodic 0.25 s updates react long after a voice packet has missed its 4 ms deadline.

VAAA shifts both the **unit of control** (from bytes to nanoseconds of airtime) and the **timing of control** (from periodic intervals to each A-MPDU assembly event). Whenever a controlled sender builds a competing Best-Effort or Background A-MPDU (`AC_BE` / `AC_BK`, TIDs 0–3), VAAA computes the remaining airtime before the earliest voice packet on that AP needs the wireless channel.

For example, if an AP starts assembling a TCP aggregate at 118 ms and expects an uplink voice packet at 120 ms, a proposed PPDU lasting 1.8 ms is allowed. If adding the next MPDU would extend the PPDU to 2.3 ms, VAAA stops adding frames. When no voice packet is imminent, VAAA returns infinity and leaves normal maximum aggregation intact.

### MAC-Layer Runtime Integration (`runtime/ns-3.48.patch`)

Standard ns-3 only exposes static per-AC byte caps. VAAA uses a minimal C ABI (`ns3_ampdu_peer_limit_abi_version == 1`) added to ns-3.48 via `runtime/ns-3.48.patch`:

- `ns3_ampdu_peer_airtime_set_v1(nodeId, tidMask, callback, ctx)` registers a per-build callback on controlled nodes for `tidMask = 0x0f` (TIDs 0–3, covering `AC_BE` and `AC_BK`). `AC_VO` (TIDs 6–7) is never throttled.
- During `MpduAggregator::GetNextAmpdu`, the runtime invokes the callback once per build to obtain `limitNs`. As each additional MPDU is considered, the runtime compares the proposed PPDU duration against `limitNs` and stops aggregation if the addition would exceed it.
- The **first MPDU always remains eligible** (a return value of `0` prevents adding a second MPDU, never stalling the queue). Returning `INT64_MAX` leaves normal byte-based aggregation unrestricted.
- A-MPDU airtime limiting cannot preempt an in-flight transmission, guarantee contention access on an OBSS-busy channel, or remove upstream FIFO queueing delay on another device.

### Four VAAA Variants

The VAAA family is structured along two orthogonal axes: **what information the controller observes** (ideal simulator events vs. AP-local passive sensing) and **how it models arrival timing** (single-point forecast vs. jitter-tolerant arrival window).

| Observation Scope | Single-Point Forecast | Jitter-Tolerant Arrival Window |
| --- | --- | --- |
| Ideal (source creation times & pending attempts) | **VAAA** (`vaaa`) | **VAAA-Window** (`vaaa-window`) |
| Practical (AP-local IPv4/UDP timestamps only) | **VAAA-Practical** (`vaaa-practical`) | **VAAA-Window-Practical** (`vaaa-window-practical`) |

---

### 3.1 VAAA (Original Ideal, `--algo=vaaa`)

Implementation: [lib/vaaa.cc](../lib/vaaa.cc) (`windowEnabled = false`).

Tracks each voice flow's last creation time (`last`), last positive interarrival gap (`period`), current AP association, observed wireless TID (`observedTid`), and set of unserved `pending` attempts.

**Timing model**: Let $B = 4\text{ ms}$ be the end-to-end latency budget and $P$ be the modeled wired-path delay (`1 ms` in S1/S2/S4; `1.01312 ms` in A/B/S3). The available wireless slack is $S = B - P$. On downlink, the wired hop precedes wireless transmission (`ready = creation + P`); on uplink, the packet is ready immediately at creation (`ready = creation`) and the wired hop follows wireless service.

**Decision rules**:
1. **Creation (`RecordExternalTx`)**: Updates `period = tx - last` (if positive), expires any pending attempt whose wireless deadline has already passed (`creation + B - wireAfter <= tx`), and inserts the new attempt into `pending`.
2. **Completion (`RecordExternalRx` / `Observe` on `AckedMpdu`)**: Removes a matching attempt when the application sink receives it or when the transmitting MAC receives an acknowledgment (`AckedMpdu`) on the current AP route, releasing airtime protection immediately.
3. **Roaming (`MembershipChanged`)**: When a STA moves to a new AP, clears `pending` and `observedTid` while preserving `period` so cadence survives handoff.
4. **Self-queue exemption**: When building an A-MPDU on `(node, tid)`, skips any flow whose sender equals `node` and whose `observedTid` equals `tid`. Throttling the queue that carries the voice packets themselves (as in unmarked S2b) would worsen head-of-line queueing.
5. **Airtime cap calculation**:

```text
limit = +infinity
for each voice flow f associated with the same AP:
    if sender(f) == node and observedTid(f) == tid:
        continue
    slack = budget - wired_path
    if slack <= 0:
        continue
    candidates = all creation times in f.pending
    if f.period > 0 and f.last + f.period >= now:
        append (f.last + f.period) to candidates
    for t in candidates:
        ready = t + (wired_path if downlink else 0)
        if now < ready + slack:
            limit = min(limit, max(0, ready - now))
return limit
```

Because `vaaa` extrapolates only the single most recent interarrival gap (`f.last + f.period`), irregular talk spurts or ±1–±3 ms packet release jitter can cause the forecast to land late or early.

---

### 3.2 VAAA-Window (`--algo=vaaa-window`)

Implementation: [lib/vaaa.cc](../lib/vaaa.cc) (`windowEnabled = true`) + [lib/arrival-window.h](../lib/arrival-window.h).

Replaces the single-gap forecast with a learned arrival window `[center - radius, center + radius]` built from up to `16` strictly increasing timestamps $t_0 < t_1 < \dots < t_{n-1}$ per flow:

1. **Silence detection & five-observation guard (release `20545bf132e6`)**: On a new timestamp `now`, if `n >= 5`, `period > 0`, and `now - t[n-1] > 2.5 * period`, the flow is treated as resuming after a talk-spurt pause. The timestamp buffer is cleared (`n = 0`, incrementing `restarts`), while the learned `period` is retained and the next prediction is anchored to `now + period`. Requiring at least 5 prior observations (`n >= 5`) prevents two closely spaced receptions from establishing a spuriously tiny period that would trigger false silence resets on every normal packet.
2. **Robust cadence estimation (Theil-Sen median slope)**: Computes all pairwise slopes $(t_j - t_i)/(j - i)$ for $0 \le i < j < n$ (up to $\binom{16}{2} = 120$ pairs) and takes the median `sample`. During the first 4 observations after a restart (`period > 0 && n <= 4`), smooths the estimate via `period = (3 * period + sample) / 4`; thereafter `period = sample`.
3. **Projected window center and radius**: Projects every buffered observation forward to the next arrival, $p_i = t_i + (n - i)\cdot\text{period}$, and sorts $p$.
   - `center` = median of $p$ (if `center <= now`, shifts to `now + period`).
   - `spread` = trimmed range $p_{n - 1 - \lfloor n/10 \rfloor} - p_{\lfloor n/10 \rfloor}$.
   - `radius` = $\min\!\left(\max\!\left(\lfloor \frac{2}{3}\cdot\text{spread} \rfloor,\; \text{prev\_radius if } n \le 4 \text{ else } 0\right),\; \lfloor \text{period}/3 \rfloor,\; \lfloor \frac{3}{2}\cdot\text{slack} \rfloor\right)$.
4. **Airtime cap (`ArrivalWindow::Cap`)**:
   - If `center == 0` or `now > center + radius`, returns `+infinity` (stops protecting once the upper window edge has passed).
   - Otherwise, sets a small protective floor `floor = slack / 6` when `radius > slack / 4` (else `0`) and returns:
     $$\text{cap} = \max\left(\text{floor},\; (\text{center} - \text{radius}) + \text{pathBefore} - \text{now}\right)$$
   - Pending attempts are still tracked identically to `vaaa`, and an actual creation immediately replaces the previous forecast.

---

### 3.3 VAAA-Practical (`--algo=vaaa-practical`)

Implementation: [lib/local-vaaa.cc](../lib/local-vaaa.cc) + [lib/local-policy.h](../lib/local-policy.h) (`useWindow = false`).

Removes all simulator-side oracle knowledge (no remote creation timestamps, no pending-attempt tracking, no application tags, and no STA-side modification). Runs strictly on controlled APs (`controlStas = 0`).

1. **AP-local passive packet inspection (`LocalVaaa::Radio::Inspect`)**:
   - Hooks `MacRx` (or `MacPromiscRx` on bridged APs in S3) for uplink receptions and `MacTx` for downlink submissions.
   - Inspects only fixed 20-byte IPv4 + 8-byte UDP headers (no payload or simulator tag access). Accepts unfragmented IPv4 UDP packets with total IP length `28–284 B`.
   - Identifies each directional stream by a 13-byte key: `(srcIP[4], dstIP[4], srcPort[2], dstPort[2], isDownlink[1])`. Accepts both DSCP-marked (`AC_VO`) and unmarked small UDP packets (hence small game packets can also qualify).
2. **Local cadence estimator (`LocalPolicy::History`)**:
   - Maintains up to `9` recent local timestamps per stream. Resets history (`n = 0`) after silence (`now - last >= 200 ms` or `now - last > 3 * (next - last)`).
   - Computes pairwise median slope `period` (up to 36 pairs); ignores streams with `period <= budget` or `period >= 200 ms`.
   - Projects timestamps forward to compute median `center` (`next`) and lower-quartile early bound `early = max(center - budget / 2, phase[(n - 1) / 4])`.
3. **AP-local airtime limit (`LocalPolicy::Limit`)**:
   - Never limits `tid >= 6` (`AC_VO`).
   - **Reactive downlink protection**: If any downlink voice stream was submitted to the AP MAC within the last `budget / 2` (2 ms), immediately returns `0` (single MPDU only) so the AP clears the downlink voice packet without a long competing aggregate.
   - **Predictive protection**: For each stream with a valid `next` and `now < next + budget / 2`:
     - Downlink target: `next` (local `MacTx` timestamp already includes the upstream wired hop).
     - Uplink target: `early - budget / 4` (adds a 1 ms lead time for a 4 ms budget because AP `MacRx` trails remote STA packet creation).
     - Returns the minimum `max(0, target - now)` across all tracked streams.

---

### 3.4 VAAA-Window-Practical (`--algo=vaaa-window-practical`)

Implementation: [lib/local-vaaa.cc](../lib/local-vaaa.cc) + [lib/local-policy.h](../lib/local-policy.h) (`useWindow = true`) + [lib/arrival-window.h](../lib/arrival-window.h).

Combines AP-local passive sensing from `VAAA-Practical` with the 16-sample `ArrivalWindow` estimator (including the five-observation silence guard in release `20545bf132e6`):

- Feeds local `MacRx` / `MacTx` timestamps into `h.window.Add(now, budget)`.
- Keeps the same reactive downlink check (`now - h.last < budget / 2 -> return 0`).
- Queries `h.window.Cap(now, isDownlink ? 0 : -budget / 4, budget)`, preserving the 1 ms uplink lead while letting the learned window absorb ±1–±3 ms voice jitter and talk-spurt pauses without requiring any STA-side changes or oracle information.

### Practical Trade-offs and Deployment Notes

- **Ideal vs. Practical**: `VAAA` and `VAAA-Window` establish an upper bound when source creation times and pending state are known. `VAAA-Practical` and `VAAA-Window-Practical` rely solely on AP-side timestamps; missing uplink packets leave no observation, unmarked small UDP (such as gaming) may trigger conservative protection, and hardware/firmware feasibility on commercial Wi-Fi chipsets remains to be validated outside ns-3.
- **Window vs. Single-Point**: Widening protection across a learned arrival window sharply reduces deadline misses under ±1–±3 ms jitter and talk spurts, at the cost of lower bulk TCP throughput compared with single-point prediction.
- **Role of the Five-Observation Silence Guard**: Before release `20545bf132e6`, `VAAA-Window-Practical` suffered repeated false silence restarts in Experiment A (74.29% miss rate) when two closely spaced receptions produced a tiny estimated period. Requiring `n >= 5` prior observations before declaring silence cut Experiment A misses to 23.30% and S1 misses from ~30% to 13.6%–15.3%, with the minor trade-off that a genuine pause occurring within the first four packets of a spurt is not immediately detected.
