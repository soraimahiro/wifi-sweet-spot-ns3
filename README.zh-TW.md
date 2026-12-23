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
- **只控 AP**：在兩種實用版和 Four-Delay 之間，Window Practical 在 A（23.30%）與 B 五種負載（10.94%–33.27%）的平均未達標率最低。兩種理想資訊方法在 A 和 B 都更低。在 S2a ±3 ms 時，Window Practical 則是五種方法中最低（2.64%）。
- **適用邊界**：無 QoS 的單一 FIFO 佇列（`s2b`）與強同頻鄰居干擾（`s4`）屬單一 AP 聚合控制的物理極限，無法單靠調整聚合達成 4 ms 語音目標。

## 程式執行與重現說明

### 1. 直接重畫報告圖表

在本專案根目錄使用 Python 3.10 以上版本的虛擬環境執行以下指令。

```bash
python3 -m pip install matplotlib numpy pandas
python3 plot.py all
```

指令讀取已提交的資料，將 15 張 PNG 寫入本專案的 `out/figures/`，不會啟動模擬。更新報告時才使用 `python3 plot.py all --output-dir docs/figures`。

### 2. 第一階段 B（原版 ns-3.48）

使用 Linux 或 WSL，安裝 Bash、Git 與 [ns-3.48](https://www.nsnam.org/) 編譯所需工具。以下模擬指令都從 ns-3 根目錄執行，將本 Git 專案放在 `scratch/wifi-sweet-spot`。建議分開存放原版和套用修補程式的版本，或先完成原版 B。請使用新的輸出目錄。

```bash
repo=scratch/wifi-sweet-spot
./ns3 configure --build-profile=optimized
USERS="4 8 12 16 20" SEEDS="1 2 3" JOBS=4 \
  bash "$repo/sh/exp2.sh" test411 test412 test431 test521 test_four_delay
```

共排定 75 筆。檢查 `out/wifi-sweet-spot/exp2/` 的各筆日誌及平均值檔案內的負載與種子配對。腳本結束不代表每筆都成功。兩筆案例使用[單獨的 CCA 修補程式重跑](results/README.md#no-agg-retries)後完成，另行列出。原版兩筆失敗案例詳見[實驗報告](docs/experiment.md#32-experiment-b-16-ap-multi-user-scaling-60-s-3-seeds)。

### 3. 套用修補程式與簡短展示

對乾淨的 ns-3.48 套用一次修補程式，啟用 VAAA 傳輸時間限制。

```bash
repo=scratch/wifi-sweet-spot
git apply --check "$repo/runtime/ns-3.48.patch"
git apply "$repo/runtime/ns-3.48.patch"
./ns3 configure --build-profile=optimized
./ns3 build scratch/wifi-sweet-spot/cc/sweet-spot-paper.cc
./ns3 build scratch/wifi-sweet-spot/cc/wifi-realistic-scenarios.cc
```

展示原版 VAAA 的連續語音案例時，執行以下指令。

```bash
bash "$repo/run.sh"
```

此測試模擬 10 秒，輸出獨立存放在 `out/vaaa-smoke/`。可展示[傳輸時間決策程式](lib/vaaa.cc#L120)和控制器紀錄。此筆不列入報告。

### 4. 第一階段 A 與第二階段（修補版）

A 使用種子 2 執行八種設定，圖 1 選取其中六種。S 系列共 235 筆，包含控制端與換手消融實驗。彙整完成前維持同一 Git 版本。

```bash
python3 "$repo/tools/vaaa_study.py" 2 --scenarios A --run
python3 "$repo/plot.py" exp1 --input-dir out/vaaa-study
scenarios=s1,s2a,s2b,s3,s4
for member in 1 2 3 4 5; do
  python3 "$repo/tools/vaaa_study.py" "$member" --scenarios "$scenarios" --run || break
done
python3 "$repo/tools/vaaa_study.py" collect --scenarios "$scenarios"
python3 "$repo/plot.py" realistic --input-dir out/vaaa-study/realistic
```

### 5. 第三階段（修補版）

第一行預覽組員 1 的工作。迴圈執行五組，每組 130 筆，RngRun 6–10。若使用五台電腦，每台執行一組，收齊同一版本的案例資料夾後再彙整。

```bash
python3 "$repo/tools/extension.py" 1 --scope report
for member in 1 2 3 4 5; do
  python3 "$repo/tools/extension.py" "$member" --scope report --run || break
done
python3 "$repo/tools/extension.py" collect --scope report
csv=out/vaaa-extension/20545bf132e6/report-runs.csv
python3 "$repo/plot.py" extension --core-csv "$csv"
python3 "$repo/plot.py" exp2 --b-focused-csv "$csv"
```

`report` 涵蓋核心 525 筆與 B 的 125 筆。`B-focused` 僅涵蓋三種方法的 75 筆。重新執行時全部使用目前版本；已發表的比較沿用部分原始核心對照資料，詳見[資料說明](results/README.md)。最後一行預設使用已提交的第一階段 B 資料。如需改用自行執行的結果，請加上 `--input-dir out/wifi-sweet-spot/exp2`。

## 引用原論文

使用原始基準實驗或框架時，請引用原作者論文：

> J. Saldana, J. Fernandez-Navajas, J. Ruiz-Mas, and E. Viruete, "Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs," *IEEE Communications Letters*, vol. 25, no. 3, pp. 1030–1034, Mar. 2021, doi: [10.1109/LCOMM.2020.3044231](https://doi.org/10.1109/LCOMM.2020.3044231).
