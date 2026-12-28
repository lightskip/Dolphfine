#include "check.h"
#include "install.h"
#include "job.h"
#include "motion.h"
#include "net.h"
#include "screen.h"
#include "sound.h"
#include <SD.h>

CheckView check; uint16_t checkFine = 0, checkBad = 0;
constexpr int PIN_IR = 44;
static HardwareSerial gps(1); static int gpsTry = 0; static uint32_t gpsAt = 0; static String gpsLine;
static uint32_t escSince = 0;

static void answer(bool ok, const String& big, const String& small) {
    check.state = ok ? 1 : 2; check.big = big; check.small = small;
    uint16_t bit = 1 << check.part; checkFine &= ~bit; checkBad &= ~bit;
    if (ok) checkFine |= bit; else if (check.part != C_RADIO && check.part != C_GPS) checkBad |= bit;      // no cap on top is not a fault
}

// ---------- infrared ----------

const Remote REMOTE_KEYS[REMOTES] = {{"Just blink", 0, 0}, {"Samsung TV", 0xE0E040BF, 2}, {"LG TV", 0x20DF10EF, 1}, {"Sony TV", 0xA90, 3}};
static void irSend(const Remote& r) {
    static rmt_data_t d[40]; int n = 0;
    auto add = [&](int on, int off) { d[n].level0 = 1; d[n].duration0 = on; d[n].level1 = 0; d[n].duration1 = off; n++; };
    if (!r.kind) for (int i = 0; i < 12; i++) add(30000, 30000);                            // long flashes, so a phone camera catches them
    else if (r.kind == 3) { add(2400, 600); for (int i = 11; i >= 0; i--) add(r.code >> i & 1 ? 1200 : 600, 600); }
    else { add(r.kind == 1 ? 9000 : 4500, 4500); for (int i = 31; i >= 0; i--) add(560, r.code >> i & 1 ? 1690 : 560); add(560, 560); }
    rmtSetCarrier(PIN_IR, true, false, r.kind == 3 ? 40000 : 38000, 0.33f);
    if (!r.kind) { if (rmtTransmitCompleted(PIN_IR)) rmtWriteAsync(PIN_IR, d, n); return; }      // takes 0.7 s, the picture goes on meanwhile
    for (int again = 0; again < (r.kind == 3 ? 3 : 1); again++) { rmtWrite(PIN_IR, d, n, RMT_WAIT_FOR_EVER); if (r.kind == 3) delay(25); }
}

// ---------- open, keys, close ----------

void checkOpen(Part p) {
    check = CheckView(); check.part = p; escSince = 0;
    if (p == C_KEYS) keysSeen = 0;
    if (p == C_SPEAKER) { check.hz = 440; soundTone(check.hz); }
    if (p == C_MIC && !soundEar(true)) answer(false, "No sound chip", "It does not answer");
    if (p == C_IR && !rmtInit(PIN_IR, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 1000000)) answer(false, "Not possible", "The light could not be started");
    if (p == C_RADIO) {
        String n = radioName();
        if (n.length()) answer(true, "Found", "The LoRa chip answers"); else answer(false, "No radio", "Only with the LoRa cap on top");
    }
    if (p == C_GPS) { gpsTry = 0; gpsAt = millis(); gpsLine = ""; gps.setRxBufferSize(512); gps.begin(115200, SERIAL_8N1, 15, -1); check.big = "Listening.."; check.small = "Part of the LoRa cap"; }
}
void checkClose() {
    if (check.part == C_SPEAKER) soundTone(0);
    if (check.part == C_MIC) soundEar(false);
    if (check.part == C_IR) { rmtDeinit(PIN_IR); pinMode(PIN_IR, OUTPUT); digitalWrite(PIN_IR, LOW); }
    if (check.part == C_GPS) gps.end();
}
bool checkKey(const Key& k) {
    int by = k.code == K_RIGHT || k.code == K_DOWN ? 1 : k.code == K_LEFT || k.code == K_UP ? -1 : 0;
    if (check.part == C_KEYS) return k.code != K_ESC || (keysDown & 1);                    // here esc is a key to test too: hold it
    if (k.code == K_ESC || k.code == K_DEL) return false;
    switch (check.part) {
    case C_SCREEN:
        if (k.code == K_ENTER || by > 0) check.pick++; else if (by < 0 && check.pick) check.pick--;
        if (check.pick > 5) { answer(true, "", ""); return false; }
        break;
    case C_LIGHT: check.pick = (check.pick + by + LIGHTS) % LIGHTS; if (by) answer(true, "", ""); break;
    case C_SPEAKER: check.hz = constrain(check.hz * powf(2, by / 6.0f), 110.0f, 7040.0f); check.sent = -9; if (k.code == K_ENTER) check.sent = check.t; soundTone(check.hz); answer(true, "", ""); break;
    case C_IR:
        check.pick = (check.pick + by + REMOTES) % REMOTES;
        if (k.code == K_ENTER) { check.sent = check.t; irSend(REMOTE_KEYS[check.pick]); answer(true, "", ""); }
        break;
    default: break;
    }
    return true;
}
uint32_t checkLight() { return LIGHT[(check.pick + 1) % LIGHTS].rgb; }

