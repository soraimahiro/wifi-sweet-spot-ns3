# VAAA 專案操作指南

目前正式研究以 [VAAA](vaaa.md) 為核心。協助組員時請依照[五人執行指南](TEAM_GUIDE.md)與[實驗設計](experiment_design.md)操作。

1. 先核對組員編號、專案 commit、修補版 ns-3.48 與現有輸出。每位組員只負責一個 RngRun，包含所有場景與方法。
2. 正式批次入口為 `tools/vaaa_study.py`。從 ns-3 根目錄執行。沒有指定動作時只預覽。執行用 `--run`，檢查用 `--check`，交件用 `--pack`。
3. 每人 143 次，其中 VAAA 18 次、Four-Delay 19 次。研究需要同一版本的 5 份結果，共 715 次。完整彙整使用 `collect`。
4. 若只取得部分結果，先檢查 `out/vaaa-study/`、實際指令、`done.json` 與 `run.log`。保留原始檔，分辨缺漏的模擬與未打包的結果。
5. 開發時修改控制器請同步更新 [VAAA 說明](vaaa.md) 與測試。修改排程時請同步更新中英文流程、案例數與收件驗證。

[歷史重現資料](history.md)僅供查閱。舊版分工、個別 shell 腳本與短測輸出不能直接交作正式批次。

在專案根目錄執行 `python3 tools/test_vaaa_study.py` 可用合成資料測試分工、打包與彙整，不會啟動 ns-3。
