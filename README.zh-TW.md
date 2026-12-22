# Wi-Fi Frame Aggregation: Balancing Throughput and Latency

**A Voice-Aware Aggregation Algorithm for A-MPDU Control**

> 2026 NTNU CSC0056 - Data Communication 期末專題

[English](README.md) · [演算法規格（英文）](docs/algorithm.md) · [實驗設定與結果（英文）](docs/experiment.md) · [實驗數據集（英文）](results/README.md)

本專案 fork 自並延伸 J. Saldana 等人發表於 IEEE Communications Letters（2021）的論文 *"Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs"* 之 ns-3 模擬程式（[DOI](https://doi.org/10.1109/LCOMM.2020.3044231) · [作者手稿](LCOMM3044231_authors_version.pdf)）。原作者的單檔程式完整保留於 [legacy/](legacy/README.md)；我們將其重構為模組化 C++ 架構（`lib/`、`cc/`）以支援 ns-3.48，並新增生活化多應用場景與兩套自研控制器（`Four-Delay` 與 `VAAA` 家族）。

## 核心文件導覽

| 文件 | 說明 |
| --- | --- |
| [docs/algorithm.md](docs/algorithm.md) | 全部演算法說明：`No-Agg`、`Always-Agg`、原論文 Method #1–#4、`Four-Delay`，以及 `VAAA` 四種變體與 MAC 層空中時間 patch 細節 |
| [docs/experiment.md](docs/experiment.md) | 完整實驗設定、統計口徑與結果（階段一實驗 A/B、階段二 S1–S4、階段三只控 AP 抖動與精簡版實驗 B），含 Fig. 1–10 |
| [results/README.md](results/README.md) | 驗證過的 CSV 實驗數據集、版本釋出紀錄（`c10c8b657524` 與 `20545bf132e6`）與指標定義 |

## 實驗總覽

Wi-Fi A-MPDU 訊框聚合把多個小封包打包一次傳送，可大幅提升大檔下載（TCP）吞吐量，但過長的聚合封包會卡住即時語音（VoIP），使其超過 4 ms 延遲預算。本專題分三個階段系統性評估這項取捨：

1. **階段一：原論文基準重現（`cc/sweet-spot-paper.cc`）**：重現論文的單 AP 時間序列（實驗 A，180 秒）與 16 AP 多人擴展性（實驗 B，$N = 4..20$），在統一環境下對照 `No-Agg`、`Always-Agg`、`Method #1`、`Method #2`、`Four-Delay` 與 `VAAA`。
2. **階段二：生活化 Wi-Fi 場景（`cc/wifi-realistic-scenarios.cc`）**：於套用 `runtime/ns-3.48.patch` 的 ns-3.48 測試五種日常情境（`RngRun = 1–5`）：
   - `s1`（居家客廳）：雙向滿載 TCP、語音（`AC_VO`）、4K 串流與無 QoS 遊戲混合負載，並比較只控 AP 與雙向控制消融。
   - `s2a` / `s2b`（單裝置多工）：嚴格隔離 Wi-Fi EDCA QoS（`AC_VO` 優先權 vs. 無 QoS 共用 `FIFO` 觸發 Bufferbloat）。
   - `s3`（辦公室走廊漫遊）：雙 AP 非重疊頻道（Ch 36 / Ch 149）經 L2 Bridge 漫遊換手。
   - `s4`（公寓鄰居同頻 OBSS）：鄰居不受控 AP 共用 Ch 36 搶佔通道。
3. **階段三：實務部署延伸（`tools/extension.py`、`tools/five_methods.py`）**：在嚴格 **只控 AP（`controlStas=0`）** 條件下完成五種方法共 650 筆對照（525 筆核心 + 125 筆 16-AP 實驗 B `B4`–`B20`），涵蓋含說話／靜音停頓與 ±0/±1/±3 ms 抖動的語音模型（`RngRun = 6–10`）與五次觀測靜音防誤判修正（`20545bf132e6`）。

## 核心結論摘要

- **週期性位元組上限控制器（`Method #1`、`Method #2`、`Four-Delay`）**：不需修改 ns-3 核心。在階段一實驗 B 中可保留 85%–86% 滿載吞吐並將語音延遲砍半；`Four-Delay` 的 A-MPDU 震盪度比 `Method #2` 降低 85% 以上，但所有 0.25 秒週期性演算法在 `s1`、`s2a`、`s3` 的語音 P95 仍落在 7–9 ms，且在鄰居干擾（`s4`）下容易鎖死在 `1,600 B`。
- **逐包空中時間截斷（`VAAA` 家族）**：透過 `runtime/ns-3.48.patch` 在每次組裝 `AC_BE`/`AC_BK` A-MPDU 時直接限制空中時間（奈秒）。在具 QoS 的雙向控制場景（`s1`、`s2a`、`s3`）可將語音 P95 壓至 1.4–1.7 ms（0%–0.5% 超時）並維持 97%–99% 吞吐量，在 `s2b` 與 `s4` 亦避開吞吐崩盤。
- **只控 AP 與語音抖動韌性**：僅靠單次間隔預測的原版 `VAAA` 在 ±3 ms 語音抖動下會明顯退化（`s2a` 未達標率升至 25.86%）。結合 AP 本機被動感測、16 筆到達時間窗與五次觀測靜音保護的 `VAAA-Window-Practical`（修正版 `20545bf132e6`）在 `s1`（13.6%–15.3%）、`s2a` ±3 ms（2.64%）、實驗 A（23.30%）及全部五種 `B-focused` 負載（10.94%–33.27%）均達成最低 4 ms 未達標率，相較 `VAAA-Practical` 犧牲部分 TCP 吞吐量，同時在吞吐量與未達標率上皆穩定優於 `Four-Delay`。
- **適用邊界**：無 QoS 的單一 FIFO 佇列（`s2b`）與強同頻鄰居干擾（`s4`）屬單一 AP 聚合控制的物理極限，無法單靠調整聚合達成 4 ms 語音目標。

## 程式執行與重現說明

以下所有 ns-3 指令皆從 **ns-3 根目錄** 執行（假設本專案位於 `scratch/wifi-sweet-spot/`）。模擬器原始輸出會寫入 `out/wifi-sweet-spot/`（不進 Git）；報告與圖表所用的精簡驗證數據則整理存放在 `results/`。

### 1. 環境需求與 MAC Patch 編譯

- **系統需求**：[ns-3.48](https://www.nsnam.org/)、`bash`（執行 `sh/` 批次腳本與 `run.sh`）與 `Python 3`（`tools/` 執行器僅需標準函式庫；`plot.py` 繪圖需 `matplotlib`、`numpy`、`pandas`）。
- 週期性演算法（`noagg`、`always`、`m1`、`m1-orig`、`m2`、`four-delay`）可直接於原版 ns-3.48 編譯執行。
- `VAAA` 家族（`vaaa`、`vaaa-window`、`vaaa-practical`、`vaaa-window-practical`）須先於 ns-3.48 套用 [runtime/ns-3.48.patch](runtime/ns-3.48.patch) 以啟用 MAC 層逐包空中時間回呼：

```bash
# 於 ns-3.48 根目錄執行（跑 VAAA 系列時必要）
git apply scratch/wifi-sweet-spot/runtime/ns-3.48.patch

# 設定與編譯（跑正式實驗建議使用 optimized）
./ns3 configure --build-profile=optimized
./ns3 build sweet-spot-paper wifi-realistic-scenarios
```

### 2. 單次模擬執行

```bash
# 快速煙霧測試（於套用 patch 的 ns-3.48 根目錄）
bash scratch/wifi-sweet-spot/run.sh

# 階段一：原論文實驗 A（單 AP，180 秒）
./ns3 run "sweet-spot-paper --algo=vaaa --RngRun=2"

# 階段二：生活化場景（s1, s2a, s2b, s3, s4）
# 支援 --algo：noagg | always | m1 | m1-orig | m2 | four-delay | vaaa | vaaa-window | vaaa-practical | vaaa-window-practical
./ns3 run "wifi-realistic-scenarios --scenario=s1 --algo=vaaa --controlStas=1 --RngRun=1"
./ns3 run "wifi-realistic-scenarios --scenario=s2a --algo=vaaa-window-practical --controlStas=0 --RngRun=6"
```

### 3. 批次實驗執行

```bash
# 階段一：實驗 A（seed 2）與實驗 B（16 APs，N=4..20）
bash scratch/wifi-sweet-spot/sh/exp1.sh
bash scratch/wifi-sweet-spot/sh/exp2.sh test411 test412 test431 test521

# 階段二：生活化場景批次
bash scratch/wifi-sweet-spot/sh/exp_realistic.sh

# 階段三：AP-only 語音抖動與精簡版實驗 B（組員 1..5）
python3 scratch/wifi-sweet-spot/tools/extension.py 1 --scope core        # 預覽核心分組
python3 scratch/wifi-sweet-spot/tools/extension.py 1 --scope B-focused   # 預覽 Focused B 分組
```

### 4. 繪圖重現（`plot.py`）

所有圖表統一由 `plot.py` 產生（需 Python 3 與 `matplotlib`、`numpy`、`pandas`）。預設直接讀取 `results/` 並輸出 Fig. 1–10 與各場景獨立 TCP 圖到 `out/figures/`（若要覆寫報告圖表可加上 `--output-dir docs/figures` 或手動複製）：

```bash
# 從整理後的 results/ 一鍵重畫全部圖表（Fig. 1–10 + fig_s*_tcp.png）
python3 scratch/wifi-sweet-spot/plot.py all

# 亦可單獨執行各子命令，並指向自己跑完的 out/wifi-sweet-spot/ 原始輸出
python3 scratch/wifi-sweet-spot/plot.py exp1 --input-dir out/wifi-sweet-spot/vaaa_study_core/exp1
python3 scratch/wifi-sweet-spot/plot.py exp2 --input-dir out/wifi-sweet-spot/exp2
python3 scratch/wifi-sweet-spot/plot.py realistic --input-dir out/wifi-sweet-spot/vaaa_study_core/realistic
python3 scratch/wifi-sweet-spot/plot.py extension --core-csv out/wifi-sweet-spot/task/core-runs.csv
```

## 引用原論文

使用原始基準實驗或框架時，請引用原作者論文：

> J. Saldana, J. Fernandez-Navajas, J. Ruiz-Mas, and E. Viruete, "Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs," *IEEE Communications Letters*, vol. 25, no. 3, pp. 1030–1034, Mar. 2021, doi: [10.1109/LCOMM.2020.3044231](https://doi.org/10.1109/LCOMM.2020.3044231).
