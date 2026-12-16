# English Presentation — Experiment Content Guide

本文件只規劃簡報中「實驗」部分各區塊要放的內容，不固定頁碼與頁數。開場、論文介紹、演算法說明等前段由製作者自行安排（相關素材見第一節）。

- 數據來源：[experiment_report.md](experiment_report.md)，數字有更新時以報告為準。
- 圖檔：結果圖 `docs/figures/fig*.png`；英文設定示意圖 `docs/figures/slides/setup_*_en.svg`。
- 每個區塊列出：建議頁數、要放的圖、可直接貼在投影片上的英文重點、口頭報告提示。區塊順序是建議，可依前段內容調整。

---

## 一、前段素材（自行安排，不固定頁面）

前段可視需要放論文介紹、問題動機、演算法說明。以下為實驗部分會引用到的共用定義，前段至少要交代清楚，否則後面的實驗頁無法看懂：

- A-MPDU trade-off：larger aggregation → higher TCP throughput, but longer channel occupancy delays VoIP.
- 4 ms VoIP budget：end-to-end, including 1 ms wired backbone (~3 ms left for wireless).
- 6 strategies（實驗頁圖例都用這些名稱）：

| Name | Rule |
| --- | --- |
| No-Agg | Fixed `0 B` (latency lower bound) |
| Always-Agg | Fixed `65,535 B` (throughput upper bound) |
| Method #1 (paper) | Every 0.25 s: delay > 4 ms → −3,000 B, else +3,000 B |
| Method #2 (paper) | Every 0.25 s: ×0.618 / ×1.618 |
| Four-Delay (ours) | 4-sample slope forecast; holds the cap when the trend predicts a violation |
| VAAA (ours) | Per-build airtime cap on `AC_BE/AC_BK`; trims only when a VoIP packet is imminent |

- 參考論文：J. Saldana et al., IEEE Commun. Lett., 2021；模擬環境 ns-3.48。

---

## 二、Phase 1：原論文基準實驗

### [Exp A] Single-AP Time Series（建議 1–2 頁）

- Figures：`docs/figures/slides/setup_expA_en.svg`（設定）＋ `docs/figures/fig1_exp1_timeseries.png`（結果）
- Setup bullets：
  - 802.11ac, Friis (−3 dBm), QoS disabled (all traffic in `AC_BE`).
  - 1 AP, 1 TCP download STA + 1 VoIP upload STA, 1 m/s random walk, 180 s, seed 2 (first 120 s shown).
