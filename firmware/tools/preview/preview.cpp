// Draws the real screens on the PC, see preview.py.
#include "screen.h"
#include "water.h"
#include "check.h"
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
static void run(float seconds, float lean) { for (float t = 0; t < seconds; t += 0.02f) water.step(0.02f, lean); }
int main() {
    screenBegin();
    List l; const char* n[][2] = {{"Bruce", "Wi-Fi, infrared, radio toolkit"}, {"Meshtastic", "LoRa chat"}, {"Dolphfine Chess", "Alone, with a friend, or puzzles"}, {"My old Evil", "Test your Wi-Fi security"}, {"Game Station", "NES, SNES, Game Boy, Sega"}, {"Ultimate Remote", "TV remote, 636 brands"}, {"Winamp", "MP3 player"}, {"Bitmap16", "Draw pixel art"}, {"Tamaputer", "Pet game"}, {"Sat Tracker", "See when the ISS flies over"}, {"Bus Pirate", "Talk to chips and wires"}, {"Something", "1.2 MB on your SD card"}};
    for (auto& r : n) l.rows.push_back({r[0], r[1], false, picFor(String(r[0]) + " " + r[1])});
    std::vector<FileItem> items; FileItem a; a.name = "Dolphfine"; a.folder = true; items.push_back(a); a.folder = false; a.name = "Bruce.bin"; a.size = 4300000; items.push_back(a); a.name = "notes.txt"; items.push_back(a);
    SetupView s{"My Wi-Fi", 2, 1, true, false, 92, 2};
    water = {}; water.push(120, 10); paintSplash(0); save("splash0"); run(.2, 0); paintSplash(.25); save("splash1"); run(.4, 0); paintSplash(1); save("splash2");
    water = {}; water.push(20, 5); run(.12, 0); paintApps(l, 0, 0, "Enter: start  Tab: more  > tabs", 62); save("apps"); for (int i : {4, 7, 10}) { l.sel = i; l.scroll = i; paintApps(l, 0, 0, "Enter: start  Tab: more  > tabs", 62); save(i == 4 ? "apps4" : i == 7 ? "apps7" : "apps10"); } l.sel = l.scroll = 0;
    paintApps(l, 0, 0, "", 62); paintMenu({"Start", "Get newest", "Show file", "Delete"}, 1, 1); save("menu");
    screenCharging = true; paintSetup(s, 0, 0, 3, 0, 62); paintSlide(.2f, 1); save("slide"); paintSetup(s, 5, 4, 3, 0, 62); save("setup5"); paintSetup(s, 8, 6, 3, 0, 62); save("setup8"); screenCharging = false;
    paintApps(l, 0, 0, "", 62); paintDive(.25f, "Bruce", WAVES); save("dive1"); paintDive(.9f, "Bruce", WAVES); save("dive2");
    l.sel = 1; l.scroll = 1; run(2, .15); finX = 120; List e = l; e.sel = 0; e.scroll = 0; paintExplorer(e, items, "/", "", 1, 0, "Enter: open  Tab: options", 62); save("explorer"); finX = -99;
    paintList(l, 2, 2, 0, "Type to search   < > tabs", 62); save("get_tilt");
    water = {}; paintSetup(s, 1, 0, 3, 0, 9); save("setup");
    leapT = .35; paintSetup(s, 1, 0, 3, 0, 62); paintLeap(); save("leap1"); leapT = 1.1; paintApps(l, 0, 0, "", 62); paintLeap(); save("leap2"); leapT = -1;
    paintCharging(37, 9.3); save("charge_flat"); run(3, .35); paintCharging(37, 9.3); save("charge_tilt"); run(.25, -.35); paintCharging(70, 13.5); save("charge_slosh");
    paintProgress("Bruce", "Downloading", 2830000, 4564256, "Enter: play   esc: stop"); save("progress");
    run(3, .1); paintMessage("That did not work", "The Wi-Fi is too far away. Go closer and try it again.", "Enter: ok"); save("message");
    paintInput("Name of the project", "lightskip/Dolph", "Enter: done   esc: back"); save("input");
    water = {}; paintCheckup(5, 1); save("check"); paintCheckup(0, .1f); save("check_in");
    auto part = [&](Part p, const char* n) { check.part = p; check.t = 1; paintPart(); save(n); check = CheckView(); };
    check.pick = 5; part(C_SCREEN, "c_screen"); part(C_KEYS, "c_keys"); check.pick = 4; part(C_LIGHT, "c_light"); check.hz = 440; part(C_SPEAKER, "c_speaker");
    for (int i = 0; i < 240; i++) check.wave[i] = 7000 * sinf(i * .2f) * sinf(i * .02f); check.loud = .5; part(C_MIC, "c_mic"); check.pick = 1; check.sent = .7f; part(C_IR, "c_ir");
    run(3, .3f); check.x = -.3f; check.y = .2f; check.z = .93f; part(C_MOTION, "c_motion"); water = {};
    check.state = 1; check.big = "32 GB card"; check.small = "Writes 1.2, reads 2.1 MB a second"; part(C_CARD, "c_card"); check.big = "14 networks"; for (int i = 1; i < 14; i++) check.air[i] = i * 37 % 100; part(C_WIFI, "c_wifi");
    check.state = 2; check.big = "No radio"; check.small = "Only with the LoRa cap on top"; part(C_RADIO, "c_radio");
    // numbers: nothing may get lost, nothing may explode, and it has to come to rest
    water = {}; float most = 0; for (int i = 0; i < 4000; i++) { if (i % 9 == 0 && i < 2000) water.push(i % 240, 12); water.step(.02f, i < 2000 ? (i / 40 % 2 ? .6f : -.6f) : 0); for (float h : water.h) most = max(most, fabsf(h)); }
    float sum = 0; for (float h : water.h) sum += h; printf("highest %.0f px, lost %.3f, still moving %d\n", most, sum, water.moving());
    water = {}; water.push(20, 5); float t = 0; while (water.moving()) { water.step(.02f, 0); t += .02f; } printf("a key press ripples for %.1f s\n", t);
}
