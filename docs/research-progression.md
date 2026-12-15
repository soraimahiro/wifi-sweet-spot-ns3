# From paper reproduction to Four-Delay and VAAA

[Original batch results and the next VAAA experiments](extension-results.md) · [New AP-only study](extension.md)

[中文簡報講稿](#zh) · [Experiment records](history.md) · [VAAA implementation](vaaa.md)

**Opening question.** A Wi-Fi sender can put more frames into one transmission to carry more TCP data. What happens to a voice packet that arrives just after that transmission starts?

We investigated the question in three stages. Each stage changed what we knew about the problem and what we chose to control. The tables below describe separate experiments. Compare methods within each table.

## 1. Reproducing the paper established the trade-off

We ported the original experiments and studied a single AP in Experiment A and a 16-AP network in Experiment B. For A, the reproduction report analyzes the first 120 seconds of 180-second simulations across 30 runs per setting. The published values describe a single trajectory.

| Experiment A | Published TCP (Mbps) | Reproduced mean TCP (Mbps) | Reproduced mean UDP delay (ms) |
|---|---:|---:|---:|
| No aggregation | 16.6 | 15.9 | 5.69 |
| Maximum aggregation | 34.5 | 33.0 | 14.78 |
| Linear Method 1 (M1) | 31.3 | 22.1 | 5.85 |

Maximum aggregation more than doubled throughput relative to disabling aggregation, but mean UDP delay rose by 9.09 ms. M1 brought delay close to the no-aggregation value. Its reproduced throughput fell 9.2 Mbps short of the paper's reported value. We reproduced the trade-off and documented the discrepancy. The simulator version, trajectory sampling and differences between the paper and released scripts limit direct numerical comparisons.

**Transition to Four-Delay.** Could a controller recognize that delay is rising and avoid increasing aggregation just before the budget is exceeded?

[Original paper](https://doi.org/10.1109/LCOMM.2020.3044231) · [Reproduction report, sections 3 and 4](reproduce_report.md) · [Original experiment and figure mapping](PAPER_TESTS.md)

## 2. Four-Delay tested whether recent history was enough

Our first modification retained M1's byte ceiling and step size. Four-Delay estimates a linear trend from four recent delay samples. When delay remains below the budget but a rising trend predicts a violation, it holds the current ceiling. An observed violation still triggers a decrease. A flat or falling trend below budget generally leaves the same decision as M1 after warm-up.

| Original team study | M1 late (%) | Four-Delay late (%) | M1 TCP (Mbps) | Four-Delay TCP (Mbps) |
|---|---:|---:|---:|---:|
| S1, mixed traffic | 37.353 | 36.553 | 40.125 | 40.350 |
| S2a, voice priority | 35.652 | 34.750 | 57.825 | 57.616 |
| S2b, shared best effort | 50.691 | 50.691 | 22.883 | 22.883 |

These are five-run means from the earlier primary configurations. Late means received voice packets above 4 ms. The differences were modest. In S1, Four-Delay reduced the late rate by 0.800 percentage points. In S2b, both measures matched at the reported precision. This is useful evidence about the limits of adding a trend check to a periodic controller. It does not prove that all delay-based methods behave alike.

**Transition to VAAA.** Even a correct delay forecast cannot interrupt a transmission already in progress. Could we use the next expected voice arrival to decide how long the competing transmission should last?

[Four-Delay study and paired runs](DELAY_HISTORY_STUDY.md) · [Archived results, including Experiment B, roaming and interference](previous-team-results.md) · [Controller code](../lib/ampdu-controller.cc)

## 3. VAAA changes the timing and unit of control

VAAA uses the last positive gap between voice packet creations to forecast one arrival. It also tracks unserved attempts. Each time an eligible sender builds a competing aggregate, it limits additional frames according to the earliest relevant wireless readiness time. Frame Balanced was explored during development. Its [pilot results](frame-results.md) remain available alongside the [simpler VAAA decision rule](vaaa.md).

**Demonstration.** Mark observed uplink creations at 80 and 100 ms. Forecast 120 ms. At 118 ms, a 1.8 ms aggregate fits. Adding another frame that brings it to 2.3 ms would cross the predicted arrival, so VAAA rejects that addition. When voice is waiting, the first MPDU remains eligible. With a 4 ms budget and 1 ms of modeled wired delay after wireless service, protection for this attempt expires at 123 ms unless receipt or acknowledgment releases it earlier.

| Matched short pilot | Four-Delay misses | VAAA misses | Four-Delay TCP (Mbps) | VAAA TCP (Mbps) |
|---|---:|---:|---:|---:|
| A, 1 AP, 8 s | 58.25% | 8.75% | 30.486 | 31.077 |
| B, 16 APs, N = 4, 10 s | 18.70% | 18.80% | 138.666 | 140.149 |

Both pilots used RngRun 12. Misses include late and missing voice packets with deadlines before the stop time. This differs from the received-packet measure in the earlier S1/S2 table. The short A pilot also differs from the 30-run reproduction in duration and throughput measurement.

In A, VAAA reduced deadline misses by **49.50 percentage points** while TCP throughput increased by **0.591 Mbps**. In B, VAAA missed two more packets out of 2,000. A single flow accounted for 354 of its 376 misses. This motivates looking at per-flow results and the conditions under which airtime control helps.

[Matched pilot records](vaaa.md#development-checks) · [Five-member validation plan](vaaa-study.md)

## Closing the presentation

“Our first step established the cost of long aggregates. Four-Delay showed how far we could get by adding a trend check to the existing controller. VAAA lets us act before a predicted arrival, while there is still time to shorten a competing transmission. The single-AP pilot showed a substantial improvement. The multi-AP result tells us where we still need evidence.”

For the final benchmark, present paired differences by load and scenario, uncertainty intervals, throughput and loss. Keep the 715 planned cases distinct from completed pilot runs. Use “statistically significant” only when a stated analysis supports that claim for the specific comparison. Retain original data, scripts and earlier findings separately when adding new results.

<a id="zh"></a>

## 中文簡報講稿

我們的研究分成三個階段。第一階段先重現原論文，確認增加聚合量能提高 TCP 吞吐量，但也會讓語音封包等得更久。我們也記錄了重現結果與論文的差距，例如 M1 的平均吞吐量是 22.1 Mbps，低於論文報告的 31.3 Mbps。

第二階段，我們提出 Four-Delay，利用最近四筆延遲判斷是否應暫停增加聚合量。在 S1 的五次實驗中，語音超時比例從 37.353% 降到 36.553%，改善了 0.80 個百分點。這讓我們開始思考，能不能在下一個語音封包抵達前，就先控制正在組建的傳輸會佔用多久的通道？

第三階段，我們提出 VAAA。它預測語音封包何時需要無線通道，並在每次組建 A-MPDU 時決定還能加入多少資料。在單一 AP 的短測中，語音未達標率從 58.25% 降到 8.75%，同時維持約 31 Mbps 的 TCP 吞吐量。但在 16 個 AP、N = 4 的短測中，兩種方法的未達標率都接近 19%。因此，我們觀察到特定情境下的大幅改善，仍要透過多次配對實驗確認效果是否穩定。
