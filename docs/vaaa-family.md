# How VAAA decides when to stop aggregating

[Project](../README.md) · [Experiments](extension.md) · [Results](../results/README.md)

Suppose an AP starts building a TCP aggregate at 118 ms and expects an uplink voice packet at 120 ms. A proposed transmission lasting 1.8 ms fits. If the next frame would extend it to 2.3 ms, the AP stops adding frames. A byte limit cannot express this timing directly because the same bytes can take different amounts of airtime at different transmission rates.

The [patched ns-3.48 runtime](../runtime/ns-3.48.patch) compares the proposed transmission duration with a limit each time it considers an additional MPDU. It leaves the first MPDU eligible. Reducing the limit cannot interrupt a transmission, guarantee access to a busy channel, or remove queueing delay on another device.

## Two questions, four controllers

| Controller | Observations | Estimate for the next packet |
|---|---|---|
| [VAAA](vaaa.md) | Source creation and outstanding attempts | Last creation plus the last positive gap |
| [VAAA Window](../lib/arrival-window.h) | Same ideal information | A range learned from recent source creation times |
| [VAAA Practical](../lib/local-policy.h) | Local uplink reception and downlink MAC submission | Robust timing estimate from up to nine local timestamps |
| [VAAA Window Practical](../lib/local-policy.h) | Same local information | The Window estimator applied to AP timestamps |

All four methods are part of the current contribution. The ideal versions let us study what is possible with precise past events. They have no access to future arrivals. The practical versions estimate demand from different evidence. Their timing margins and handling of outstanding work also differ, so the gap between them and the ideal versions cannot be attributed to a single missing input.

## Why a window helps with jitter

Two successive voice packets may arrive early and then late. Extrapolating the most recent gap can amplify this variation. In the spurt experiment, a nominal 20 ms source with ±3 ms packet offsets can produce successive gaps anywhere from 14 to 26 ms. The controller does not receive the generator's cadence, offsets, or talk schedule.

Both Window variants use the same [arrival history](../lib/arrival-window.h).

1. Keep at most 16 strictly increasing timestamps for each tracked flow. Estimate cadence from the median of all pairwise time slopes. Smooth the estimate during the first four observations.
2. Project each observation forward to the next packet. The median projection sets the center. The spread of the projections sets the radius, bounded by the estimated period and available slack.
3. Start protecting airtime near the early edge, with the controller's direction-specific margin. Stop using the forecast after the upper edge. A real observation replaces the previous forecast.
4. On a new observation, check for silence only if at least five prior observations are available. A gap longer than 2.5 estimated periods clears the history. Keep the cadence and anchor the next prediction to the resumed packet.

Prediction can begin after two packets. The five-observation rule affects only the silence check. Two closely spaced receptions can otherwise produce a tiny period, making every normal gap look like another pause. The tradeoff is that a genuine early pause may be missed.

## Why practical variants are necessary

The [ideal controller](../lib/vaaa.cc) can track a voice packet from creation until service, receipt or expiry. A physical AP cannot generally know that a remote station just created an uplink packet, whether it is still pending, or how long it has already waited.

The [local observer](../lib/local-vaaa.cc) timestamps small IPv4 UDP frames at the AP, groups them by addresses, ports and direction, and records whether they are marked. It accepts unmarked candidates too. A small game packet can qualify and a missing uplink packet may leave no observation at all. Packet payloads, simulator tags, sequence timestamps, remote queues and the traffic generator are outside the decision path. The simulator uses sequence and timing traces separately to score delivery.

The [local policy](../lib/local-policy.h) reacts to a recent downlink submission. For uplink it allows lead time because AP reception trails source creation. Window Practical uses a lead of one quarter of the budget, 1 ms in this study. These choices approximate missing information. Hardware feasibility remains untested.

## How to read the comparisons

- **VAAA vs VAAA Window** asks how the timing estimate changes with jitter when the source events are observable.
- **VAAA Practical vs VAAA Window Practical** asks whether the window helps with local observations. Both practical predictors use robust timing statistics.
- **Ideal vs Practical** shows the effect of moving from source events to the AP's observations and adapting the policy to those limits. Use the same scenario, profile, RngRun and release.
- **Four-Delay** is our previously presented method. It uses four interval measurements of the maximum across mean received voice-flow delays to guide the byte limit. In this simulation it receives end-to-end delay statistics that a deployment would need to obtain via feedback.

The [results guide](../results/README.md) separates the five-method experiment from the later refinement. The [driver](../cc/wifi-realistic-scenarios.cc) configures the [spurt generator](../cc/spurt-source.h) independently of the predictors.
