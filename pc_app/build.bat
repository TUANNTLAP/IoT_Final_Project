@echo off
cd /d "%~dp0"
echo Dang bien dich iot_pc.exe bang GCC...
gcc -O2 -Wall -Wextra -DUNICODE -D_UNICODE -mwindows src\main.c src\protocol.c src\serial_win.c src\database.c src\supabase_win.c src\charts_gdi.c -o iot_pc.exe -Wl,-Bstatic -lsqlite3 -Wl,-Bdynamic -lwinhttp -lgdi32 -lcomctl32 -lcomdlg32 -luser32 -ladvapi32 -lm
if not errorlevel 1 goto build_ok
echo Thu lien ket dong sqlite3...
gcc -O2 -Wall -Wextra -DUNICODE -D_UNICODE -mwindows src\main.c src\protocol.c src\serial_win.c src\database.c src\supabase_win.c src\charts_gdi.c -o iot_pc.exe -lsqlite3 -lwinhttp -lgdi32 -lcomctl32 -lcomdlg32 -luser32 -ladvapi32 -lm
if errorlevel 1 goto build_err
:build_ok
echo [OK] Da tao iot_pc.exe thanh cong!
exit /b 0
:build_err
echo [LOI] Bien dich that bai.
pause
exit /b 1
