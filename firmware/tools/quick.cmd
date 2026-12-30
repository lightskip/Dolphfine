@echo off
rem For testing: build, flash only the launcher (quicker than build-and-flash.bat), check that the animation sits in RAM.
cd /d "%~dp0.."
set MSYSTEM=
set PYTHONIOENCODING=utf-8
..\.venv\Scripts\python -m platformio run > build.log 2>&1 || (findstr /C:"error" build.log & echo BUILD FAILED & exit /b 1)
for %%f in (.pio\build\dolphfine\firmware.bin) do echo program: %%~zf of 1622016 bytes
..\.venv\Scripts\python tools\ram_check.py || exit /b 1
if "%1"=="build" exit /b 0
..\.venv\Scripts\python -m esptool --chip esp32s3 --port-filter vid=0x303A write-flash 0x10000 .pio\build\dolphfine\firmware.bin > flash.log 2>&1 || (type flash.log & exit /b 1)
echo FLASHED
