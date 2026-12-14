# VAAA 無線網路 A-MPDU 聚合研究

[English](README.md) · [五人執行指南](docs/TEAM_GUIDE.md) · [實驗設計](docs/experiment_design.md) · [演算法與初步結果](docs/vaaa.md)

VAAA 會根據語音封包的到達間隔，預估下一個封包需要無線通道的時間。當語音封包正在等待或即將抵達時，VAAA 會限制其他佇列的聚合傳輸時間。我們以 Four-Delay 為主要對照，同時比較另外六種設定。

## 組員從這裡開始

先依照[中文指南](docs/TEAM_GUIDE.md)設定修補版 ns-3.48。每位組員負責一個 RngRun，執行 A、B、S1、S2a、S2b、S3、S4 的全部方法。每人 **143 次**，合計 **715 次**。

在 ns-3 根目錄執行，將第一行的 1 改成自己的組員編號。

~~~bash
member=1
study=scratch/wifi-sweet-spot/tools/vaaa_study.py
python3 "$study" "$member"             # 僅預覽
python3 "$study" "$member" --run --jobs 4
python3 "$study" "$member" --pack
~~~

請交回程式印出的 ZIP。每份應有 18 次 VAAA 與 19 次 Four-Delay。若只看到 s1、s2a、s2b、s3、s4 五個資料夾，請先核對輸出路徑。

[控制器原始碼](lib/vaaa.cc) · [正式批次程式](tools/vaaa_study.py) · [原始論文與引用](README.md#citation) · [歷史實驗](docs/history.md)
