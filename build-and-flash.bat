@echo off
rem Double-click me after you changed something. Builds Dolphfine and puts it on the Cardputer.
cd /d "%~dp0"
set PYTHONIOENCODING=utf-8
.venv\Scripts\pio run -d firmware || (echo. & echo The code has a mistake. Look for "error:" above. & pause & exit /b 1)
copy /y firmware\.pio\build\dolphfine\firmware.bin release\ >nul
copy /y firmware\.pio\build\dolphfine\partitions.bin release\ >nul
.venv\Scripts\python -m esptool --chip esp32s3 merge-bin -o release\Dolphfine.bin 0x0 release\bootloader.bin 0x8000 release\partitions.bin 0x10000 release\firmware.bin
call "%~dp0flash-only.bat" %1
