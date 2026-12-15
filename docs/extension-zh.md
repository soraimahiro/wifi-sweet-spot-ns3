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
