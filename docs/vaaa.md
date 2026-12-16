# VAAA

This page details the original ideal-information controller. See the [four VAAA variants](vaaa-family.md) for jitter and local observations, and the [results](../results/README.md) for the full-duration comparison.

VAAA limits how long an A-MPDU can occupy the channel before the next voice packet needs it. For example, if an uplink packet is expected in 1.8 ms, a competing aggregate may grow while its proposed PPDU fits within 1.8 ms. If the voice packet is already waiting, the sender may still transmit the first MPDU. Once voice is served, a longer aggregate can fit again.

Select `--algo=vaaa` in either simulator. Follow the [AP-only study](extension.md) for the patched runtime, experiment matrix and collection instructions. The batch fixes the end-to-end budget at 4 ms. There is no step size, gain, recovery timer or learned model.

## Running VAAA

For a team assignment use the [English](extension.md) or [Traditional Chinese](extension-zh.md) guide. The five-method core selects each controller explicitly. For a single smoke test on the same patched build run `bash scratch/wifi-sweet-spot/run.sh` from the ns-3 root. Standalone simulator defaults remain compatible with historical experiments. The study always supplies the method and M2 factors explicitly.

## Decision rule

Each flow keeps the last creation time, the last positive interarrival gap, current association, observed transmit TID and outstanding voice attempts. The simulator observes source creation directly. A deployment would need equivalent signals across devices.

1. On voice creation, update the gap and remember the attempt. Expire stale entries at the next creation. Check deadlines at every decision, even if the source stops.
2. Remove a matching attempt on application receipt or a transmitting MAC acknowledgment for the current route. The latter releases airtime protection. Only application receipt counts toward delivery metrics. Native UDP uses a creation ordinal because a failed socket send can reuse its wire sequence.
3. When the STA changes AP, discard outstanding attempts and the observed TID. Keep the source cadence because the application continues through roaming.
4. At each managed best-effort or background build, consider voice flows on the same AP. Skip a flow if this sender and TID have been seen carrying it since association. A shorter aggregate there could delay voice queued behind other packets. This exemption covers the whole sender/TID, even across peers.
5. Protect outstanding attempts and at most one predicted creation per flow. A past prediction cannot keep blocking aggregation. Bursty traffic can still defeat this single-gap estimate.

~~~text
limit = infinity
for each eligible voice flow:
    slack = budget - wired_path
    if slack <= 0: continue
    candidates = pending creation times
    if gap > 0 and last + gap >= now:
        include last + gap in candidates
    for t in candidates:
        ready = t + (wired_path if downlink else 0)
        if now < ready + slack:
            limit = min(limit, max(0, ready - now))
return limit
~~~

The wired path precedes wireless service on downlink and follows it on uplink. The configured path estimates are 1 ms in S1, S2 and S4, and 1.01312 ms in A, B and S3. A packet past its wireless deadline can no longer meet the target. Continuing to protect it would cost bulk throughput.

The [implementation](../lib/vaaa.cc) registers TIDs 0–3 on controlled APs and optionally bulk STAs. The normal byte cap remains at maximum. The [runtime](../runtime/ns-3.48.patch) checks the proposed PPDU duration as each additional MPDU is considered. Infinity leaves normal aggregation intact. Zero prevents additions. Neither setting changes the first MPDU or A-MSDU policy. Contention, retries, control exchanges and other APs can still cause deadline misses. Game traffic remains a measured outcome.

The per-run `_vaaa.json` records build calls, finite limits, voice creations, matched acknowledgments and errors. A finite limit can exceed the proposed duration, so limited_builds does not measure actual truncations.

## Development checks

Single-run checks on patched ns-3.48, 4 ms budget. These are development data and are excluded from the formal study.

A and B used RngRun 12. Each cell gives total TCP application Mbps and the percentage of late or missing voice creations with deadlines before stop. Comparator values come from the earlier matched pilot.

| Case | VAAA | Four-delay | Retired Frame balanced |
|---|---:|---:|---:|
| A, 8 s | 31.077 / 8.75% | 30.486 / 58.25% | 30.475 / 8.50% |
| B, N=4, 10 s | 140.149 / 18.80% | 138.666 / 18.70% | 140.146 / 10.40% |

In B, one flow contributed 354 of 376 misses. Extending protection to the next interval gave 18.95% misses. Limiting competing airtime to the wireless budget after a miss reduced missing packets from 74 to 26 but left 18.75% late or missing and reduced TCP to 139.328 Mbps. Neither change was adopted. A delivery-focused objective could favor the second variant.

S1–S4 used RngRun 31 and 4 s warmup, 16 s total except S3 at 26 s. Delay statistics cover received voice packets only.

| Case | TCP Mbps | Above 4 ms | Loss | P95 ms |
|---|---:|---:|---:|---:|
| S1 | 41.0498 | 0% | 0% | 1.5351 |
| S2a | 56.0003 | 0% | 0% | 1.4181 |
| S2b | 57.5277 | 53.5551% | 0% | 36.3360 |
| S3 | 109.8430 | 0.1903% | 4.4980% | 1.6931 |
| S4 | 4.5316 | 45.9235% | 0% | 11.0564 |

S3 exercised one handoff. The formal run requires at least five. S2b differed slightly from the research prototype (57.2021 Mbps, 53.6606% above 4 ms). Use these standalone results for future checks. No significance or universal improvement follows from a single run. See the [historical archive](frame-results.md) for earlier controller work.
