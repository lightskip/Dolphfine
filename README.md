# Dolphfine

A light blue launcher for the M5Stack Cardputer ADV, by @lightskip.

![Screens](screenshots/ALL.png)

Its dark twin **ORCUS** is built in too (*Setup > Look*): the same sea from straight above. Apps are ice floes, an orca holds the one you picked, and starting an app breaks the ice.

![ORCUS](screenshots/ORCUS.png)

**What is a launcher?** The Cardputer can only run one firmware at a time. A launcher is a small home screen: you pick a firmware, it copies it from the SD card into the Cardputer and starts it. Want another one? Go back, pick again.

## Using it

| Key | Does |
|---|---|
| Arrows | move, left and right switch tabs (left of Apps is Setup) |
| Enter | open the little menu, or do it |
| esc | back |
| Del | delete |
| Tab | small menu with more |
| any letter | jump to a name, or search |

**To get back to Dolphfine from any firmware: switch the Cardputer off and on. Pull the cable first, with a cable in it just stays on.**

Is a name too long? Stay on it for a second and it slides past.

### Apps

Everything you can start, and nothing else. **Enter starts it.** The first start copies it into the Cardputer (some seconds), after that it starts at once. Tab opens a small menu, there you can also keep an app on top (it gets a star), get an older version, show all apps as **tiles**, sort them by last used, or **start fresh** (forget everything this app saved). **1 to 9** jumps to that app. Press 1 to 9 during the dolphin picture and it starts right away.

### Explorer

Your whole SD card, like the Windows Explorer. Enter opens a folder, or a small menu for a file: Start, Copy, Cut, Paste, Rename, Delete, Details. esc goes one folder up. Any `.bin` in any folder can be started from here. Text files (`.txt`, `.md`, `.log`, `.json` and more) have **Read** in their menu, pictures (`.jpg`, `.png`, `.bmp`) have **Look at it**. **Card space** tells you how much room is left.

### Get

About 50 good picks, plus the online library with 400+ more, plus "Add from GitHub" where you type `owner/repo`. What you already have is not shown here.

The picks stay fresh by themselves: when you open Get with Wi-Fi, Dolphfine quietly loads the newest [list.txt](list.txt). Every Monday that list is checked on GitHub: popular ones on top, broken ones out, popular new ones in. Without internet you see the last list.

Boring download? Press **Enter** and play until it is done. If the connection breaks, the download goes on where it stopped.

The newest version has a problem? **Tab**, then **Older versions**. An older one gets its own name, so both can stay.

In the library: type to search. **Tab** opens the menu: older versions, order (popular, newest, A to Z). **Right arrow** gives a star, and starred ones stay on top.

### Setup

Wi-Fi (only 2.4 GHz works), brightness, light color, sound, auto start, the speed of the tab animation (off, fast, normal, slow), the game (jump over the buoys, catch the fish), and:

- **Look**: light blue, night, high contrast (black, white, yellow), or **ORCUS**, which looks completely different and sounds deeper. The keys stay the same.
- **Text size**: normal or big.
- **Motion**: how fast things move. *Still* switches off the water, the jumps and the sliding pages.
- **Sound**: off, quiet, loud.
- **Dim after**: the screen gets darker after 1 minute, 5 minutes or never.
- **Auto update**: after the start Dolphfine looks for a new version of itself and asks if you want it. **Update** looks right now. If the power goes off in the middle, it simply goes on at the next start.
- **Wi-Fi**: saved networks connect without typing, Del forgets one. A hidden network? Pick *Other network* at the end of the list and type its name.
- **Web page**: manage the SD card from your phone or PC without a cable. Scan the picture with your phone, or type the address and the 4-digit code. Both have to be in the same Wi-Fi. It is only open while you see it on the Cardputer.
- **Check-up**: try every part of the Cardputer: screen, keys, light, speaker, microphone, infrared, motion sensor, SD card, Wi-Fi, battery, and the radio and GPS of the LoRa cap. What works gets a green tick. Infrared can blink for your phone camera or switch a Samsung, LG or Sony TV on and off. In the keys test, hold esc to go back.

