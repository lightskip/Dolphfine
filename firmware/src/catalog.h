// The "Get" list. To add one for good, copy a line and change it.
// (Without rebuilding: use "Add from GitHub" on the device, or put lines into
//  /Dolphfine/my-list.txt on the SD card:  Name | owner/repo | file pattern | short text )
//
// file pattern: which file of the newest GitHub release to take. * means "anything".
// If it starts with https:// it is a direct link, and {v} becomes the newest version number.
#pragma once
struct Source { const char *name, *repo, *file, *about; };
static const Source CATALOG[] = {
    {"Bruce",           "BruceDevices/firmware",                   "Bruce-m5stack-cardputer.bin",  "Wi-Fi, infrared, radio toolkit"},
    {"Chess",           "kaini-industries/cardputer-chess",        "*-m5-burner.bin",              "vs AI, a friend, or puzzles"},
    {"Meshtastic",      "meshtastic/firmware",
     "https://raw.githubusercontent.com/meshtastic/meshtastic.github.io/master/firmware-{v}/firmware-m5stack-cardputer-adv-{v}.factory.bin",
                                                                                                   "LoRa chat, the official one"},
    {"Plai",            "d4rkmen/plai",                            "Plai_*_full.bin",              "Meshtastic chat, no phone"},
    {"MeshCore",        "sosprz/meshcore-cardputer-adv",           "*-merged.bin",                 "LoRa chat, other network"},
    {"Game Station",    "geo-tp/Cardputer-Game-Station-Emulators", "CardputerGameStation*.bin",    "NES, SNES, Game Boy, Sega"},
    {"Ultimate Remote", "geo-tp/Ultimate-Remote",                  "*cardputer_adv.bin",           "TV remote, 636 brands"},
    {"Glide Synth",     "CHARL3X/GLIDE-Synth-Cardputer-ADV",       "GLIDE.bin",                    "Play music on the keys"},
    {"Mini Acid",       "urtubia/miniacid",                        "esp32fw*.bin",                 "Acid beats and bass lines"},
    {"MP3 Player",      "AndyAiCardputer/mp3-player-winamp-cardputer-adv", "*.bin",                "Looks like old Winamp"},
    {"Tiny AI",         "therezor/cardputer-ai",                   "cardputer_ai_*_full.bin",      "Small chatbot, no internet"},
    {"Stellar Map",     "wisnc/stellar-map",                       "stellar-map.bin",              "Which star is that?"},
    {"Sat Tracker",     "adammelancon/cardputer-satellite-tracker", "Sat_Tracker*.bin",            "See when the ISS flies over"},
    {"Raising Hell",    "acpayers-alt/raising-hell-cardputer",     "raising_hell_cpADV*.bin",      "A demon as your pet"},
    {"AdvanceOS",       "bomberman30/AdvanceOS-for-cardputer",     "AdvanceOS*.bin",               "Music, videos and files"},
    {"NucleoOS",        "indecenti/NucleoOs",                      "nucleoos-latest.bin",          "Small OS, use it by browser"},
    {"M5 Demo",         "m5stack/M5Cardputer-UserDemo",            "*Adv*0x0.bin",                 "What was on it when new"},
};
