# 發佈新版本指南 / Release Guide

本倉庫已設定 GitHub Actions 自動建置與發佈流程（`.github/workflows/build-release.yml`）。

## 發佈新版本步驟（例如 `v1.1.0`）

1. 將新版原始碼（`src/`、`ui/`、`installer/`、`Makefile`、`README.md`）推送至 `main` 分支：
   ```bash
   git add -A
   git commit -m "Release v1.1.0"
   git push origin main
   ```
2. 建立並推送版本標籤（Tag）：
   ```bash
   git tag -a v1.1.0 -m "KongStroke_Standalone v1.1.0"
   git push origin v1.1.0
   ```
3. 推送 `v*` tag 後約 **1 分鐘**，GitHub Actions 會自動於雲端：
   - 執行完整 C++ 引擎單元測試（`make test`）
   - 交叉編譯 `KongStrokeIME64.dll`、`KongStrokeIME32.dll`、`KongStroke_Settings.exe`
   - 驗證 DLL 僅依賴 Windows 系統 DLL
   - 自動於 [Releases](https://github.com/will9909/KongStroke_Standalone/releases) 上架 `KongStroke_Standalone_v1.1.0.zip` 與 `SHA256SUMS.txt`
4. 使用者在「港筆設定」按「**檢查更新**」即可自動偵測到最新 GitHub Release 並一鍵升級（同時保留所有個人設定與打字記憶）。
