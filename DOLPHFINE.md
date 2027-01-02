# Dolphfine in short

The long guide is in [README.md](README.md). The second look has its own page: [ORCUS](firmware/src/orcus/ORCUS.md).

**What it is:** a home screen for the M5Stack Cardputer ADV, by @lightskip. You pick an app, Dolphfine copies it from the SD card into the Cardputer and starts it. Switch off and on, and you are back.

**What matters most:** easy, fast, readable on a small screen, and nice to look at.

## What it can do

| Part | In plain words |
|---|---|
| Apps | start your apps, keep some on top, show them as tiles |
| Explorer | the whole SD card: copy, move, rename, delete, read texts, look at pictures |
| Get | about 50 good picks, 400+ apps to search, any project from GitHub, older versions |
| Setup | Wi-Fi, looks, text size, motion, sound, light, web page, game, Check-up for the hardware |
| By itself | updates itself after asking, saves the settings of every app, goes on with broken downloads |

## Version 1.8 (2027-01-02)

| New | In plain words |
|---|---|
| No SD card needed | Get loads one app from the internet straight into the Cardputer, a new one replaces it. Updates work without a card too |
| PC desk | the Cardputer next to your PC, with the program Dolphfine Desk |
| Fixed | the lower brightness steps could be completely black |
| Fixed | the light on the back could show a wrong color and flicker |

## Version 1.7 (2026-12-30)

| New | In plain words |
|---|---|
| Loading picture | it stood still while an app was copied. Now sea and dolphin keep moving: the longest pause went from 0.56 to 0.13 seconds |
| Time left | you see how long a download or a copy still takes |
| ORCUS | a completely different second look, under Setup > Look |
| Smoother | the selection stretches like a drop, letters pop up at the start, long descriptions slide |
| Fixed | the Cardputer could restart while saving an app's settings to a slow SD card |
| Fixed | after a failed copy, Wi-Fi stayed off until the next restart (not tested yet) |
| More free memory | useful for downloads |

## Known limits

- The online library is slow (about 24 KB a second), GitHub is much faster.
- Memory is tight during big downloads, about 6 KB stay free.
- About 8 KB are left for new things in the program.
- "Progressive" JPG pictures can't be shown.
- Not tested: web page on a phone, two Cardputers playing chess, a real hidden Wi-Fi.
