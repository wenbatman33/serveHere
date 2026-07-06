<p align="center">
  <img src="icons/serve-here-128.png" width="96" alt="Serve Here icon">
</p>

<h1 align="center">Serve Here</h1>

<p align="center">在 Finder 工具列一鍵把「目前資料夾」變成 local web server 的 macOS 小工具。<br>
零依賴、免安裝任何東西，再點一下就關掉。</p>

---

## 這是什麼？

做網頁、遊戲原型時最常做的事：`cd` 到資料夾 → 起一個 local server → 開 `http://localhost:...`。
**Serve Here** 把這整串變成 Finder 工具列上的一顆按鈕：

- **點一下** → 目前 Finder 視窗的資料夾立刻變成網站，自動開啟瀏覽器
- **再點一下**（同資料夾）→ 停掉該 server（toggle 開關）
- **多資料夾並行** → 每個資料夾自動用下一個空 port（1000、1001、1002…），互不干擾
- **Stop Servers** → 另附一顆「一鍵全停」按鈕，收工時把所有 server 清光

## 安裝

1. 下載（或 `git clone`）本專案
2. 把 `Serve Here.app` **按住 ⌘ 鍵拖到 Finder 視窗頂端的工具列**（`Stop Servers.app` 也可以一起拖）
3. 完成。之後每個 Finder 視窗上方都有這顆按鈕

> 從網頁下載 zip 的話，第一次開啟需要 **右鍵 → 打開**（本 app 未經 Apple 公證）。
> 第一次點擊會詢問「允許控制 Finder」，按一次「好」即可（它需要讀取目前視窗的資料夾路徑）。

## 使用

| 動作 | 結果 |
|------|------|
| 在資料夾視窗點 **Serve Here** | 啟動 server、瀏覽器自動開 `http://localhost:1000`（或下一個空 port），通知顯示網址 |
| 同資料夾再點一次 | 停止該 server，通知顯示已停止 |
| 換一個資料夾點 | 幫那個資料夾另開新 port，原本的不受影響 |
| 點 **Stop Servers** | 停掉所有由 Serve Here 開的 server |

## 特性

- **零依賴**：內建一個 C 語言編寫的迷你靜態檔案伺服器（約 300 行、Intel/Apple Silicon 通用），不需要 Python、Node、Homebrew，全新的 Mac 拿到就能用
- **launchd 託管**：server 交給 macOS launchd 管理，不留殭屍程序
- **開發友善**：回應帶 `Cache-Control: no-cache`，改完檔案重新整理就生效，不被瀏覽器快取困擾
- **完整功能**：`index.html` 自動供應、目錄列表、中文/空白檔名、正確 MIME type、IPv4/IPv6 雙棧
- **安全**：防路徑跳脫（`../` 逃不出服務資料夾）

## 從原始碼重建

```bash
git clone https://github.com/wenbatman33/serveHere.git
cd serveHere
sh src/build.sh   # 需要 Xcode Command Line Tools（xcode-select --install）
```

| 檔案 | 說明 |
|------|------|
| `src/serve_here_httpd.c` | 內建靜態檔案伺服器（C，零依賴） |
| `src/serve_here.applescript` | Serve Here 主程式（取得 Finder 資料夾、發通知） |
| `src/toggle.sh` | 啟動/停止邏輯（找空 port、launchctl 託管、記錄） |
| `src/stop_servers.applescript` | Stop Servers 主程式 |
| `src/build.sh` | 一鍵重建兩個 app |
| `icons/*.svg` | 圖示原始檔（手工 SVG） |

## 運作原理

```
點擊工具列按鈕
  → AppleScript 問 Finder「目前視窗是哪個資料夾」
  → toggle.sh 檢查該資料夾是否已有 server
      ├─ 沒有 → 從 port 1000 起找空 port
      │         → launchctl submit 託管內建 httpd
      │         → 開啟 http://localhost:<port>
      └─ 已有 → launchctl remove 停掉它
```

server 記錄存於 `/tmp/serve_here_servers.txt`、log 在 `/tmp/serve_here_<port>.log`，重開機自動清空。

## 常見問題

**Q：port 是固定的嗎？**
從 1000 開始找第一個沒被佔用的 port，被占用就往上遞增（1001、1002…）。全部停掉後又會從 1000 開始。

**Q：可以給完全不懂程式的人用嗎？**
可以，這正是內建 C server 的目的——對方的 Mac 不需要裝任何開發工具。只要教他「右鍵打開一次、按一次允許」。

**Q：手機可以連嗎？**
可以。server 綁在所有網路介面上，同一個 Wi-Fi 下用「你的電腦 IP:port」即可連（例如 `http://192.168.1.20:1000`）。

**Q：圖示沒有立即更新？**
Finder 有圖示快取，把工具列按鈕 ⌘ 拖出再拖回，或重新啟動 Finder 即可。

## License

MIT
