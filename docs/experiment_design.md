# 原始實驗設計與對照方法

本頁保留早期設計。目前四種 VAAA 的研究方法與分工請見[研究導覽](../README.zh-TW.md)及[實驗指南](extension-zh.md)。

本實驗分為兩階段：**階段一**重現原論文實驗 A、B 作為基準對照；**階段二**以四種生活化 Wi-Fi 場景檢驗動態 A-MPDU 演算法在異質流量、單裝置多工、換手與同頻干擾下的泛用性。

---

## 五人正式批次

[演算法、公式及設計理由](vaaa.md) · [五人執行與彙整指令](vaaa-study.md) · [VAAA 短測](vaaa.md#development-checks)

本批次統一使用已套用本專案修補的 ns-3.48 optimized。每人負責一個 RngRun（1–5），在同一台機器完成全部方法與場景，每人 143 次，共 715 次。執行前請先閱讀[中文版操作指南](TEAM_GUIDE.md)。語音預算固定為 4 ms。

| 實驗 | 設計 | 次數 |
|---|---|---:|
| A | 1 AP，180 s，另以第 2 次的前 120 s 對照原圖 | 40 |
| B | 16 AP，60 s，原始 N = 2、4、6、8、10、12、14、16、18、20，另列 N = 40 壓力測試。全網各 N 條 TCP 下載及 N 條語音上傳 | 440 |
| S1 | 45 s，保留原 40 次，另加 3 組方法各 5 次 AP+STA 及 5 次 AP-only | 70 |
| S2a、S2b | 各 45 s，保留各 25 次，另各加 15 次。兩者均用 FIFO，僅語音優先權不同 | 80 |
| S3 | 120 s，保留 four-delay 不重置對照，至少 5 次換手 | 45 |
| S4 | 45 s，同頻鄰居不受控制 | 40 |

原有 noagg、always、m1、m2（1.618、0.618）、four-delay 外，再納入 m1-orig、m2（2.0、0.618）及 vaaa。S1–S4 暖機 5 s。沿用原始應用與統計，另外分列 A/B 封包逾時或未收到比例。VAAA 逐次限制傳輸時間，位元組上限震盪指標不適用。比較採同 RngRun 配對差與 95% 信賴區間。先前短測與正式結果分開呈現。

## 研究問題與對照

主要比較 VAAA 與 Four-Delay 在相同 RngRun 下的 TCP 吞吐量及語音延遲。VAAA 只估計下一次語音封包抵達時間，並保護尚可趕上期限的封包。S1 的遊戲與影片流量用來觀察其他應用受到的影響。

| 方法 | 控制規則 |
|---|---|
| VAAA | 在每次組建 A-MPDU 時，依語音封包的等待狀態與預測抵達時間限制競爭傳輸的 PPDU 時長。 |
| Four-Delay | 依近期延遲與趨勢調節聚合上限，作為主要對照。 |
| noagg / always | 關閉聚合或維持最大聚合，提供兩種固定設定。 |
| m1 / m1-orig | 延遲 ≤ 4 ms 時增加 3,000 B。超過時分別減少 3,000 B 與 30,000 B。 |
| m2 / m2-double | 延遲 < 4 ms 時分別乘 1.618 與 2.0。達到或超過時均乘 0.618。 |

A、B 統計截止前已到期的語音封包，逾時與未收到都計入未達標率。S1–S4 的 4 ms 超時比例只統計收到的語音封包，另列遺失率、P95 延遲及 TCP 吞吐量。S4 同時報告鄰居吞吐量。每個 B 負載分開分析，N = 40 列為額外壓力測試。每項指標列出五組配對差、平均差與 95% 信賴區間。每台機器對應單一 RngRun，無法分離機器與種子效應。

## 實驗環境與控制變因（階段二）

| 類別 | 參數 | 固定設定 |
| --- | --- | --- |
| **模擬器** | ns-3 版本與模式 | 修補版 ns-3.48，`optimized` profile |
| **無線標準** | 標準與頻段 | IEEE 802.11ac, 5 GHz, 20 MHz, 1 SS |
| **PHY / 傳播** | 模型與參數 | `SpectrumWifiPhy` + `MultiModelSpectrumChannel`；`LogDistancePropagationLossModel`（$\gamma=3.0$）+ `ConstantSpeedPropagationDelayModel` |
| **發射功率** | `TxPowerStart/End` | 一般場景 `16 dBm`；`s3` 漫遊校準為 `8.5 dBm`（`RxSensitivity = -84 dBm`） |
| **速率控制** | Station Manager | `IdealWifiManager` |
| **MAC 佇列** | QoS / `WifiMacQueue` | `QosSupported = true`；`MaxSize = 500p`、`MaxDelay = 500ms` |
| **Queue Disc** | Traffic Control | `s1`、`s3`、`s4`：預設 `MqQueueDisc (FqCoDel)`；`s2a` 與 `s2b`：皆用 `FifoQueueDisc (1000p)`（確保兩者僅差 ToS 單一變因） |
| **控制器** | 決策時機 | VAAA 在每次聚合時限制 AC_BE 與 AC_BK 的傳輸時間。M1、M2 與 Four-Delay 每 0.25 秒更新位元組上限。 |
| **傳輸 / 骨幹** | TCP 與有線鏈路 | `TcpCubic`（MSS = 1448 B）；AP ↔ Server P2P `1 Gbps` / `1 ms`；UDP CBR 各流加 `0–20 ms` 隨機起始偏移 |
| **模擬時長** | 暖機與統計區間 | `s1`、`s2a`、`s2b`、`s4`：總長 `45 s`（統計 `5–45 s`）；`s3`：總長 `120 s`（統計 `5–120 s`） |
| **重複次數** | 隨機種子 | 每組 5 seeds（`RngRun = 1..5`），95% CI 採 Student-$t$ 分佈（$t_{0.975,4} \approx 2.776$） |

---


## 生活化四場景規格

### 場景 1（`s1`）：居家／宿舍客廳 — 多裝置異質混合流量
- **拓樸**：1 AP `(0, 0, 1.5)`，4 台靜態 STA 分佈於半徑 6–9 m。
- **流量**：筆電（雙向滿載 TCP，`AC_BE`）、手機（雙向 VoIP 160 B / 20 ms，`AC_VO`）、電視（4K Chunk TCP，每 2 s 拉 4 MB，`AC_BE`）、桌機（雙向遊戲 UDP 80 B / 16 ms，`AC_BE`）。
- **驗證重點**：突發 4K 流量下的控制器震盪度、多應用 QoE 權衡，以及單／雙向控制消融。

### 場景 2（`s2a` / `s2b`）：單一裝置多工 — 邊下載邊通話
- **拓樸**：1 AP `(0, 0, 1.5)`，2 台靜態 STA 位於 `(±8, 0, 1.0)`。
- **流量**：每台 STA 同時跑下行滿載 TCP（`AC_BE`）與雙向 VoIP（160 B / 20 ms）。
  - **`s2a`**：VoIP 設 `AC_VO` + `FifoQueueDisc`（與 `s2b` 嚴格僅差 ToS 單一變因，驗證 EDCA 佇列隔離效果）。
  - **`s2b`**：VoIP 設 `AC_BE` + `FifoQueueDisc`（貼近原論文無優先權前提，驗證無 QoS 同佇列下的 Bufferbloat 邊界）。

### 場景 3（`s3`）：辦公室／走廊漫遊 — 雙 AP 換手
- **拓樸**：2 AP 位於 `(0, 0, 2.5)`（Ch 36）與 `(50, 0, 2.5)`（Ch 149），L2 Bridge 同子網漫遊。
- **流量**：每台 AP 下各有 1 台 TCP 下載 + 1 台 TCP 上傳靜態背景裝置；1 台雙向 VoIP 手機以 `2.0 m/s` 在 $x \in [5, 45]\text{ m}$ 折返移動（120 s 內穩定觸發 6 次換手）。
- **驗證重點**：換手瞬間的延遲尖峰、恢復時間，以及Four-Delay 的換手重置消融。

### 場景 4（`s4`）：公寓鄰居干擾 — 同頻 OBSS 競爭
- **拓樸**：自家 AP #1 `(0, 0, 1.5)`（SSID `home-ap`）與鄰居 AP #2 `(20, 0, 1.5)`（SSID `neighbor-ap`），共用頻道 Ch 36。
- **流量**：AP #1 跑 `s1` 混合流量並受演算法控制；AP #2 **不受控**（固定 `65535 B`），底下 2 台 STA 跑滿載下行 TCP。
- **驗證重點**：延遲來自外部鄰居搶通道時，檢驗演算法是否陷入無效降載。

## 先前實驗

[完整原始實驗設計](archive/experiment_design.md)包含先前的控制變因、消融對照、指標定義與圖表規劃。另見[歷史實驗索引](history.md)。
