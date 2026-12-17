# VAAA 五人實驗指南

[English](extension.md) · [研究方法](../README.zh-TW.md) · [實驗結果](../results/README.md)

核心實驗及[精簡版 B 的 75 筆實驗](../results/refined-20545bf132e6/B-focused/README.md)皆已完成。以下為重現指令，各組 15 筆，不必重跑核心實驗。組員 1 至 5 依序使用 RngRun 6 至 10，所有方法都只控制 AP，語音期限為 4 ms。

| 範圍 | 內容 | 每人 | 五人合計 |
|---|---|---:|---:|
| `B-focused` | B4、B8、B12、B16、B20，兩種 Practical 與 Four-Delay | 15 | 75 |
| `core`（預設） | A 的連續語音與五個 S 場景各四種語音設定，合計 21 種設定 | 105 | 525 |
| `B` | B2 至 B20 的偶數負載及 B40，五種方法 | 55 | 275 |
| `all` | 核心與完整 B | 160 | 800 |

精簡版 B 是完整 B 的子集，案例可共用，不要重複計算。每次模擬 60 秒，使用 16 台 AP、N 個語音上傳和 N 個 TCP 下載。B4 代表兩種流量各有 4 個。三種方法為 VAAA Practical、VAAA Window Practical 和先前報告過的 Four-Delay。

完整版另含 VAAA 和 VAAA Window。S1、S2a、S2b、S3、S4 都包含連續語音及三種有停頓的語音，封包發送時間偏移分別為 0、±1、±3 ms。0 ms 仍有說話與靜音交替。新版的兩種 Window 都需累積五筆觀測後才判定靜音。

## 環境

在 Linux 或 WSL 的乾淨 ns-3.48 目錄中，將本分支放入 scratch，使專案位於 scratch/wifi-sweet-spot。以下指令都在 ns-3 根目錄執行。已經套用相同修補程式時略過 git apply。

```bash
repo=scratch/wifi-sweet-spot
cat VERSION
git apply --check "$repo/runtime/ns-3.48.patch" && git apply "$repo/runtime/ns-3.48.patch"
./ns3 configure --build-profile=optimized --disable-werror
```

## 預覽、執行與交件

先將 member 設為自己的組員編號。以下只預覽，不啟動模擬。新版指紋開頭為 `20545bf132e6`。

```bash
member=1
study=scratch/wifi-sweet-spot/tools/extension.py
scope=B-focused
python3 "$study" "$member" --scope "$scope"
```

確定分工後，在同一個終端機執行下列指令。若要執行其他範圍，從預覽到打包都使用同一個 scope。

```bash
python3 "$study" "$member" --scope "$scope" --run --jobs 2
python3 "$study" "$member" --scope "$scope" --check
python3 "$study" "$member" --scope "$scope" --pack
```

交回程式列出的 ZIP 並保留原始資料。已驗證完成的案例會自動略過。若中斷，先檢查 run.log，把缺少 done.json 的未完成資料夾移到批次外保留。請勿手動填寫結果。

彙整者將同一版本的五份 ZIP 解壓至 `out/vaaa-extension`，保留指紋資料夾。精簡版 B 使用下列指令，輸出為 B-focused-runs.csv 與 B-focused-flows.csv。

```bash
python3 scratch/wifi-sweet-spot/tools/extension.py collect --scope B-focused
```

## 已交 core，B 因 forecast 為 0 中斷

**保留五份 c10c8b657524 core ZIP 和既有輸出，不必重跑或重新打包 core。** 如需彙整舊資料或恢復舊版 B 實驗，請另外取出 PR #11 合併時的版本 `ebae4d4`，全程使用該版本。

只有在已確認模擬完成、舊版因 `forecast=0` 驗證失敗時才用 `--recover-b`。沿用原本的輸出路徑和組員編號。若之前指定過 `--out`，每一步都加上相同的選項。

```bash
member=1  # 改成自己的編號 1–5
study=scratch/wifi-sweet-spot/tools/extension.py
python3 "$study" "$member" --scope B --recover-b
```

這一步不會啟動模擬。程式會檢查 B 的 Window Practical 輸出，核對同一負載和 RngRun 的原始 VAAA 對照組、初始位置、語音發送時間與統計，通過才補寫缺少的 `done.json`。若核對失敗，先查明原因並將未完成的個案目錄移到批次外備份。不要手動補檔。若要續跑舊版 B，請繼續使用舊版指令與完整的 `--scope B`。