**Typing with one hand:** tap the Aa key once and the next letter is a capital. No need to hold it. In Setup, a letter jumps to the next setting that starts with it.

**Auto start** on = the last firmware starts by itself. Press any key during the dolphin picture to stop that.

While the battery fills up, a dolphin swims in water as high as your charge. Any key brings you back, after 20 seconds without a key it returns. If the screen is dimmed, the first key only makes it bright, the second one brings you back. **Setup > Check-up > Battery** shows the battery voltage of the last minutes and if Dolphfine thinks it charges. With a wall charger it can take some minutes to show up.

The screen gets darker after a minute to save battery (change it with *Dim after*). It never switches off by itself.

## Where things are saved

Every download goes on the SD card, into the folder `Dolphfine`. Nothing is lost when you switch it off.

```
SD card
└─ Dolphfine
   ├─ Bruce.bin          a firmware
   ├─ list.txt           the newest picks for Get
   ├─ my-list.txt        projects you added yourself
   ├─ favourites.txt     your stars in the library
   ├─ on-top.txt         apps you keep on top
   ├─ recent.txt         apps you started last
   ├─ library.txt        the online list, so it opens without internet
   └─ saves              settings of each firmware
```

When you switch from one firmware to another, its settings are saved to `saves` and come back next time. Those settings can include Wi-Fi passwords, so don't give the card away.

## What comes in version 1.8

