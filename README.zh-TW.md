# VAAA 無線網路訊框聚合研究

[English](README.md) · [演算法](docs/vaaa-family.md) · [實驗結果](results/README.md) · [五人分工](docs/extension-zh.md) · [專案導覽](docs/README.md)

**下一個語音封包需要使用通道之前，AP 還能傳多少 TCP 資料？** 我們提出的 VAAA（Voice Arrival-Aware Aggregation）在組建 A-MPDU 時估算剩餘的可用時間。如果再加入一個訊框會超出這段時間，就停止增加聚合量。

## 本次研究的四種方法

**Window** 處理語音封包到達時間的抖動。**Practical** 處理真實 AP 無法確知遠端封包狀態的問題。這兩項設計可以搭配使用。

| 可取得的資訊 | 預測單一時間點 | 預測到達時間窗，因應抖動 |
|---|---|---|
| 模擬器知道來源端的產生時間與待處理封包 | **VAAA** · `vaaa` | **VAAA Window** · `vaaa-window` |
| AP 僅使用本地觀測 | **VAAA Practical** · `vaaa-practical` | **VAAA Window Practical** · `vaaa-window-practical` |

即使取得理想資訊，下一個封包何時產生仍需要預測。實際 AP 收到上行封包時，封包可能已在遠端等待一段時間。Practical 系列用上行接收和下行送入本地 MAC 的時間來估計。小型 UDP 封包也可能是遊戲流量。目前結果來自 ns-3 模擬，尚未在真實設備上驗證。

[理想資訊版本](lib/vaaa.cc) · [AP 觀測](lib/local-vaaa.cc) · [本地決策](lib/local-policy.h) · [時間窗估計](lib/arrival-window.h)

## 如何閱讀結果

語音封包延遲超過 **4 ms** 或觀測結束時仍未收到，都算未達標。每組使用 RngRun 6–10。下表來自修正靜音判斷前的五方法實驗 `c10c8b657524`。以 S2a 為例，語音具有優先權，說話期間每個封包的發送時間可偏移 ±3 ms。

| 方法 | 未達標率 ↓ | TCP 吞吐量 Mbps ↑ |
|---|---:|---:|
| VAAA | 25.86% | 58.89 |
| VAAA Window | 3.27% | 51.08 |
| VAAA Practical | 13.78% | 52.11 |
| VAAA Window Practical | 2.64% | 48.87 |
| Four-Delay | 34.80% | 58.73 |

使用時間窗後，理想資訊下的未達標率從 25.86% 降至 3.27%，本地觀測下則從 13.78% 降至 2.64%，兩者都犧牲部分 TCP 吞吐量。後續的靜音判斷修正沒有改變 S2a 的 Window Practical 結果。在沒有語音優先權的 S2b，同樣抖動下未達標率為 54.67%。[完整 21 組比較](results/README.md)

- [原始核心實驗](results/core-c10c8b657524/summary.csv) 包含四種 VAAA 和 Four-Delay。[修正後比較](results/refined-20545bf132e6/summary.csv) 使用新版 Window Practical 搭配兩組既有對照。[最新五方法比較](results/five-method/README.md)已納入兩種修正後的 Window，涵蓋 525 筆核心實驗與 125 筆 B 實驗。
- [精簡版 B 的 75 筆實驗](results/refined-20545bf132e6/B-focused/README.md)已完成。五種負載下，Window Practical 的平均語音未達標率均最低。B20 的未達標率為 33.27%，TCP 吞吐量為 298.75 Mbps，低於 Practical 的 330.12 Mbps，高於 Four-Delay 的 263.36 Mbps。
- 在 ns-3.48 根目錄執行 `python3 scratch/wifi-sweet-spot/tools/extension.py 1 --scope B-focused` 可預覽第 1 位組員的 15 個案例。[執行與彙整指南](docs/extension-zh.md)

## 先前的工作

<a id="paired"></a>

**Four-Delay** 是我們先前報告過的方法。它使用最近四次延遲觀測來調整聚合位元組上限，本次作為對照。[Four-Delay 實驗](docs/DELAY_HISTORY_STUDY.md) · [研究歷程與簡報](docs/research-progression.md#zh)

<a id="paper"></a>
<a id="standalone"></a>

**原論文重現** 涵蓋不聚合、最大聚合、M1 和 M2。[重現指令與圖表](docs/reproduction/README.zh-TW.md) · [重現報告](docs/reproduce_report.md) · [舊版程式](legacy/README.md)

使用原始研究時請引用 Saldana 等人發表於 IEEE Communications Letters 的 [Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs](https://doi.org/10.1109/LCOMM.2020.3044231)（2021）。[作者手稿](docs/reproduction/LCOMM3044231_authors_version.pdf)
