# VAAA 五人延伸實驗

使用本分支的 **tools/extension.py**。原有的 715 筆實驗另存。不要重新執行舊批次。五人使用同一份原始碼，每人負責一個新的 RngRun，先交核心實驗，再交 B 負載掃描。

| 組員 | RngRun | 核心 | B |
|---|---:|---:|---:|
| 1 | 6 | 105 | 55 |
| 2 | 7 | 105 | 55 |
| 3 | 8 | 105 | 55 |
| 4 | 9 | 105 | 55 |
| 5 | 10 | 105 | 55 |

每組比較 Four-Delay、原始 VAAA、VAAA Practical、VAAA Window 和 VAAA Window Practical。五種方法都只控制 AP。S1、S2a、S2b、S3、S4 都包含連續語音及三種有停頓的語音。發送時間偏移分別為 0、±1、±3 ms。0 ms 仍有說話與靜音交替。

## 已交 core，B 因 forecast 為 0 中斷

**保留五份 c10c8b657524 core ZIP 和既有輸出，不必重跑或重新打包 core。** 先等舊程序結束。從 PR #11 更新 `tools/extension.py`，其餘模擬程式及參數均未改動。若原先已在 `codex/vaaa-window-jitter` 分支，可在 ns-3 根目錄執行 `git -C scratch/wifi-sweet-spot pull --ff-only origin codex/vaaa-window-jitter`。

只有在已確認模擬完成、舊版因 `forecast=0` 驗證失敗時才用 `--recover-b`。沿用原本的輸出路徑和組員編號。若之前指定過 `--out`，每一步都加上相同的選項。

```bash
member=1  # 改成自己的編號 1–5
study=scratch/wifi-sweet-spot/tools/extension.py
python3 "$study" "$member" --scope B --recover-b
```

這一步不會啟動模擬。程式會檢查 B 的 Window Practical 輸出，核對同一負載和 RngRun 的原始 VAAA 對照組、初始位置、語音發送時間與統計，通過才補寫缺少的 `done.json`。若核對失敗，先查明原因並將未完成的個案目錄移到批次外備份。不要手動補檔。接著只執行下方的 B 指令，已驗證完成的案例會自動略過。

## 環境

在 Linux 或 WSL 的乾淨 ns-3.48 目錄中，將本分支放入 scratch，使專案位於 scratch/wifi-sweet-spot。以下指令都在 ns-3 根目錄執行。已經套用相同修補程式時略過 git apply。

```bash
repo=scratch/wifi-sweet-spot
cat VERSION
git apply --check "$repo/runtime/ns-3.48.patch" && git apply "$repo/runtime/ns-3.48.patch"
./ns3 configure --build-profile=optimized --disable-werror
```

## 執行與交件

將 member 設為自己的組員編號。預覽時核對版本指紋開頭為 c10c8b657524。每個階段都使用相同的組員編號。

```bash
member=1
study=scratch/wifi-sweet-spot/tools/extension.py
python3 "$study" "$member" --scope core
python3 "$study" "$member" --scope core --run --jobs 2
python3 "$study" "$member" --scope core --check
python3 "$study" "$member" --scope core --pack
```

先交回程式列出的 core ZIP，再進行 B。請保留原始資料。

```bash
python3 "$study" "$member" --scope B --run --jobs 2
python3 "$study" "$member" --scope B --check
python3 "$study" "$member" --scope B --pack
```

重跑相同指令時會檢查並略過已完成的案例。若中斷，先檢查 run.log，把缺少 done.json 的未完成資料夾移到批次外保留。請勿手動填寫結果。新舊批次分開保存。詳見[分工及彙整](extension.md)與[實驗紀錄](extension-results.md)。
