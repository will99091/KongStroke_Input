# 新手必睇：點樣將 KongStroke_Standalone 放上 GitHub + 加 Buy Me a Coffee

完全唔識 GitHub 都冇問題！跟住以下 4 步就搞掂：

---

## 第 1 步：開 GitHub 帳號同建立空倉庫（Repo）
1. 去 https://github.com 註冊免費帳號（揀個你鍾意嘅英文用戶名，例如 `will-hk`）。
2. 登入後，點擊右上角 **`+`** → **`New repository`**。
3. 填寫資料：
   - **Repository name**：`KongStroke_Standalone`
   - **Description**：`Native Windows 10/11 Hong Kong Stroke IME (港筆獨立版 — 免小狼毫／香港口語聯想／離線雙語英文拼字建議)`
   - 揀 **Public**（公開，其他人先可以下載同見到你個專案）
   - **唔好**勾選 "Add a README file"（因為我哋已經幫你寫好咗！）
4. 按綠色 **`Create repository`** 就完成！

---

## 第 2 步：（選用）開 Buy Me a Coffee 頁
1. 去 https://buymeacoffee.com 用 Google 帳號登入建立頁面（例如網址會係 `https://buymeacoffee.com/你的名字`）。
2. 綁定收款方式（支援銀行／Stripe／Payoneer 等，按網站指示即可）。

---

## 第 3 步：喺 Antigravity 連上 GitHub 並開新對話幫你一鍵上傳！
1. 喺 Antigravity 頁面左邊 **Customizations / Plugins** 連接 **GitHub** 插件（授權登入你剛開好嘅 GitHub 帳號）。
2. 喺同一個 **KongStroke Input** 專案下開一個**新對話**（原本個對話保留用嚟日後開發）。
3. 喺新對話直接貼呢句指令畀我（改返你嘅網址即可）：
   > 請從我 Google Drive 下載 `KongStroke_Standalone_GitHub_Ready_v1.0.10.zip`，幫我把 README 入面嘅 GitHub 用戶名改成 `你的GitHub用戶名`、Buy Me a Coffee 網址改成 `你的BuyMeACoffee網址`，然後推送去我嘅 GitHub repo `你的GitHub用戶名/KongStroke_Standalone`，並建立 `v1.0.10` tag 觸發自動發佈第一個 Release！

---

## 第 4 步：發佈之後會發生咩事？
- 推送 `v1.0.10` tag 後約 **1 分鐘**，GitHub 會自動喺雲端幫你跑單元測試、編譯 `KongStrokeIME64.dll`、`KongStrokeIME32.dll`、`KongStroke_Settings.exe`，並自動喺 **Releases** 頁上架：
  - `KongStroke_Standalone_v1.0.10.zip`
  - `SHA256SUMS.txt`
- 以後你仲可以叫我將「港筆設定」入面嘅「立即更新」按鈕改成直接從你嘅 GitHub Releases 自動檢查最新版本並下載！