// ---------- what goes on by itself ----------

static void gpsStep() {
    static const struct { int pin, speed; } TRY[4] = {{15, 115200}, {15, 9600}, {13, 115200}, {13, 9600}};
    while (gps.available() > 0) {
        char ch = gps.read();
        if (ch != '\n') { if (gpsLine.length() < 100) gpsLine += ch; continue; }
        String s = gpsLine; gpsLine = ""; s.trim();
        if (s.length() < 8 || s[0] != '$' || s.indexOf('*') < 0) continue;                  // noise, or the wrong speed
        gpsAt = millis(); if (check.state != 1) answer(true, "GPS answers", "Go to a window to find satellites");
        auto part = [&](int n) { int a = 0; while (n-- && a >= 0) a = s.indexOf(',', a) + 1; int b = s.indexOf(',', a); return s.substring(a, b < 0 ? s.length() : b); };
        if (s.substring(3, 6) == "GGA") {
            int n = part(7).toInt();
            if (part(6).toInt() > 0) { check.big = "Found you"; check.small = String(n) + " satellites used"; }
            else if (n) check.small = String(n) + " satellites so far";
        }
    }
    if (check.state == 1 || millis() - gpsAt < 2200) return;
    if (++gpsTry >= 4) { if (!check.state) answer(false, "No GPS", "Only with the LoRa cap on top"); return; }
    gps.end(); gps.begin(TRY[gpsTry].speed, SERIAL_8N1, TRY[gpsTry].pin, -1); gpsLine = ""; gpsAt = millis();
}
void checkStep(float dt) {
    check.t += dt;
    switch (check.part) {
    case C_KEYS:
        if (keysDown & 1) { if (!escSince) escSince = millis(); if (millis() - escSince > 900) { Key k; k.code = K_ESC; keysInject(k); keysDown &= ~1ull; escSince = 0; } } else escSince = 0;
        if (keysSeen == (1ull << 56) - 1 && check.state != 1) answer(true, "", "");
        break;
    case C_SPEAKER:                                                                         // Enter: once up through everything it can play
        if (check.sent >= 0) { float u = (check.t - check.sent) / 2.5f; if (u > 1) { check.sent = -9; check.hz = 440; } else check.hz = 150 * powf(40, u); soundTone(check.hz); }
        break;
    case C_MIC: {
        static int16_t b[480]; int n = soundHear(b, 480); if (!n) break;
        int top = 0; for (int i = 0; i < n; i++) top = max(top, abs(b[i]));
        check.hz = top;
        check.loud += (min(1.0f, top / 12000.0f) - check.loud) * (top / 12000.0f > check.loud ? 0.6f : 0.08f);
        for (int i = 0; i < 240; i++) check.wave[i] = b[i * n / 240];
        if (check.loud > 0.15f) answer(true, "", "");
        break;
    }
    case C_MOTION:
        if (!motionRead(check.x, check.y, check.z)) { if (!check.state) answer(false, "No sensor", "It does not answer"); }
        else if (fabsf(check.x) > 0.35f) answer(true, "", "");
        break;
    case C_GPS: gpsStep(); break;
    default: break;
    }
}

// ---------- jobs ----------

bool checkCard() {
    constexpr const char* TEMP = "/Dolphfine/speed.tmp"; constexpr int BLOCK = 8192, BLOCKS = 128;       // 1 MB
    uint8_t* b = (uint8_t*)malloc(BLOCK); if (!b) return job.fail("Out of memory. Switch off and on.");
    uint32_t t[2] = {0, 0}; bool ok = true; job.step = "Writing"; job.total = BLOCK * BLOCKS * 2;
    for (int round = 0; round < 2 && ok; round++) {
        File f = SD.open(TEMP, round ? FILE_READ : FILE_WRITE); ok = f;
        if (round) job.step = "Reading";
        for (int i = 0; i < BLOCKS && ok && !job.cancel; i++) {
            if (!round) for (int k = 0; k < BLOCK; k++) b[k] = k * 7 + i;
            uint32_t from = micros();
            ok = (round ? f.read(b, BLOCK) : f.write(b, BLOCK)) == BLOCK; t[round] += micros() - from;
            if (round) for (int k = 0; k < BLOCK && ok; k++) ok = b[k] == (uint8_t)(k * 7 + i);
            job.done = job.done + BLOCK;
        }
        f.close();
    }
    SD.remove(TEMP); free(b);
    if (job.cancel) return false;
    if (!ok) answer(false, "Problem", "What came back is not what was written");
    else answer(true, String(SD.cardSize() / 1e9f, 0) + " GB card", "Writes " + String(1048576.0f / (t[0] + 1), 1) + ", reads " + String(1048576.0f / (t[1] + 1), 1) + " MB a second");
    return true;
}
bool checkAir() {
    int n = wifiAir(check.air);
    if (n > 0) answer(true, String(n) + (n == 1 ? " network" : " networks"), ""); else answer(false, "No networks", "Nothing with 2.4 GHz around here");
    return true;
}
