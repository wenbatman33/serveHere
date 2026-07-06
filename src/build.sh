#!/bin/sh
# 從原始碼重建 Serve Here.app 與 Stop Servers.app
# 需求：macOS + Xcode Command Line Tools（xcode-select --install）
set -e
cd "$(dirname "$0")/.."
ROOT="$(pwd)"

echo "== 1/3 編譯內建 HTTP server（arm64 + x86_64 通用執行檔）=="
clang -O2 -Wall -arch arm64 -arch x86_64 -o src/serve_here_httpd src/serve_here_httpd.c

echo "== 2/3 建置 Serve Here.app =="
rm -rf "Serve Here.app"
osacompile -o "Serve Here.app" src/serve_here.applescript
cp src/toggle.sh        "Serve Here.app/Contents/Resources/toggle.sh"
cp src/serve_here_httpd "Serve Here.app/Contents/Resources/serve_here_httpd"
chmod +x "Serve Here.app/Contents/Resources/serve_here_httpd"
/usr/libexec/PlistBuddy -c "Add :LSUIElement string 1" "Serve Here.app/Contents/Info.plist"
# 圖示：套自訂 icns 並移除 Assets.car（否則系統會優先顯示預設捲軸圖）
if [ -f icons/serve-here.png ]; then
  rm -rf /tmp/sh_icon.iconset && mkdir /tmp/sh_icon.iconset
  for s in 16 32 128 256 512; do
    sips -z $s $s icons/serve-here.png --out /tmp/sh_icon.iconset/icon_${s}x${s}.png >/dev/null
    d=$((s*2)); sips -z $d $d icons/serve-here.png --out /tmp/sh_icon.iconset/icon_${s}x${s}@2x.png >/dev/null
  done
  iconutil -c icns /tmp/sh_icon.iconset -o "Serve Here.app/Contents/Resources/applet.icns"
  rm -f "Serve Here.app/Contents/Resources/Assets.car"
  /usr/libexec/PlistBuddy -c "Delete :CFBundleIconName" "Serve Here.app/Contents/Info.plist" 2>/dev/null || true
fi
codesign --force --deep -s - "Serve Here.app"

echo "== 3/3 建置 Stop Servers.app =="
rm -rf "Stop Servers.app"
osacompile -o "Stop Servers.app" src/stop_servers.applescript
/usr/libexec/PlistBuddy -c "Add :LSUIElement string 1" "Stop Servers.app/Contents/Info.plist"
if [ -f icons/stop-servers.png ]; then
  rm -rf /tmp/st_icon.iconset && mkdir /tmp/st_icon.iconset
  for s in 16 32 128 256 512; do
    sips -z $s $s icons/stop-servers.png --out /tmp/st_icon.iconset/icon_${s}x${s}.png >/dev/null
    d=$((s*2)); sips -z $d $d icons/stop-servers.png --out /tmp/st_icon.iconset/icon_${s}x${s}@2x.png >/dev/null
  done
  iconutil -c icns /tmp/st_icon.iconset -o "Stop Servers.app/Contents/Resources/applet.icns"
  rm -f "Stop Servers.app/Contents/Resources/Assets.car"
  /usr/libexec/PlistBuddy -c "Delete :CFBundleIconName" "Stop Servers.app/Contents/Info.plist" 2>/dev/null || true
fi
codesign --force --deep -s - "Stop Servers.app"

echo "完成：$ROOT/Serve Here.app、$ROOT/Stop Servers.app"
