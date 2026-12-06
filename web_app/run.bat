@echo off
title IoT Monitor - BLE and Supabase
cd /d "%~dp0"

if exist ".venv\Scripts\python.exe" goto check_deps
echo [1/3] Dang tao moi truong ao Python .venv...
python -m venv .venv
if errorlevel 1 goto err_python

:check_deps
".venv\Scripts\python.exe" -c "import uvicorn, fastapi, bleak, httpx" >nul 2>&1
if not errorlevel 1 goto start_server
echo [2/3] Dang cai dat thu vien trong requirements.txt...
".venv\Scripts\pip.exe" install -r requirements.txt
if errorlevel 1 goto err_pip

:start_server
echo [3/3] Dang khoi dong IoT Monitor tai http://127.0.0.1:8000 ...
echo Giu cua so nay mo khi su dung. Nhan Ctrl+C de dung.
start "" /b cmd /c "ping -n 4 127.0.0.1 >nul && start http://127.0.0.1:8000"
".venv\Scripts\python.exe" -m uvicorn app:app --host 127.0.0.1 --port 8000
echo.
echo Server da dung.
pause
exit /b 0

:err_python
echo [LOI] Khong tim thay Python. Hay cai Python 3.10+ roi thu lai.
pause
exit /b 1

:err_pip
echo [LOI] Cai dat thu vien that bai.
pause
exit /b 1
