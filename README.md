# VAAA for Wi-Fi frame aggregation

[繁體中文](README.zh-TW.md) · [Algorithms](docs/vaaa-family.md) · [Results](results/README.md) · [Experiments](docs/extension.md) · [Repository guide](docs/README.md)

**How much TCP data can an access point send before the next voice packet needs the channel?** Voice Arrival-Aware Aggregation (VAAA) estimates that time while building a Wi-Fi A-MPDU. If adding another frame would overrun the available airtime, the sender stops growing the aggregate.

## Our contribution

Two questions organize the four methods. **Window** addresses jitter in packet timing. **Practical** addresses what an access point can actually observe. They can be combined.

| Information available | Predict a point in time | Predict a window for jitter |
|---|---|---|
| Simulator knows source creation and pending attempts | **VAAA** · `vaaa` | **VAAA Window** · `vaaa-window` |
| AP sees local arrivals and receptions | **VAAA Practical** · `vaaa-practical` | **VAAA Window Practical** · `vaaa-window-practical` |

The ideal-information methods know when a remote packet was created. Even they have to predict the next arrival. A real AP may first observe an uplink packet after it has waited for channel access. The practical methods use those delayed observations and local downlink events. They make no claim of perfect traffic classification or hardware validation.

[How the four controllers work](docs/vaaa-family.md) · [Ideal controller](lib/vaaa.cc) · [AP observation](lib/local-vaaa.cc) · [Local policy](lib/local-policy.h) · [Window estimator](lib/arrival-window.h)

## What the experiments show

The core study measures voice packets that arrive after **4 ms** or go missing, alongside TCP throughput. Each setting uses RngRun 6–10. The table uses the original five-method release `c10c8b657524` before the silence refinement. It shows S2a, where voice has priority and individual packet times vary by up to ±3 ms within talk spurts.

| Method | Deadline misses ↓ | TCP Mbps ↑ |
|---|---:|---:|
| VAAA | 25.86% | 58.89 |
| VAAA Window | 3.27% | 51.08 |
| VAAA Practical | 13.78% | 52.11 |
| VAAA Window Practical | 2.64% | 48.87 |
| Four-Delay | 34.80% | 58.73 |

With jitter, Window reduced misses from 25.86% to 3.27% with ideal information and from 13.78% to 2.64% with local observations. Both gains cost TCP throughput. The later silence refinement left all S2a Window Practical outcomes unchanged. Without voice priority in S2b, it missed 54.67% of deadlines at the same jitter setting. [See all 21 settings, including failures and tradeoffs](results/README.md).

### Experiment B · Network load

[All 75 focused cases](results/refined-20545bf132e6/B-focused/README.md) are complete. Window Practical had the lowest mean 4 ms miss rate at each of the five loads. At B20 it missed 33.27% of deadlines at 298.75 Mbps, compared with 36.13% at 330.12 Mbps for Practical and 36.03% at 263.36 Mbps for Four-Delay.

## Start here

- **Understand the methods** with the [timing example and information boundaries](docs/vaaa-family.md).
- **Compare all four VAAA variants** in the [original five-method core](results/core-c10c8b657524/summary.csv). The [refined comparison](results/refined-20545bf132e6/summary.csv) covers Window Practical and two controls. Only Window Practical was rerun for that core comparison after the silence change.
- **Preview the focused load study** from the ns-3.48 root with `python3 scratch/wifi-sweet-spot/tools/extension.py 1 --scope B-focused`. This prints 15 cases for member 1. [Setup and collection](docs/extension.md) cover the patched runtime and all five members.

## Earlier work

<a id="paired"></a>

**Four-Delay** is our previously presented method. It uses four recent delay measurements to adjust a byte limit. We retain it as the comparison with our current airtime approach. [Four-Delay study](docs/DELAY_HISTORY_STUDY.md) · [Presentation history](docs/research-progression.md)

<a id="paper"></a>
<a id="standalone"></a>

**Paper reproduction** established the starting point with no aggregation, maximum aggregation, M1 and M2. [Reproduction commands and figures](docs/reproduction/README.md) · [Original source archive](legacy/README.md)

Please cite J. Saldana, O. Topal, J. Ruiz-Mas and J. Fernández-Navajas, [Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs](https://doi.org/10.1109/LCOMM.2020.3044231), IEEE Communications Letters, 2021. [Author manuscript](docs/reproduction/LCOMM3044231_authors_version.pdf)
