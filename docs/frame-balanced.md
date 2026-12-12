# Frame balanced

Select `--algo=frame-balanced` in either simulator. This is the accepted controller with the shared deadline calculation. The two rejected simplifications are recorded in [development results](frame-results.md). The [team protocol](frame-study.md) covers reproduction.

## What the controller changes

An A-MPDU combines multiple MAC frames into one transmission. Larger aggregates amortize contention, preambles and acknowledgements but can make a voice packet wait for the medium. A given byte count occupies more time at a low link rate. Frame balanced therefore decides how long a background transmission may occupy the channel each time ns-3 builds an aggregate. The MAC selects the number of MPDUs that fit at the chosen PHY rate. Payload sizes stay unchanged.

The ordinary maximum byte cap remains in force. The airtime hook adds a limit for best-effort and background traffic (TIDs 0–3) on a managed AP and, when enabled, associated bulk-capable stations. Voice and video access classes keep their native MAC rules. The S4 neighbor is outside the controller. The periodic manager does not issue a second competing command. The fixed maximum controller in the front ends supplies only the initial byte limit.

## Events and decisions

1. **Observe packet creation and first application receipt.** Identify the flow, sequence, creation time, direction and serving AP. For creation time t and budget B, the deadline is t+B. Voice uses 4 ms in the study. Game traffic uses 30 ms. A first receipt by the deadline counts as timely. Close the observation only after the deadline has passed so events at exactly the deadline can count. Late or missing packets count as misses. The callback sees simulated source creation, which can precede socket acceptance. The original paper applications retain their native UDP headers.

2. **Separate radio service from application delivery.** A matching MAC acknowledgement removes the packet from remaining radio demand. The receiver might still be waiting on wired delivery, so only application receipt earns success. Match the packet, timestamp, sender, peer and association epoch to avoid retiring unrelated work. When the protected membership of an AP changes, reset the affected margins and miss streaks. Retain old outcomes in the statistics but exclude them from the new association's feedback. The release predictor must learn fresh intervals after a membership change.

3. **Update the voice safety margin.** For n newly matured attempts and m misses in the current epoch, use the following update, with time in milliseconds.

       step = min(0.5, B / 4)
       guard = clip(guard + step * (m - 0.005 * n), 0, B)

   At B = 4 ms, one miss adds 0.4975 ms and one timely packet removes 0.0025 ms before clipping. This reacts quickly to misses and releases protection slowly. The 0.5% reference is a design choice, not a guarantee. Gaming contributes deadlines but has no accumulating penalty. Otherwise recurring game delays could restrict bulk traffic for much of its 30 ms budget.

4. **Account for the queue that carries voice.** Use the observed QoS TID only for the current route and epoch, with a rate observation at most one second old. Keep protection for higher-priority traffic. For known best-effort/background downlink traffic, zero the stored margin. For the uplink, waive the margin only on a build with the same transmitting station, peer and TID. Shrinking the queue that carries voice can slow its own drainage. An unknown class receives no such bypass. After 40 consecutive misses, non-priority or unknown flows contribute demand only during a recheck window every 2 s. Window width is three estimated periods clipped to 50–250 ms. A timely receipt restores protection. This avoids permanently restricting bulk service for a persistently blocked flow. All misses remain observable.

5. **Forecast one packet per regular stream.** Smooth the creation period P and absolute interval error J with new-sample weight 0.2. Reset after a gap above 3P. Require four intervals, J ≤ 0.15P and a latest creation no older than 2.5P. Advance the predicted creation by whole periods to the first time at or after now. Use predicted creation + B − 3J as its deadline. This protects packets that might arrive during an aggregate without reading the future event queue. The jitter margin is heuristic.

6. **Estimate the work before each deadline.** Skip already delivered, radio-served, outdated or expired demand. A budget no greater than the wired path floor is physically infeasible. A pending packet with no time left beyond the post-radio path cannot be rescued. Both remain in outcome accounting. Subtract the whole wired floor for uplink and zero for downlink, since the downlink wired leg precedes Wi-Fi. The configured floor is 1 ms in S1/S2/S4 and 1.01312 ms in A/B/S3. For each remaining or forecast task use

       service = 0.2 ms + 8 * (packet_bytes + 64) / rate_bps  [convert seconds to ms]
       adjusted_deadline = deadline - post_radio_floor - applied_guard

   Use the recently observed real-time rate or 6 Mbps when unavailable. The fixed and byte allowances approximate MAC service. They do not model every collision or retransmission.

7. **Compute the airtime bound.** Sort tasks by adjusted deadline. For each prefix ending at k, subtract the service of every packet due up to k and a 0.3 ms exchange reserve. Take the tightest bound. Multiple simultaneous packets can require more time than the earliest packet alone.

       limit = max(0, min_k(adjusted_deadline[k] - now - sum(service[1..k]) - 0.3 ms))

   With no tasks there is no extra limit. For example, adjusted deadlines 2.0 and 2.3 ms from now and service estimates 0.4 and 0.5 ms give bounds 1.3 and 1.1 ms. The second deadline limits the aggregate to 1.1 ms before the following adjustments. The calculation is a virtual schedule. Wi-Fi still uses normal contention.

8. **Allow a transmission to span the next predicted release when justified.** A large safety margin can make the AP stop batching even before voice can reach the radio. The release bridge checks every voice flow at the AP. Require current higher-priority observations, feasible paths, stable per-epoch cadence and no unacknowledged live voice attempt. Estimate each next radio release as predicted creation plus the downlink wired floor, or just predicted creation for uplink. Take the earliest of these times plus each flow's 3J allowance and a 1 ns tie break. Raise the limit just enough to span that point only if the result fits both 5.484 ms and a second prefix bound computed without higher-priority voice margins. Game constraints remain. Reuse the first bound when deadlines are identical. This allowance cannot force the MAC to send a particular duration.

9. **Keep a minimum opportunity for batching.** At the selected bulk rate R, apply a floor of 0.2 ms + 8 × 1,600 / R seconds, with consistent units. The floor reduces repeated single-frame exchanges and ACK starvation. It can relax the calculated bound. Native maximum size, TXOP and PHY limits still apply, and the first MPDU can exceed the requested airtime. There is no hard deadline guarantee.

## Pseudocode

```text
on creation / application receipt / association change:
    update packet records and membership
    settle expired attempts once and update per-flow guards
on exact MAC acknowledgement:
    mark radio service only
on managed BE/BK aggregate build:
    settle expired attempts
    gather eligible outstanding packets and at most one forecast per flow
    subtract the remaining path time and applicable guard
    limit = tightest deadline-prefix bound
    if all voice checks allow a release extension:
        extend only within the unguarded voice ceiling and PHY bound
    return max(limit, minimum batching airtime)
```

The controller assumes immediate centralized simulator telemetry. It has no experimental validation for reporting lag, hardware deployment or a universal advantage. With K tasks, sorting costs O(K log K) in addition to scanning flow and packet records. The implementation retains packet identities for auditing. The main entry points are `MakeFrameBalanced`, `FrameDeadlineEngine::Advance`, `DecideBuild`, `FrameReleaseBridge::Evaluate` and `ApplyFrameBatchFloor`.
