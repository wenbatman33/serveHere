#!/bin/sh
# Serve Here toggle：這個資料夾沒有 server 就啟動，有就停止
f="$1"
reg=/tmp/serve_here_servers.txt

# 查這個資料夾是否已有記錄
port=""
if [ -f "$reg" ]; then
  port=$(awk -v f="$f" '{p=$1; sub(/^[0-9]+ /,""); if ($0==f) {print p; exit}}' "$reg")
fi

# 記錄存在但 launchd job 已死（例如被手動殺掉）→ 清掉殘留記錄，視同沒在跑
if [ -n "$port" ] && ! launchctl list "serve_here_$port" >/dev/null 2>&1; then
  grep -v "^$port " "$reg" > "$reg.tmp" 2>/dev/null; mv "$reg.tmp" "$reg"
  port=""
fi

if [ -n "$port" ]; then
  # 已在跑 → 停止
  launchctl remove "serve_here_$port" 2>/dev/null
  grep -v "^$port " "$reg" > "$reg.tmp" 2>/dev/null; mv "$reg.tmp" "$reg"
  rm -f "/tmp/serve_here_$port.log"
  echo "STOPPED $port"
else
  # 沒在跑 → 從 1000 開始找空 port 啟動
  p=1000
  while /usr/sbin/lsof -nP -iTCP:$p -sTCP:LISTEN >/dev/null 2>&1; do p=$((p+1)); done
  launchctl remove "serve_here_$p" >/dev/null 2>&1
  # 用 app 內建的零依賴 server（toggle.sh 與 serve_here_httpd 同在 Resources 裡）
  BIN="$(cd "$(dirname "$0")" && pwd)/serve_here_httpd"
  launchctl submit -l "serve_here_$p" -o "/tmp/serve_here_$p.log" -e "/tmp/serve_here_$p.log" -- "$BIN" "$p" "$f"
  echo "$p $f" >> "$reg"
  sleep 0.5
  open "http://localhost:$p"
  echo "STARTED $p"
fi
