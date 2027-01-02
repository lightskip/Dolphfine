# What we know about the Cardputer ADV

For everybody who writes firmware for it, this one or the next. Only things that were measured or seen on a real device. Guesses say so. New finding? Add it here with the date and how it was tested.

## Screen light and the LED share one pin (G38)

- G38 dims the screen **and** is the power of the LED on the back.
- **Dim it slowly.** Seen by eye on 2027-01-02, always at level 150 of 255, cable in, battery 100 %:

  | Pulses a second | What you see |
  |---|---|
  | 256 | calm, good (M5Stack's own library M5GFX uses this, and never goes below step 16) |
  | 1000 | calm, good |
  | 2000 | visible, but flickers |
  | 5000, 10000, 20000 | black |
  | 44100 | black, also at 115 and 195. Only 255 (no pulses) lights up |

  Dolphfine used 44100 up to 1.7 and uses **500** since 1.8: levels 115, 150, 195 and 255 are all visible and calm. At 44100 it did work in December 2026 (115 was visible, below 75 was black) and was black in January on the same device. So fast pulses are a matter of luck. Guess: the switch behind G38 is too slow for them.
- **How that bug looked:** black screen, and every 3 seconds the picture for a blink. The blink was our own code: it gives G38 full power for a moment to send the LED its colour. So "black, but I see the picture for a millisecond" means: the picture is fine, the light is not.
- The chip can't notice any of this. A screenshot over USB shows the picture memory and looks perfect on a black screen. **Only eyes can test the light.**
- A new brightness starts with the next pulse. At 500 a second that takes up to 2 ms, so wait that long before you count on full power.
- **The LED only works while the screen has full brightness.** Any dimming cuts its power 500 times a second, then it stays dark and only blinks up when new data comes. Seen by eye at level 195. What Dolphfine does: when the light has something to say, G38 gets full power and the picture is painted darker instead.

## The LED (G21)

- **Do not use `rgbLedWrite()` of Arduino.** It sends a zero as a 0.4 us pulse, and every colour turned into the same flickering light blue, no matter what was sent (seen on 2027-01-02, at full power, so dimming was not the reason). Guess: the LED takes such a long zero for a one.
- **Works:** zero = 0.3 us high, 0.9 us low. One = 0.8 us high, 0.4 us low. Order green, red, blue, highest bit first, then 300 us of silence. With that, red, green, blue and off were all right.
- Send it only while G38 has full power.
- Colours look different than on a screen. `255, 80, 0` looks like red, `255, 145, 0` like orange (after our curve `x * x / 255 * 2 / 5`, which makes it softer: 102, 32, 0 go to the LED).

## Screen

- ST7789, 240x135. SPI at 40 MHz on SCLK 36, MOSI 35, DC 34, CS 37, reset 33, offsets 52 and 40, colours inverted.
- The glass draws one line every 49 us, sending one takes 54 us. Start right behind the line it draws now (command 0x45) and nothing tears.
- A whole picture is 64800 bytes and takes about 16 ms to send.

## Power and battery

- It only charges with the power switch on the side **on**. Switch off and cable in: it runs from the cable, the battery pin (G10) shows a steady 4224 mV.
- **With the cable in, the power switch does not switch it off.** The running app just goes on (seen on 2027-01-02). To really restart it: cable out, switch off, switch on.
- No pin tells us about the charger. A charger lifts the voltage by about 110 mV at once, pulling it drops it again. That jump is the only sign.
- A battery alone stays below 4190 mV. Percent = (mV - 3300) / 8, too high while it charges.

## USB

- USB `303A:1001`. Keep DTR and RTS alike when you open the port, different ones can reset the chip or start it in flash mode.
- The Arduino driver throws bytes away when its buffer is full. Dolphfine empties the 64 bytes in the USB chip itself, then the PC waits and nothing gets lost.
- `Serial.end()` before a USB stick starts holds the wires low: the device looks dead until it is switched off and on.
- `setCpuFrequencyMhz()` kills USB.
- **A reset does not always close the COM port.** The PC just sees `ESP-ROM:esp32s3` in the text, and Dolphfine is back after about 4.6 s. A program on the PC has to look for that line, or it talks to a device that forgot everything (2027-01-02).

## COM11 is gone or does not open. How to get it back

COM11 is the number on this PC, another PC may give another one. Always look for the device, not for the number.

**1. Look what Windows sees.** PowerShell:

```
Get-CimInstance Win32_PnPEntity | Where-Object { $_.DeviceID -like 'USB\VID_303A*' } | ForEach-Object { $_.Name + '  ' + $_.DeviceID }
```

| You see | It means | Do this |
|---|---|---|
| `303A:1001` and COM11 | Dolphfine, flash mode, or an app that uses the same USB (the M5 demo does). Dolphfine says `DESK? 1 1.8` every second, others do not | If it does not open: step 2. If it is another app: step 3 with COM11 |
| `303A:` with another number, other COM port | An app is running and has its own USB. Glide Synth is `303A:474C`, a MIDI keyboard, serial port on COM12 | Step 3 |
| Nothing | It is off, the cable only charges, or the app has USB switched off | Step 4 |

**2. "The port is busy".** Another program has it. Mostly that is Dolphfine Desk (fin next to the Windows clock > Quit), or a test that still runs. Only one program can have the port. Which one it is:

```
Get-CimInstance Win32_Process -Filter "Name like 'python%'" | Select-Object ProcessId, CommandLine
```

**3. An app has its own port: restart it from the PC.** Use the port of the app, here COM12, inside `firmware`:

```
..\.venv\Scripts\python -m esptool --chip esp32s3 --port COM12 flash-id
```

It ends with an error like "device does not exist". **That is fine:** the app let go of the USB, and some seconds later COM11 is back. Then flash as usual, or send the same command to COM11 once more, and Dolphfine starts. Worked on 2027-01-02: COM12 with Glide Synth, COM11 with the M5 demo. An app without a serial port needs step 4.

**4. By hand.** Cable out, switch off, switch on, cable in. **The cable has to come out:** with a cable in, the switch does not switch it off.

**5. Still nothing: flash mode** (the usual way for this chip, not needed and not tried on 2027-01-02). Cable out, switch off. Hold G0 (the button on top), cable in, let go. The screen stays black, that is normal. Flash it, then switch it off and on with the cable out.

More about this:

- After flashing in flash mode it stays there. `esptool --after watchdog-reset flash-id` brings it out, or switch it off and on.
- Do not ask it things over USB while it restarts itself, it can hang until the next reset. Wait about 8 s after flashing, 35 s after a self-update.
- A program that waits for the device has to wait for `303A:1001`. Waiting for `303A` alone also finds other apps (happened on 2027-01-02).
- Git Bash sets `MSYSTEM`, and the ESP tools do not like that. Use PowerShell, or `env -u MSYSTEM` in front.

## Flash and starting

- 8 MB flash, no PSRAM.
- **The bootloader reads exactly 96 lines of the partition table** (0xC00 bytes). In there have to be: all entries, one line for the checksum, and one empty line at the end. So at most 94 entries. One more and it refuses the whole table, then **nothing** starts, not even the launcher. (Read in the bootloader's source on 2027-01-02, not tried out.)
- Erasing stops both cores, up to 0.56 s. Code that runs meanwhile, and everything it uses, has to be in RAM.
- The first float calculation of a task reads a table from flash. While erasing, that is a crash.
- A real app file has a partition table with a program (type 0) in it. Two bytes of a plain program can look like a table, so check for that.
- Writing to flash: always 4 bytes at a time. Leave `otadata` empty until everything is checked, then a broken copy ends in the launcher and not in a dead app.

## Memory

- One HTTPS connection needs about 90 KB for a moment. Two at once do not fit.
- Give long lists back before a big download. Installing straight from the internet went down to 2.1 KB free memory, after that change and a smaller buffer (4 instead of 8 KB) 14.4 KB stayed free.
- `v = {}` on a `std::vector` may keep its memory. `std::vector<T>().swap(v)` gives it back for sure.
- `String s = String()` does not free memory in this Arduino version.
- A job on core 0 that never pauses for 5 s restarts the chip.

## Testing

- `assert()` is switched off when the PC compiler optimises (`-O1`). Then a test that checks nothing says "passed". Write `#undef NDEBUG` at the top of every test.
- If something only shows on the device, log both sides first. On 2027-01-02 the link was perfect (120 pictures, none lost), and that alone ruled out half of the possible reasons.
