on run
	-- 取得目前最前面的 Finder 視窗所在資料夾（沒有視窗就用桌面）
	set targetFolder to ""
	tell application "Finder"
		try
			set targetFolder to POSIX path of (target of front Finder window as alias)
		on error
			set targetFolder to POSIX path of (path to desktop)
		end try
	end tell

	-- 呼叫 app 內建的 toggle 腳本（啟動或停止由它判斷）
	set togglePath to POSIX path of (path to resource "toggle.sh")
	set toggleResult to do shell script "/bin/sh " & quoted form of togglePath & " " & quoted form of targetFolder

	set thePort to word 2 of toggleResult
	if toggleResult starts with "STARTED" then
		display notification targetFolder with title "🚀 http://localhost:" & thePort
	else
		display notification targetFolder with title "🛑 已停止 localhost:" & thePort
	end if
end run
