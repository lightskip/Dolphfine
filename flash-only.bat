@echo off
rem Puts the finished Dolphfine from the "release" folder on the Cardputer. Your SD card is not touched.
cd /d "%~dp0"
.venv\Scripts\python -m esptool --chip esp32s3 --port-filter vid=0x303A erase-region 0xE000 0x2000 && .venv\Scripts\python -m esptool --chip esp32s3 --port-filter vid=0x303A write-flash 0x0 release\bootloader.bin 0x8000 release\partitions.bin 0x10000 release\firmware.bin || (echo. & echo Not found? Switch it off, hold G0, plug in USB, switch it on, let go of G0. Then try again.)
echo Screen black after flashing? Switch the Cardputer off and on.
if not "%1"=="nopause" pause
