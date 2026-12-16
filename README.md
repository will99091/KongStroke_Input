<div align="center">

# 港筆－香港中文筆劃輸入法（中英混合輸入）

**原生 Windows 10 / 11 香港筆畫輸入法（TSF IME）** — 免裝小狼毫／Rime・極速離線・開箱即用

[![Latest Release](https://img.shields.io/github/v/release/will99091/KongStroke_Input?label=最新版本&color=0078D4)](https://github.com/will99091/KongStroke_Input/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/will99091/KongStroke_Input/total?label=下載次數&color=2EA043)](https://github.com/will99091/KongStroke_Input/releases)
[![Windows](https://img.shields.io/badge/Windows-10%20%2F%2011%20(x64%20%2B%20x86)-0078D4?logo=windows)](https://github.com/will99091/KongStroke_Input/releases/latest)
[![License: MIT](https://img.shields.io/badge/License-MIT-green)](LICENSE)
[![Buy Me A Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-請我飲咖啡-FFDD00?logo=buy-me-a-coffee&logoColor=black)](https://buymeacoffee.com/will99091)

**[立即下載最新版 (Releases)](https://github.com/will99091/KongStroke_Input/releases/latest)** · **[打字示範](#-實戰打字示範)** · **[按鍵指南](#-快速按鍵指南)** · **[安裝教學](#-下載與安裝)** · **[常見問題](#-常見問題--faq)**

</div>

---

一直以嚟，喺 Windows 用香港筆畫輸入法都唔算方便——唔係要裝複雜框架，就係中英切換同聯想功能唔夠就手。**港筆（KongStroke_Input）** 專為 Windows 10 / 11 由零打造，集齊中英混合輸入、偏旁部首模式與離線雙語英文聯想，裝完即用。

## 🎬 實戰打字示範

<div align="center">
  <img src="assets/typing_demo.gif" alt="港筆中英混合打字示範" width="760" />
  <br/>
  <sub>中英混合直打實錄（免切換輸入法） · <a href="assets/typing_demo.mp4">觀看／下載原畫質 MP4 影片</a></sub>
</div>

---

## ⭐ 三大核心賣點

1. **中英混合輸入（唔使成日切輸入法）**
   - 喺 **`混`** 模式下，打筆畫直接出中文、直打英文字母即出英文，仲支援**即時感應游標前一個字自動切換全／半形標點**。
   - 亦可按 `Shift` 輪換 **`混`（中英混合）／`中`（純中文全形）／`英`（純英文半形）**，並於「港筆設定」自由開關各模式。

2. **中文部首輸入 ＋ 多標準筆順容錯**
   - 內置可開關嘅**「偏旁部首模式」**（例如打 `uiou` 即揀並鎖定 `艹` 草花頭，再續打其餘筆畫搵字），大幅減低拆字難度。
   - 收錄 **102,548 個繁簡粵漢字**（Big5 + HKSCS + CJK Ext-A..J），內置草花頭等港／台／陸多筆順容錯，配合香港常用度排序與口語聯想。

3. **iPhone 風格英文聯想詞功能（離線雙語）**
   - 喺 **`英`** 模式下即時提供英文聯想詞與拼錯字修正建議，並於每個建議下方附帶 **109,825 條離線香港繁體中文翻譯**（零聯網、零延遲）。
   - 拼錯字自動顯示**紅色波浪底線**；游標跳回前面已打完嘅英文字亦會彈出建議並支援整字替換；按 `Tab`、數字鍵 `1–4` 或滑鼠選字，**空白鍵永遠只出空格、絕不強行改字**。

---

## ✨ 更多亮點

- **純原生 Windows TSF 輸入法**：無須安裝小狼毫（Weasel）或 Rime，純原生 64-bit / 32-bit DLL（僅依賴 Windows 系統檔），全面支援 Chrome、Edge、檔案總管、Office、VS Code 等。
- **自由開關打字記憶，更新絕不遺失**：可分開開關「選字記憶」與「聯想字詞記憶」；所有個人設定與記憶保存於 `文件\KongStroke_UserData`，升級或重裝自動保留及還原。
- **原生 Windows 11 體驗**：自動跟隨系統淺色／深色主題、強調色與 Per-Monitor V2 高 DPI 縮放；實作標準 `ITfFnConfigure`，支援 Windows 設定及第三方 Dock（如 RustyFiles）直接開啟「港筆設定」。
- **內置 GitHub Releases 一鍵檢查更新**：喺「港筆設定」按「檢查更新」即可自動偵測並升級最新版本。

---

## ⌨️ 快速按鍵指南

| 功能 | 按鍵 |
| :--- | :--- |
| **五筆畫（預設字母鍵）** | `U` = 一（橫）、`I` = 丨（豎）、`O` = 丿（撇）、`J` = 丶（點）、`K` = フ（折）、`L` = ＊（萬用鍵） |
| **五筆畫（數字小鍵盤模式）** | `1 / 7` = 一、`2 / 8` = 丨、`3 / 9` = 丿、`4` = 丶、`5` = フ、`6` = ＊（於設定切換） |
| **選字鍵** | `1–9`（或於設定切換右手單手 `0, 9, 8, 7, 6...`） |
| **翻頁** | 下一頁：`H` / `PageDown` / `=`　｜　上一頁：`G` / `PageUp` / `-` |
| **切換模式（混／中／英）** | 輕按 `Shift`（`Shift`＋字母／數字／符號唔會誤切模式） |
| **清空未完成筆畫／收起建議列** | `Esc` |
| **開啟「港筆設定」** | `Ctrl + Alt + K` 或 **右鍵點擊** 工作列 `混 / 中 / 英` 圖示 |

---

## 📥 下載與安裝

1. 前往 **[Releases 最新版本](https://github.com/will99091/KongStroke_Input/releases/latest)** 下載單檔安裝程式 **`KongStroke_Input_Setup_vX.Y.Z.exe`**（無須下載或解壓 ZIP）。
2. **雙擊執行安裝程式**，按指示點擊「下一步」即可自動完成 64-bit / 32-bit 原生輸入法安裝（亦可於 Releases 頁面另行下載 `.zip` 壓縮包手動解壓安裝）。
3. 安裝後按 **`Win + Space`** 選擇 **中文（繁體，香港）— 港筆輸入法** 即可使用。
4. **舊版升級**：直接執行新版安裝程式即可覆蓋升級，所有個人設定與打字記憶均會自動保留；若 Chrome 或檔案總管正使用舊版，建議**登出或重新開機一次**以完整載入新版。
5. **日後更新**：按 `Ctrl + Alt + K` 打開「港筆設定」→ 點擊 **「檢查更新」** 即可一鍵升級。

---

## ❓ 常見問題 / FAQ

<details>
<summary><b>點解執行安裝程式時 Windows 彈出藍色「Windows 已保護您的電腦」(SmartScreen)？</b></summary>
<br/>
本專案為免費開源個人作品，未購買商業程式碼簽章憑證，因此 Windows 會顯示預設提示。按「<b>其他資訊</b>」→「<b>仍要執行</b>」即可。所有發佈檔均由 GitHub Actions 公開雲端自動編譯，並附帶 <code>SHA256SUMS.txt</code> 供驗證。
</details>

<details>
<summary><b>更新版本會唔會洗走舊設定同打字／聯想記憶？</b></summary>
<br/>
<b>唔會！</b> 你的選字記憶、聯想記憶（<code>kongstroke_user_freq.tsv</code>）與設定備份（<code>kongstroke_settings.ini</code>）全部保存在 <code>文件\KongStroke_UserData</code>，升級時會完整保留，重裝亦會自動還原。
</details>

<details>
<summary><b>點樣解除安裝？</b></summary>
<br/>
直接於 <b>Windows 設定 → 應用程式 → 已安裝的應用程式</b> 找到「<b>港筆輸入法 (KongStroke_Input)</b>」按解除安裝（或執行安裝目錄內的 <code>Uninstall.exe</code> / <code>uninstall.bat</code>）即可移除程式檔，同時保留你的記憶資料夾以防誤刪。
</details>

---

## 🛠️ 自行編譯 / Build from Source

於 Linux（Ubuntu / Debian / WSL）使用 MinGW-w64、Mono 及 NSIS 即可編譯（含單檔 `.exe` 安裝程式及 `.zip`）：

```bash
sudo apt-get update
sudo apt-get install -y g++ mingw-w64 mono-mcs libmono-system-windows-forms4.0-cil libmono-system-drawing4.0-cil nsis python3

make test
make package
```

---

## ☕ 支持開發

「港筆」免費開源、無廣告、無追蹤。如果幫到你打字更順手，歡迎請我飲杯咖啡支持持續維護：

[![Buy Me A Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-請我飲咖啡-FFDD00?logo=buy-me-a-coffee&logoColor=black)](https://buymeacoffee.com/will99091)

---

## 📄 授權條款

- 原始碼以 [MIT License](LICENSE) 開源釋出。
- 離線英漢釋義資料整理自 [ECDICT](https://github.com/skywind3000/ECDICT)（MIT）並經 OpenCC 轉換為香港繁體中文。
