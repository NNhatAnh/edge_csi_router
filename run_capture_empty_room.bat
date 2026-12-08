@echo off
chcp 65001 >nul
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0capture_oppo_a92.ps1" -RouterIp 192.168.10.1 -Ip 192.168.10.197 -Label phong_trong -WaitSeconds 10 -DurationSeconds 120 %*
pause
