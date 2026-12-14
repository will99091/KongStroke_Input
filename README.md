# 港筆獨立版 KongStroke_Standalone

**原生 Windows 10 / 11 香港筆畫輸入法（TSF IME）** — 100% 獨立運作，免裝小狼毫／Rime、零第三方框架、零雲端上傳、極速離線。

A fast, zero-dependency, native Windows 10/11 Hong Kong Stroke (五筆畫 / G6-style) TSF Input Method Editor written in C++17 & Win32/Fluent UI, with Hong Kong colloquial associations and offline bilingual English QuickType suggestions.

[![Build & Release](https://img.shields.io/badge/Windows-10%20%2F%2011%20(x64%20%2B%20x86)-0078D4?logo=windows)](https://github.com/will9909/KongStroke_Standalone/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
<!-- 準備好 Buy Me a Coffee 頁面後，取消下面註解並將 YOUR_BMC_USERNAME 換成你的用戶名即可啟用打賞按鈕：
[![Buy Me A Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-支持開發-FFDD00?logo=buy-me-a-coffee&logoColor=black)](https://buymeacoffee.com/YOUR_BMC_USERNAME)
-->

---

## 核心特色 / Key Features

- **100% 獨立原生 TSF 輸入法**：無須安裝小狼毫（Weasel）、Rime 或任何後台框架，純原生 `KongStrokeIME64.dll` / `32.dll`（僅依賴 Windows 系統 DLL），全面支援 64-bit / 32-bit 程式（Chrome、Edge、檔案總管、Office、VS Code、記事本等）。
- **完整香港字庫與多筆順容錯**：收錄 **102,548** 個繁簡粵漢字（Big5 + HKSCS + Unicode CJK Basic / Ext-A..J），內置草花頭（如 `uiou`）等港／台／陸多標準筆順容錯。
- **香港常用度與口語聯想**：候選字及聯想字詞依香港日常書寫與口語常用度排序，並設有可獨立開關的「選字記憶」與「聯想字詞記憶」（升級及重裝均完整保留於 `Documents\KongStroke_UserData`）。
- **三模式自由開關與 Shift 輪換**：
  - **混**（中英混合，支援即時讀取游標前字切換全／半形標點）
  - **中**（純中文＋全形標點）
  - **英**（純英文＋半形標點）
  - 可於「港筆設定」自由開關各模式，工作列即時顯示清晰 `混` / `中` / `英` 圖示。
- **離線雙語英文建議列（僅限「英」模式）**：
  - 橫向建議列附帶 **109,825** 個離線香港繁體中文翻譯（零延遲、零聯網）
  - 拼錯字正下方即時顯示紅色波浪底線
  - 游標跳回前面已打完的英文字（滑鼠點擊或方向鍵）亦可彈出建議並整字替換
  - 按 `Tab`、數字鍵 `1–4` 或滑鼠點擊選字；空白鍵與標點永遠維持原生輸出、絕不強行改字
- **Windows 11 原生質感與完整兼容**：
  - 自動跟隨 Windows 11 淺色／深色主題、系統強調色及 Per-Monitor V2 高 DPI 縮放
  - 實作標準 `ITfFnConfigure` / `ITfFunctionProvider` 介面，可直接由 Windows 設定或第三方 Dock（如 RustyFiles）開啟「港筆設定」
  - 內置「港筆設定」一鍵更新按鈕

---

## 快速按鍵指南 / Keyboard Guide

| 功能 | 按鍵 |
| :--- | :--- |
| 五筆畫（預設字母鍵） | `U` = 一、`I` = 丨、`O` = 丿、`J` = 丶、`K` = フ、`L` = ＊萬用鍵 |
| 五筆畫（數字小鍵盤模式） | `1/7` = 一、`2/8` = 丨、`3/9` = 丿、`4` = 丶、`5` = フ、`6` = ＊萬用鍵 |
| 選字鍵 | `1–9`（或於設定切換右手單手 `0, 9, 8, 7, 6...`） |
| 翻頁 | `H` / `PageDown` / `=`（下一頁），`G` / `PageUp` / `-`（上一頁） |
| 切換模式（混／中／英） | 輕按 `Shift`（Shift+字母／數字／符號不會誤切） |
| 清空未完成筆畫／收起建議列 | `Esc` |
| 開啟「港筆設定」 | `Ctrl + Alt + K` 或右鍵點擊工作列 `混/中/英` 圖示 |

---

## 下載與安裝 / Download & Install

1. 前往 [Releases](https://github.com/will9909/KongStroke_Standalone/releases) 下載最新 `KongStroke_Standalone_vX.Y.Z.zip`。
2. 完整解壓縮後，雙擊執行 **`install.bat`**（會請求系統管理員權限以註冊 Windows TSF 輸入法）。
3. **關於 Windows SmartScreen 提示**：本專案為免費開源個人作品，暫未購買付費商業程式碼簽章憑證。若 Windows 顯示藍色保護視窗，請點擊「**其他資訊**」→「**仍要執行**」，並可比對 Release 附帶的 `SHA256SUMS.txt` 或查閱本倉庫 GitHub Actions 雲端編譯記錄。
4. 安裝完成後，按 `Win + Space` 切換至 **中文（繁體，香港）— 港筆輸入法**；若是升級覆蓋安裝，建議**登出或重開機一次**讓 Chrome 及檔案總管載入新版 DLL。
5. 如需解除安裝，執行安裝目錄內的 `uninstall.bat` 即可（你的字詞記憶會安全保留於 `文件\KongStroke_UserData`）。

---

## 自行編譯 / Build from Source

本專案可於 Linux（Ubuntu / Debian / WSL）使用 MinGW-w64 與 Mono 完整交叉編譯：

```bash
sudo apt-get update
sudo apt-get install -y g++ mingw-w64 mono-mcs python3

# 1. 執行引擎單元測試
make test

# 2. 編譯 64-bit / 32-bit TSF DLL 與設定視窗並打包 Release ZIP
make package
```

---

<!-- 準備好 Buy Me a Coffee 頁面後，取消下面註解並將 YOUR_BMC_USERNAME 換成你的用戶名即可顯示支持按鈕：
## 支持開發 / Support

如果你覺得「港筆獨立版」幫到你喺 Windows 11 打字順手咗好多，歡迎請我飲杯咖啡支持持續維護與改進：

[![Buy Me A Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-請我飲杯咖啡-FFDD00?style=for-the-badge&logo=buy-me-a-coffee&logoColor=black)](https://buymeacoffee.com/YOUR_BMC_USERNAME)
-->

## 授權條款 / License

程式碼以 [MIT License](LICENSE) 開源釋出；離線英漢釋義資料整理自 [ECDICT](https://github.com/skywind3000/ECDICT)（MIT）並經 OpenCC 轉換為香港繁體中文。
