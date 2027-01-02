// Draws the real screens on the PC, see preview.py.
#include "screen.h"
#include "water.h"
#include "check.h"
#include "desk.h"
#include "loader.h"
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#define LGFX_V1_IMPLEMENTATION
#include <lgfx/v1/panel/Panel_Device.inl>
#include <functional>
uint32_t fakeMillis = 5000;
String filesSize(uint32_t b) { return String(b / 1048576.0f, 1) + " MB"; }
namespace lgfx { inline namespace v1 {
unsigned long millis() { return fakeMillis; } unsigned long micros() { return fakeMillis * 1000ul; }
void delay(unsigned long) {} void delayMicroseconds(unsigned int) {}
void gpio_hi(uint32_t) {} void gpio_lo(uint32_t) {} bool gpio_in(uint32_t) { return false; }
void pinMode(int_fast16_t, pin_mode_t) {} void lgfxPinMode(int_fast16_t, pin_mode_t) {}
} }
static void save(const char* name) {
    std::string p = std::string(name) + ".raw"; FILE* f = fopen(p.c_str(), "wb"); fwrite(screenPixels(), 2, 240 * 135, f); fclose(f);
}
CheckView check; uint16_t checkFine = 0b000101010011, checkBad = 1 << 10; uint64_t keysDown = 1ull << 30, keysSeen = 0xF0F3F00FFFFull;
const Remote REMOTE_KEYS[REMOTES] = {{"Just blink", 0, 0}, {"Samsung TV", 0, 2}, {"LG TV", 0, 1}, {"Sony TV", 0, 3}};
static void run(float seconds, float lean) { for (float t = 0; t < seconds; t += 0.02f) { water.lean = lean; water.step(0.02f); } }
// the loading picture some seconds in, the way it comes to that point on the device
static void load(const char* a, const char* b, float part, const char* d, const char* hint, float seconds = 3.1f) {
    loaderEnd(); water = {}; for (float t = 0; t < seconds; t += .033f) { fakeMillis += 33; paintProgress(a, b, part, d, hint, true); }
}
int main() {
    loaderBegin(); screenLook(0, false); screenBegin();
    List l; const char* n[][2] = {{"Bruce", "Wi-Fi, infrared, radio toolkit"}, {"Meshtastic", "LoRa chat"}, {"Dolphfine Chess", "Alone, with a friend, or puzzles"}, {"My old Evil", "Test your Wi-Fi security"}, {"Game Station", "NES, SNES, Game Boy, Sega"}, {"Ultimate Remote", "TV remote, 636 brands"}, {"Winamp", "MP3 player"}, {"Bitmap16", "Draw pixel art"}, {"Tamaputer", "Pet game"}, {"Sat Tracker", "See when the ISS flies over"}, {"Bus Pirate", "Talk to chips and wires"}, {"Something", "1.2 MB on your SD card"}};
    for (auto& r : n) l.rows.push_back({r[0], r[1], false, picFor(String(r[0]) + " " + r[1])});
    std::vector<FileItem> items; FileItem a; a.name = "Dolphfine"; a.folder = true; items.push_back(a); a.folder = false; a.name = "Bruce.bin"; a.size = 4300000; items.push_back(a); a.name = "notes.txt"; items.push_back(a);
    SetupView s; s.wifi = "My Wi-Fi"; s.bright = 2; s.look = 0; s.big = false; s.tween = 2; s.sound = 1; s.color = 1; s.dim = 0; s.autoStart = false; s.best = 92; s.update = "1.9 is here"; s.autoUpdate = s.desk = true;
    l.rows[2].pin = true; List g = l; g.tiles = true;
    water = {}; water.push(120, 10); paintSplash(0); save("splash0"); run(.2, 0); paintSplash(.25); save("splash1"); run(.2, 0); paintSplash(.5); save("splash1b"); run(.4, 0); paintSplash(1); save("splash2");
    water = {}; water.push(20, 5); run(.12, 0); paintApps(l, 0, 0, "Enter: start  Tab: more  > tabs", 62); save("apps"); for (int i : {4, 7, 10}) { l.sel = i; l.scroll = i; paintApps(l, 0, 0, "Enter: start  Tab: more  > tabs", 62); save(i == 4 ? "apps4" : i == 7 ? "apps7" : "apps10"); } l.sel = l.scroll = 0;
    paintApps(l, 0, 0, "", 62); paintMenu({"Start", "Get newest", "Show file", "Delete"}, 1, 1); save("menu");
    screenCharging = true; paintSetup(s, 0, 0, 3, 0, 62); paintSlide(.2f, 1); save("slide"); { List q = l; q.tiles = true; q.sel = q.scroll = 1; paintList(q, 2, 2, 0, "", 62); paintSlide(.3f, 1); save("slide_get"); FileItem z; z.name = "Bruce.bin"; std::vector<FileItem> zz{z}; q.sel = q.scroll = 0; paintExplorer(q, zz, "/", "", 1, 0, "", 62); paintSlide(.3f, -1); save("slide_expl"); } screenNews = true; paintSetup(s, SET_UPDATE, 11, 3, 0, 62); save("update"); screenNews = false; paintSetup(s, 5, 4, 3, 0, 62); save("setup5"); paintSetup(s, 9, 8, 3, 0, 62); save("setup9"); screenCharging = false;
    paintApps(l, 0, 0, "", 62); paintDive(.25f, "Bruce", WAVES); save("dive1"); paintDive(.9f, "Bruce", WAVES); save("dive2");
    l.sel = 1; l.scroll = 1; run(2, .15); finX = 120; List e = l; e.sel = 0; e.scroll = 0; paintExplorer(e, items, "/", "", 1, 0, "Enter: open  Tab: options", 62); save("explorer"); finX = -99;
    g.sel = g.scroll = 1; paintList(g, 2, 2, 0, "Type to search   < > tabs", 62); save("get_tilt");
    water = {}; paintSetup(s, 1, 0, 3, 0, 9); save("setup");
    leapT = .35; paintSetup(s, 1, 0, 3, 0, 62); paintLeap(); save("leap1"); leapT = 1.1; paintApps(l, 0, 0, "", 62); paintLeap(); save("leap2"); leapT = -1;
    paintCharging(37, 9.3); save("charge_flat"); run(3, .35); paintCharging(37, 9.3); save("charge_tilt"); run(.25, -.35); paintCharging(70, 13.5); save("charge_slosh");
    load("Bruce", "Downloading", .62f, "2.7 of 4.4 MB  9 s left", "Enter: play   esc: stop"); save("progress"); for (int i = 0; i < 6; i++) { load("Dolphfine Chess", "Copying", i * .2f, "12 s left", "Keep it switched on", 4.7f + i * .3f); save(("load" + std::to_string(i)).c_str()); }
    run(3, .1); paintMessage("That did not work", "The Wi-Fi is too far away. Go closer and try it again.", "Enter: ok"); save("message");
    paintInput("Name of the project", "lightskip/Dolph", "Enter: done   esc: back"); save("input");
    water = {}; paintCheckup(5, 1); save("check"); paintCheckup(0, .1f); save("check_in");
    auto part = [&](Part p, const char* n) { check.part = p; check.t = 1; paintPart(); save(n); check = CheckView(); };
    check.pick = 5; part(C_SCREEN, "c_screen"); part(C_KEYS, "c_keys"); check.pick = 4; part(C_LIGHT, "c_light"); check.hz = 440; part(C_SPEAKER, "c_speaker");
    for (int i = 0; i < 240; i++) check.wave[i] = 7000 * sinf(i * .2f) * sinf(i * .02f); check.loud = .5; part(C_MIC, "c_mic"); check.pick = 1; check.sent = .7f; part(C_IR, "c_ir");
    run(3, .3f); check.x = -.3f; check.y = .2f; check.z = .93f; part(C_MOTION, "c_motion"); water = {};
    check.state = 1; check.big = "32 GB card"; check.small = "Writes 1.2, reads 2.1 MB a second"; part(C_CARD, "c_card"); check.big = "14 networks"; for (int i = 1; i < 14; i++) check.air[i] = i * 37 % 100; part(C_WIFI, "c_wifi");
    check.state = 2; check.big = "No radio"; check.small = "Only with the LoRa cap on top"; part(C_RADIO, "c_radio");
    // the other looks, and big text: the screens you see most
    const char* letter = "Dolphfine reads text files now. Long lines go on in the next row, whole words stay together.\n\nUmlauts: \xC3\x84pfel, gr\xC3\xBC\xC3\x9F" "e.\nhttps://github.com/lightskip/Dolphfine/releases/latest/download\nLast line.";
    for (int k = 1; k < 8; k++) {
        int look = k % 4; bool big = k > 3; std::string pre = std::string(big ? "big" : "look") + char('0' + look) + "_"; auto keep = [&](const char* n) { save((pre + n).c_str()); };
        screenLook(look, big); s.look = look; s.big = big; water = {}; l.sel = l.scroll = 1; e.sel = e.scroll = 1; g.sel = g.scroll = 2;
        paintApps(l, 0, 0, "Enter: start  Tab: more  > tabs", 62); keep("apps"); paintExplorer(e, items, "/Dolphfine/saves", "Bruce.bin", 1, 0, "Enter: options   esc: up", 62); keep("explorer");
        paintList(g, 2, 2, 0, "Enter: download   < > tabs", 62); keep("get"); for (int i = 0; i < SETTINGS; i += 4) { paintSetup(s, i, constrain(i - 1, 0, SETTINGS - setupRows()), 3, 0, i ? 62 : 9); keep(("setup" + std::to_string(i)).c_str()); }
        paintApps(l, 0, 0, "", 62); paintMenu({"Start", "Keep on top", "Get newest", "Older versions", "Show as tiles", "Sort: last used", "Details", "Start fresh", "Show file", "Delete"}, 5, 1); keep("menu"); paintGrid(l, 0, 0, 0, "", 62); paintMenu({"Read", "Copy", "Cut"}, 0, 1); keep("menu2");
        l.sel = 5; l.rows[0].star = true; paintGrid(l, 0, 0, 0, "Enter: start", 62); keep("grid"); l.sel = 10; paintGrid(l, gridCols() == 4 ? 1 : 2, 0, 0, "Enter: start", 62); keep("grid2"); l.rows[0].star = false;
        load("Bruce", "Downloading", .62f, "2.7 of 4.4 MB  9 s left", "Enter: play   esc: stop"); keep("progress"); load("Dolphfine Chess 2.0", "Bringing back your files", .62f, "2.7 of 4.4 MB  9 s left", "esc: stop"); keep("progress2"); load("Bruce", "Looking for Wi-Fi", -1, "", "esc: stop"); keep("progress3"); paintMessage("Good to know", "To come back to Dolphfine, switch the Cardputer off and on again. Pull the cable first, or it stays on.", "Enter: yes   esc: no"); keep("message");
        paintInput("Password for My Wi-Fi", "lightskip/Dolph", "Enter: done   esc: back", true); keep("input"); int used = paintReader("notes.txt", letter, 0, strlen(letter)); keep("reader"); paintReader("notes.txt", letter + used, used, strlen(letter)); keep("reader2");
        paintCharging(37, 9.3); keep("charge"); paintDeskClock(1798797720); keep("desk"); paintDeskClock(0); keep("desk0"); paintCheckup(5, 1); keep("check"); paintSplash(1); keep("splash"); if (look == 3) { paintSplash(0); keep("s0"); paintSplash(.45f); keep("s1"); paintSplash(.75f); keep("s2"); paintSplash(2.6f); keep("s3"); for (int i = 0; i < 5; i++) { paintApps(l, 0, 0, "", 62); paintDive(.12f + i * .19f, "Bruce", WAVES); keep(("dive" + std::to_string(i)).c_str()); } l.sel = 2; l.scroll = 1.5f; paintApps(l, 0, 0, "Enter: start", 62); keep("glide"); paintApps(l, .4f, 0, "", 62); paintSlide(.3f, 1); keep("slide"); List q = l; q.search = true; q.head = "bru"; q.tiles = true; paintList(q, 0, 0, 0, "Enter: get  Tab: more  >: star", 62); keep("search"); leapT = .5f; paintSetup(s, 1, 0, 3, 0, 62); paintLeap(); keep("leap"); leapT = -1; for (int i = 0; i < 5; i++) { load("Dolphfine Chess", "Copying", i * .25f, "12 s left", "Keep it switched on", 1.2f + i * .9f); keep(("load" + std::to_string(i)).c_str()); } } paintWeb("192.168.1.20", "1234", "Same Wi-Fi needed", "esc: close the page"); keep("web");
        Game gm; gm.start(1); for (int i = 0; i < 90; i++) gm.step(.03f); paintGame(gm, "Bruce", 40, false); keep("game");
    }
    // without an SD card: the longest texts, in normal and big
    for (bool big : {false, true}) {
        screenLook(0, big); water = {}; const std::string pre = big ? "nocard_big_" : "nocard_"; int n = 0;
        List none; none.empty = "No SD card?\nOne app fits inside.\nEnter: get one."; paintApps(none, 0, 0, "Enter: go to Get", 62); save((pre + "apps").c_str());
        for (auto& m : std::vector<std::pair<const char*, const char*>>{
            {"Replace the app?", "Ultimate Remote and its settings will be gone. Only one app fits without an SD card."},
            {"Update to 1.10?", "M5Stack Cardputer Satellite Tracker 2 and its settings will be gone. Only one app fits without an SD card."},
            {"Ultimate Remote", "It came without an SD card, so there is no file. Get it once more to keep it on the card."},
            {"Version 1.9 is here", "Get it now?"},
            {"That did not work", "No SD card found. Push it in until it clicks. It has to be FAT32, not exFAT."}}) { paintMessage(m.first, m.second, "Enter: yes   esc: no"); save((pre + std::to_string(n++)).c_str()); }
    }
    screenLook(0, false);
    // numbers: nothing may get lost, nothing may explode, and it has to come to rest
    water = {}; float most = 0; for (int i = 0; i < 4000; i++) { if (i % 9 == 0 && i < 2000) water.push(i % 240, 12); water.lean = i < 2000 ? (i / 40 % 2 ? .6f : -.6f) : 0; water.step(.02f); for (float h : water.h) most = max(most, fabsf(h)); }
    float sum = 0; for (float h : water.h) sum += h; printf("highest %.0f px, lost %.3f, still moving %d\n", most, sum, water.moving());
    water = {}; water.push(20, 5); float t = 0; while (water.moving()) { water.lean = 0; water.step(.02f); t += .02f; } printf("a key press ripples for %.1f s\n", t);
}
