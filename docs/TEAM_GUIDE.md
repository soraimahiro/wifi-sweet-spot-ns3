# VAAA 五人實驗執行指南

本頁保留原始批次。新增的語音抖動實驗請見[新版分工](extension-zh.md)。

每人完整執行 **143 次**，組員編號就是 RngRun。五位組員分別使用 1、2、3、4、5。每人均有 8 種方法與全部場景。完整設定見[實驗設計](experiment_design.md)。

## 1. 核對版本與環境

五人先比對同一個 Git commit。使用 Linux 或 WSL，將研究版本放在乾淨的 ns-3.48 原始碼目錄下的 `scratch/wifi-sweet-spot`。以下指令都在 ns-3 根目錄執行。

~~~bash
REPO=scratch/wifi-sweet-spot
cat VERSION
git -C "$REPO" rev-parse HEAD
git -C "$REPO" status --short
~~~

若已在舊版開跑，先保留原始目錄和版本，確認組內使用的版本後再繼續。不同 commit 的結果，只有在模擬相關檔案（`CMakeLists.txt`、`cc/`、`lib/`、`runtime/`、`sh/`）完全相同時才能合併；只改文件或工具的 commit 不影響已完成的結果。檢查前請先 `git fetch`，讓本機找得到記錄的 commit。已經修補過的 ns-3 不要重複套用。首次設定乾淨環境時執行以下指令。若檢查失敗，請先確認原因。

~~~bash
git apply --check "$REPO/runtime/ns-3.48.patch" && git apply "$REPO/runtime/ns-3.48.patch"
./ns3 configure --build-profile=optimized
~~~

## 2. 預覽與執行

將 `member=1` 的數字換成自己的組員編號。預覽第一筆應為 A 的 VAAA。若節省記憶體，可把平行數量從 4 改成 2。

~~~bash
member=1
study=scratch/wifi-sweet-spot/tools/vaaa_study.py
python3 "$study" "$member" | sed -n '1,3p'
python3 "$study" "$member" --run --jobs 4
~~~

`--jobs` 只決定同時跑幾個案例，不影響結果，建議設為 `nproc` 減 2 到 4。若組內決定不跑 B（負載掃描，約占全部時間九成），所有指令都加上 `--scenarios core`，只跑 A 與 S1–S4，每人 55 次、7 次 VAAA。`--run`、`--check`、`--pack` 與 `collect` 要使用相同的 `--scenarios`。已跑完整 143 次的人，用 `--scenarios core` 驗證也會通過，不必重跑。

程式會檢查修補版原始碼並建置兩個模擬器。相同版本、相同參數且驗證通過的已完成案例會自動略過。若中途失敗，先檢查該案例的 `run.log`。沒有 `done.json` 的未完成目錄請先移到批次目錄外保留，再執行相同指令。請勿刪除整批結果。

## 3. 驗證與交件

在同一個終端機執行以下指令。若換了終端機，請先重新設定 member 與 study。

~~~bash
python3 "$study" "$member" --check
python3 "$study" "$member" --pack
~~~

- 驗證應顯示 **143 cases、18 VAAA**。每份包含 A 8 次、B 88 次、S1 14 次、S2a 與 S2b 各 8 次、S3 9 次、S4 8 次。
- 只需交回程式印出的 `out/vaaa-study/vaaa-member編號-版本.zip`，請保留原始結果。若同名檔案已存在，先將舊檔移到別處。
- 若看到 110 筆、每個方法都包含五個種子或找不到 `done.json`，請先核對實際指令和目錄。請勿自行補寫驗證資料，也不用立刻重跑。
- 彙整者請參考[合併與繪圖](vaaa-study.md#collection-and-analysis)。如使用 AI 協助，請提供[專案操作指南](AGENT_GUIDE.md)。