Not released yet, so Dolphfine does not offer it as an update. You can try the beta: the file is next to [Dolphfine Desk](https://github.com/lightskip/Dolphfine-Desk/releases), and its page says how to put it on. Or [build it yourself](#changing-things-yourself).

| New | What it does | State |
|---|---|---|
| Works without an SD card | *Get* loads one app from the internet straight into the Cardputer. A new one replaces it, Dolphfine asks first. Updates work without a card too | works |
| PC desk | the Cardputer next to your PC: clock, weather, eight big keys, and a dolphin that says when somebody needs you. Needs [Dolphfine Desk](https://github.com/lightskip/Dolphfine-Desk) on the PC | works |
| Brightness | the lower steps could be completely black, now all four light up | fixed |
| Light on the back | it could show a wrong color and flicker. It only works at full brightness, screen and light share one wire | fixed |

## What is in version 1.7

| New | In plain words | State |
|---|---|---|
| ORCUS | a whole second look with its own start, lists, menus, loading and charging pictures | works |
| Loading picture | it froze while an app was copied, because the chip stands still while it erases its memory. Now the picture is painted from another kind of memory and goes on. The longest pause went from 0.56 to 0.14 seconds | measured |
| Time left | how long a download or a copy still takes | works |
| Smoother | the selection stretches like a drop, letters pop up at the start, long descriptions slide too | works |
| Restart while copying | a slow SD card could make the Cardputer restart while it saved an app's settings | fixed |
| Wi-Fi after a failed copy | it stayed off until the next restart | fixed, not tested |
| More free memory | downloads have more room | measured |

## What came in version 1.6

| New | In plain words | State |
|---|---|---|
| Updates itself | looks for a new Dolphfine, asks, installs it | installing works, also after a cut in the middle. Loading a new version from GitHub can only be tested with the next one |
| Older versions | go back when the newest one has a problem | the list works, loading an old one not tested |
| Tiles, last used | more ways to show your apps | works |
| Pictures | look at jpg, png and bmp files | works, but not with "progressive" JPGs |
| Start with 1 to 9 | during the dolphin picture | not tested by hand |
| Card space | see how much room is left | works |
| Start fresh | forget everything one app saved | not tested |
| Saved Wi-Fi | connects without typing, Del forgets it | not tested by hand |
| Web page | dark mode, edit text, look at pictures, several files at once, search and sort | works from the PC, phone not tested |
| More SD cards | some good cards were not found before | needs such a card to test |
| Cooler and quicker | the chip rests when nothing moves, lists load twice as fast, tabs go round the corner | works |

## What came in version 1.5

| New | In plain words | State |
|---|---|---|
| Looks | night and high contrast, next to light blue | works |
| Big text | bigger names, menus and key hints | works. Check-up and the tab names stay small |
| Still | no water, jumps or sliding pages. Long names and the download picture still move | works |
| Keep on top | your favourite apps come first | works, also after renaming |
| Read | open text files on the Cardputer | works |
| Loud sound, Dim after, hidden Wi-Fi | more choice in Setup | the choices work, joining a real hidden network not tested |
| One-hand capitals | tap Aa, then the letter | tested on the PC, not by hand |
| Tidier | Setup shows whole rows, Get shows pictures, "On the cable" comes only once | works |

## What came in version 1.4

| New | In plain words | State |
|---|---|---|
| Pictures | every app and every setting has its own little picture | works |
| Tabs | the current one is big, the new page washes in like a wave, speed under Setup | works |
| Living water | it sloshes when you tilt the Cardputer, shake it and a dolphin jumps | sensor works, tilting and shaking by hand not tested |
| Check-up | try every part of the Cardputer, under Setup | works, TV codes not tested on a real TV |
| Charging picture | only when it really charges, a dimmed screen needs one key more | works on a PC cable, wall charger tested with a recording |

Since version 1.3:

| What | In plain words | State |
|---|---|---|
| Bigger list | about 50 picks in Get, and the list stays fresh by itself | all files checked, the apps themselves not all started |
| Game | jump over buoys and catch fish while something downloads, or under Setup | works |
| Safer downloads | a broken download goes on where it stopped | works |
| No more flicker | the screen gets darker after a minute, but stays readable | works |

Since version 1.2:

| What | In plain words | State |
|---|---|---|
| Apps | all your apps as big rows, Enter starts one | works |
| Explorer | your whole SD card, like on Windows: copy, move, rename, delete | works |
| Get and Search | 400+ apps from the internet, sort them, star the good ones | works. The online library server is far away, so big apps can take a few minutes |
| Web page | manage the SD card from phone or PC over Wi-Fi | works from the PC, phone not tested |
| Long names | slide past, so you can read them | works |
| Settings per app | each app gets its own settings back when you switch | saving works, bringing back not checked closely |
| Dolphfine Chess | chess in the same look, own folder `Dolphfine-Chess` | works, two Cardputers not tested |

## Trying other firmwares and launchers

1. Download a `.bin` made for the **Cardputer ADV** (GitHub: open the project, click *Releases*).
2. Copy it onto the SD card, into the folder `Dolphfine`: with **Web page** in Setup, or put the card into the PC.
3. It shows up under Apps. Enter starts it.

Other launchers work like that too, but be careful: a launcher is allowed to rearrange the memory, so it can delete Dolphfine. Not dangerous. Just flash Dolphfine again.

## Flashing = putting Dolphfine on the Cardputer

**You only need this for Dolphfine itself.** Everything else downloads inside Dolphfine, straight to the SD card.

The one file you need: **`Dolphfine.bin`**. On GitHub it is under *Releases*, on my PC it is in the folder `release`. The address is always **`0x0`** (that means: write it from the very beginning).

### On the PC, the easy way

This needs the project folder set up once, see "Changing things yourself". No setup? Use the next way.

1. Plug in USB, switch the Cardputer on.
2. Double-click `flash-only.bat`. Wait about 10 seconds.

### On any PC, without installing anything

1. Open https://espressif.github.io/esptool-js/ in Chrome or Edge.
2. *Connect*, pick the Cardputer ("USB JTAG/serial debug unit").
3. Choose `Dolphfine.bin`, address `0x0`, *Program*. Leave *Erase* alone, it would delete your settings.

### On a Samsung phone

1. Copy `Dolphfine.bin` to the phone.
2. Install [ESPFlash](https://play.google.com/store/apps/details?id=io.serialflow.espflash), plug the Cardputer in with a USB-C cable, allow USB.
3. Chip ESP32-S3, pick the file, address `0x0`, flash.

I have not tested this app with the Cardputer yet. If it does not work, use a PC.

### Good to know

| What happens | What to do |
|---|---|
| It does not charge | The power switch on the side must be **on** while it is plugged in. Off = the battery is cut off. A plug instead of the percentage means: the battery is full, or the switch is off |
| The PC does not find it | Switch it off, hold **G0**, switch it on, let go of G0. That is flash mode |
| The screen stays black after flashing | Normal after flash mode. Switch it off and on |
| Will I lose something? | The SD card, your Wi-Fi and your Dolphfine settings stay. The app that was loaded has to be copied in again. With `Dolphfine.bin`, settings of that one loaded app can be lost, so start another app first if they matter |
| Can I break it? | No. Flash mode is built into the chip and always works |
| I want the old state back | Only possible with a backup made **before** flashing: `python -m esptool --chip esp32s3 read-flash 0 0x800000 backup.bin`. Flash that file at `0x0`. (On my PC: `restore-original.bat`.) Without a backup, flash any other firmware at `0x0` |

**What are the other files in `release`?** The same thing in three pieces, which `flash-only.bat` uses: `bootloader.bin` (`0x0`, starts the right program), `partitions.bin` (`0x8000`, the map of the memory) and `firmware.bin` (`0x10000`, Dolphfine itself). `Dolphfine.bin` is all three in one.

## Changing things yourself

Once, on a new PC: install Python, then run `python -m venv .venv` and `.venv\Scripts\pip install platformio esptool` in this folder. Put `bootloader.bin` from *Releases* into a folder called `release`.

Edit a file, then double-click `build-and-flash.bat`. That's the whole loop. It builds, then puts it on the Cardputer.

| I want to change... | File in `firmware\src` |
|---|---|
| the list under Get | `..\..\list.txt` (copy a line, change it) |
| colours, sizes, how it looks | `screen.cpp` |
| what a key does | `main.cpp` |
| Wi-Fi and downloads | `net.cpp` |
| copying a firmware in | `install.cpp` |
| the explorer | `files.cpp` |
| the web page | `..\web\index.html` |
| the keyboard | `keys.cpp` |
| the tests under Check-up | `check.cpp`, pictures in `paint_check.cpp` |
| the water | `water.cpp` |
| the ORCUS look | the folder `orcus` |
| the loading picture | `loader.cpp`. Run `python tools\ram_check.py` after a build, it tells you if it could crash |
| the sounds | `..\..\sounds\make_sounds.py`, then run `firmware\tools\pack_sounds.py` |

Good first try: open `screen.cpp`, find `LOOK[LOOKS]` and put in another colour. `python tools\contrast.py` tells you if the text is still easy to read.

## How it works, short

1. **Switch on.** A tiny program called the bootloader runs first. It sees "the power was just switched on" and starts Dolphfine.
2. **You pick Bruce.** Dolphfine saves the old firmware's settings, copies Bruce behind itself in memory, checks that the copy is fine, and leaves a note: "start Bruce".
3. **Restart.** The bootloader reads the note and starts Bruce.
4. **Off and on.** The bootloader throws the note away, so you are back at 1.

Dolphfine never overwrites itself. If the battery dies while copying, you land back in Dolphfine.

It feels quick because the keyboard reports a press by itself (nobody has to keep asking), and downloads run on the second processor core, so the screen never waits for them.

## License

MIT: use it, change it, share it, just keep the name @lightskip in it.

## Thanks to

[Launcher](https://github.com/bmorcelli/Launcher) by bmorcelli for showing how this can work, and LauncherHub for the online library. [LovyanGFX](https://github.com/lovyan03/LovyanGFX) draws the screen and [ArduinoJson](https://arduinojson.org) reads GitHub's answers. The settings for the sound chip and the motion sensor come from [M5Unified](https://github.com/m5stack/M5Unified) (MIT) and Bosch (BSD-3), see [THIRD-PARTY.md](THIRD-PARTY.md). The dolphin is a real one, photographed by NASA.
