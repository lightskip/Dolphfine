# ORCUS

The dark twin of Dolphfine. Same launcher, same keys, completely different look. Switch it on under **Setup > Look**.

![ORCUS](../../../screenshots/ORCUS.png)

**The idea:** Dolphfine shows the sea from the side. ORCUS shows the same sea from straight above. Black water, white ice, and an orca below it.

**The name:** the orca is the biggest dolphin there is. Its Latin name is *Orcinus*, after Orcus, the Roman god of the dead.

## What you see

| Screen | What happens |
|---|---|
| Start | a shadow comes closer under the ice, then the ice and the name break in two |
| Apps, Get, search | every app is a floe with its own shape. The orca holds the one you picked, its head looks out on the right |
| Explorer, Setup | a bright floe slides over the dark ones |
| Menu | a big floe slides in, everything behind it goes dark |
| Loading | a crack runs through the floe, as far as the work has got. An orca and its young one swim around it |
| Starting an app | the floe fills the screen, breaks, and the orca swims through |
| Charging | the sea freezes over, as far as the battery is full |
| Shake it | the orca rushes across the screen |

**Orange always means something:** the app is loaded, it is kept on top, the tab you are on, progress, or an almost empty battery. The sounds are the same as in Dolphfine, only lower and slower.

The game, Check-up, the web page and the text reader have no own ORCUS screens. They use its colours.

## Files

| File | Job |
|---|---|
| `orcus.cpp`, `orcus.h` | all ORCUS screens |
| `..\screen.cpp` | hands every picture over to ORCUS while it is on. Its colours for the shared screens are the last line of `LOOK` |
| `..\loader.cpp` | the shape of the orca, and the moving part of the loading picture |

## State on 2026-12-30

- Works on the device: lists, tabs, menu, Setup, Explorer, loading, download, starting an app and coming back.
- A picture takes about 10 ms, a key shows after about 23 ms. The chip rests when nothing moves.
- Not tested: tilting and shaking it by hand, big text and tiles on the device (only as pictures on the PC).
- Paused for now.

## Ideas for later

- its own game: the orca makes waves to push seals off the ice
- its own Check-up screen
- a cracking sound when an app starts