- Result bullets：
  - Always-Agg: highest throughput (23.1 Mbps) but frequent delay spikes (mean 10.7 ms).
  - Method #1 / #2 / Four-Delay: mean delay ~6.4 ms with 82–84% throughput; Method #2 has the lowest peak (25.9 ms).
  - VAAA: 4.99 ms mean (below No-Agg's 6.11 ms) while keeping 96% throughput (22.2 Mbps); occasional peaks up to 61.8 ms remain.
- Speaking note：單一 seed 只用來看時間行為，量化比較放在 Exp B 與 Phase 2。

### [Exp B] 16-AP Scaling（建議 1–2 頁）

- Figures：`docs/figures/slides/setup_expB_en.svg`（設定）＋ `docs/figures/fig2_exp2_scaling.png`（結果）
- Setup bullets：
  - 16 APs in a 4×4 grid (50 m spacing, 16 non-overlapping channels).
  - N = 4, 8, 12, 16, 20 users each for TCP and VoIP, random walk, 60 s, 3 seeds.
- Result bullets：
  - Always-Agg delay grows with N; No-Agg keeps only 47% throughput.
  - All three periodic methods keep 85–86% throughput and roughly halve the delay.
  - Method #2: lowest delay (5.12 ms); Method #1: highest throughput (211.5 Mbps); Four-Delay in between (5.98 ms / 209.9 Mbps).
- Speaking note：原論文 Method #1 / #2 在這裡表現好，要公平呈現。VAAA 在 Exp B 只有 2 seeds 補充資料，簡報不放入主圖。

---

## 三、Phase 2：四個生活化場景

### [Phase 2 Overview] Cross-Scenario Summary（建議 1 頁）

- Figure：`docs/figures/fig3_pareto.png`
- Bullets：
  - Common setup: 802.11ac 5 GHz 20 MHz, LogDistance (γ = 3.0), TcpCubic, QoS (EDCA) enabled, 5 seeds (95% CI).
  - With QoS (S1, S2a, S3): periodic methods keep near Always-Agg throughput but VoIP P95 stays at 7–9 ms; VAAA reaches 1.4–1.7 ms (≈ No-Agg) with 97–99% throughput.
  - Boundary cases: S2b (no QoS, shared FIFO → bufferbloat) and S4 (co-channel neighbor) — no method meets 4 ms.
- Speaking note：先給全貌，接下來逐一展開各場景。若時間不夠，這頁也可放在場景之後當總結。

### [S1] Living Room — Mixed Traffic（建議 2 頁：設定＋穩定度 / QoE＋消融）

- Page A Figures：`docs/figures/slides/setup_s1_en.svg` ＋ `docs/figures/fig4_s1_waveform.png`
  - 1 AP (`FqCoDel`) + 4 devices: laptop bulk TCP (both directions), phone VoIP (`AC_VO`), TV 4K chunks (4 MB every 2 s), desktop gaming UDP (unmarked, `AC_BE`).
  - Fig. 4 (0.5 s sliding window): periodic methods oscillate at 3–5 ms mean, 1.5–3.8 ms jitter; VAAA stays flat at ~1.2 ms, ~0.15 ms jitter.
- Page B Figure：`docs/figures/fig5_s1_qoe_ablation.png`
  - VoIP > 4 ms: VAAA 0.0%; Method #2 33.4%, Four-Delay 36.6%, Method #1 37.4%.
  - 4K rebuffer-free: No-Agg 0%; dynamic methods 97–100% (Method #2 100%).
  - Gaming P99 (no QoS): all aggregating methods 388–430 ms vs. No-Agg 141.5 ms → gaming needs QoS priority, not aggregation control.
  - Ablation: AP-only control → VAAA P95 6.6 ms; AP + STA control → 1.5 ms.
- Speaking note：S1 同時看多應用 QoE 與「只控 AP vs. 雙向控制」。

### [S2] Single-Device Multitasking — S2a vs. S2b（建議 2 頁：設定 / CDF 結果）

- Page A Figures：`docs/figures/slides/setup_s2_topo_en.svg` ＋ `docs/figures/slides/setup_s2_queue_en.svg`
  - 2 static STAs (±8 m), each with saturated TCP download + bidirectional VoIP; both use FIFO (1000p).
  - Only difference: VoIP marked `AC_VO` (S2a) vs. unmarked `AC_BE` (S2b).
- Page B Figure：`docs/figures/fig6_s2_cdf.png`
  - S2a: VAAA matches No-Agg (P95 1.42 ms, 0.0% > 4 ms) at 56.8 Mbps; periodic methods 57.6–57.8 Mbps (~1 Mbps higher) but 33–36% > 4 ms.
  - S2b: shrinking A-MPDU slows FIFO draining → No-Agg and periodic methods drop to ~22 Mbps, downlink P95 95.8 ms (bufferbloat).
  - S2b: VAAA keeps 57.3 Mbps and downlink P95 38.7 ms (close to Always-Agg's 34.3 ms), but 54.2% still > 4 ms.
- Speaking note：說明動態聚合必須搭配 EDCA QoS；S2b 的問題是同一佇列排隊，聚合控制無法根治。

### [S3] Office Corridor Roaming（建議 2 頁：設定 / 換手結果）

- Page A Figures：`docs/figures/slides/setup_s3_topo_en.svg` ＋ `docs/figures/slides/setup_s3_mobility_en.svg`
  - 2 APs at 0 m (Ch 36) and 50 m (Ch 149), bridged into one L2 subnet; each AP has 1 download + 1 upload background STA.
  - Roaming phone walks 5–45 m at 2 m/s for 120 s (5–6 handoffs).
- Page B Figure：`docs/figures/fig7_s3_handoff.png`
  - All methods (including No-Agg) show a 25–37 ms spike and ~5% loss right after handoff (Always-Agg 14.0% loss).
  - ~0.6 s after handoff, VAAA returns to ~1.3 ms, overlapping No-Agg (P95 1.64 / 1.73 ms, 0.5% > 4 ms).
  - Throughput: VAAA 108.7 Mbps vs. No-Agg 42.9 Mbps (2.5×); periodic methods 106.5–107.6 Mbps with 34–39% > 4 ms.
- Speaking note：用右圖吞吐量說明 VAAA 和 No-Agg 延遲相同但吞吐量差 2.5 倍。

### [S4] Co-Channel Neighbor (OBSS)（建議 1–2 頁：設定 / 結果）

- Figures：`docs/figures/slides/setup_s4_en.svg` ＋ `docs/figures/fig8_s4_obss.png`
- Setup bullets：
  - Home BSS (same as S1) shares Ch 36 with an uncontrolled neighbor BSS 20 m away (fixed 65,535 B, 2 saturated TCP downloads).
  - OBSS = overlapping BSS: two networks on the same channel compete for airtime.
- Result bullets：
  - All 6 strategies: VoIP P95 stuck at 9.9–10.9 ms — the neighbor's airtime cannot be controlled.
  - Method #1 / #2 / Four-Delay stay at the 1,600 B minimum 78–84% of the time → home TCP 0.3–0.5 Mbps; neighbor takes ~54 Mbps.
  - VAAA avoids this lock: 6.4 Mbps home TCP (12× periodic methods), still below Always-Agg's 9.8 Mbps; 45.4% > 4 ms.
- Speaking note：OBSS 是單 AP 聚合控制的共同極限，VAAA 只是避免無效退讓。

---

## 四、延伸實驗：AP-Only 與語音抖動

### [Extension Setup]（建議 1 頁）

- Figure：`docs/figures/slides/setup_extension_en.svg` ＋ 投影片上一張 3 列小表
- Bullets：
  - Two practical questions: (1) Does VAAA work with AP-only control? (2) What if voice has talk spurts and ±1 / ±3 ms send jitter?
  - 525 runs, new seeds (RngRun 6–10), all AP-only; Exp A + S1–S4, each with continuous voice and 3 talk-spurt/jitter modes.
  - Metric: miss rate = (> 4 ms) + loss.

| Variant | Arrival prediction |
| --- | --- |
| VAAA (original) | Last inter-arrival gap, remote timestamps |
| VAAA-Window | 16-sample median slope + forecast window (reference upper bound) |
| VAAA-Practical | AP-local packet timing only (no client changes) |

### [Extension Results]（建議 2 頁：抖動敏感度 / 跨場景總覽）

- Page A Figure：`docs/figures/fig9_jitter_sensitivity.png`
  - S2a: original VAAA goes from 0% to 21.4% (±1 ms) and 25.9% (±3 ms) miss rate.
  - VAAA-Window holds 3.0% / 3.3%, at ~13% throughput cost (58.9 → 51.1 Mbps).
  - VAAA-Practical: 2.1% (±1 ms), 13.8% (±3 ms) on S2a; 21.9% on S1 ±3 ms vs. Four-Delay 36.5%.
- Page B Figure：`docs/figures/fig10_extension_overview.png`
  - Exp A, S1, S2a: VAAA-Window and VAAA-Practical beat Four-Delay with or without jitter.
  - S2b and S4: all methods > 50% miss, but both variants keep ≥ 2× Four-Delay's TCP.
  - S3 (AP-only, uplink TCP uncontrolled): ±3 ms miss rates converge to 37–42%.
  - Combined VAAA-Window-Practical: best on S2a ±3 ms (2.6%) but degrades on Exp A (74.3%) and S3 (48.7%) — open issue.
- Speaking note：如實交代 VAAA-Window-Practical 的不穩定，目前跨場景最穩的落地版本是 VAAA-Practical。

---

## 五、[Conclusion & Future Work]（建議 1 頁）

- Periodic byte caps (Method #1 / #2 / Four-Delay): no driver changes; Method #2 reacts fastest (best Exp B delay), Four-Delay has the smallest oscillation (>85% less than Method #2); all limited by the 0.25 s sampling period.
- Per-build airtime control (VAAA family): near No-Agg latency (1.4–1.7 ms) with near Always-Agg throughput when QoS is available; avoids the minimum-cap lock under OBSS. Requires a MAC-layer hook. VAAA-Window handles ±3 ms jitter; VAAA-Practical shows AP-only deployment is feasible at ~10–15% throughput cost.
- Limits & future work:
  1. Unmarked traffic (S2b, gaming) needs QoS classification or AQM.
  2. Stabilize VAAA-Window-Practical on Exp A and roaming (S3).
  3. Channel-busy sensing for OBSS (S4); validate with real rate adaptation (e.g., Minstrel) and MIMO.

---

## 附錄：圖檔對照清單

確認所有結果圖都有放進簡報：

| 圖檔 | 區塊 |
| --- | --- |
| `slides/setup_expA_en.svg` | Exp A |
| `fig1_exp1_timeseries.png` | Exp A |
| `slides/setup_expB_en.svg` | Exp B |
| `fig2_exp2_scaling.png` | Exp B |
| `fig3_pareto.png` | Phase 2 Overview |
| `slides/setup_s1_en.svg` | S1 |
| `fig4_s1_waveform.png` | S1 |
| `fig5_s1_qoe_ablation.png` | S1 |
| `slides/setup_s2_topo_en.svg`, `slides/setup_s2_queue_en.svg` | S2 |
| `fig6_s2_cdf.png` | S2 |
| `slides/setup_s3_topo_en.svg`, `slides/setup_s3_mobility_en.svg` | S3 |
| `fig7_s3_handoff.png` | S3 |
| `slides/setup_s4_en.svg` | S4 |
| `fig8_s4_obss.png` | S4 |
| `slides/setup_extension_en.svg` | Extension Setup |
| `fig9_jitter_sensitivity.png` | Extension Results |
| `fig10_extension_overview.png` | Extension Results |
