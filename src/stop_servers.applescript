on run
	-- 停掉所有由 Serve Here 啟動的 launchd job（掃 label 前綴，不依賴記錄檔）
	set killedCount to do shell script "n=0; for l in $(launchctl list | awk '{print $3}' | grep '^serve_here_'); do launchctl remove \"$l\" 2>/dev/null && n=$((n+1)); done; rm -f /tmp/serve_here_servers.txt /tmp/serve_here_*.log; echo $n"
	display notification "已停止 " & killedCount & " 個 local server" with title "🛑 Serve Here"
end run
