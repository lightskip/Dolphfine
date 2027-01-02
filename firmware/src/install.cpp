// Copies a firmware from the SD card into the Cardputer and starts it.
//
// Memory:  [bootloader][table][nvs][otadata][ Dolphfine ][dolph][ firmware ][ its files ]
//
// 1. Save the settings of the firmware that is in there now to the SD card.
// 2. Copy the new firmware, then its files (or the saved ones from last time).
// 3. Check the copy. 4. Write the table. 5. Point otadata at it and restart.
//
// Dolphfine itself is never touched, and otadata stays blank until the very end.
// So if the battery dies half way, you just end up back in Dolphfine.
// Without a card the same happens straight from the download, only that there is nowhere to save the old settings.
#include "install.h"
#include "files.h"
#include "job.h"
#include "loader.h"
#include "plan.h"
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <esp_flash.h>
#include <esp_flash_internal.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_rom_crc.h>
#include <esp_rom_md5.h>
#include <nvs_flash.h>
#include <vector>

extern Preferences prefs;

static uint8_t* buf = nullptr;                   // one 64 KB block is too much RAM, 16 KB is plenty
static uint32_t BUF = 0x4000;
static SPIClass sdSpi(FSPI);

bool sdBegin() {
    // The LoRa cap shares these wires with the SD card. Pin 5 high = "radio, stay quiet".
    pinMode(5, OUTPUT); digitalWrite(5, HIGH);
    SD.end();
    sdSpi.begin(40, 39, 14, 12);
    if (!SD.begin(12, sdSpi, 25000000, "/sd", 6) && !SD.begin(12, sdSpi, 10000000, "/sd", 6) && !SD.begin(12, sdSpi, 4000000, "/sd", 6)) return false;
    SD.mkdir(DIR); SD.mkdir(SAVES);
    return true;
}

String radioName() {                             // asks the radio for its name, then sends it back to sleep
    pinMode(3, OUTPUT); digitalWrite(3, LOW); delay(2); digitalWrite(3, HIGH);
    pinMode(6, INPUT_PULLUP); for (int i = 0; i < 50 && digitalRead(6); i++) delay(1);
    if (digitalRead(6)) return "";               // nobody there, or it never gets ready
    char n[17] = {}; static const uint8_t ASK[4] = {0x1D, 0x03, 0x20, 0x00};
    sdSpi.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
    digitalWrite(5, LOW); for (uint8_t a : ASK) sdSpi.transfer(a); for (int i = 0; i < 16; i++) n[i] = sdSpi.transfer(0); digitalWrite(5, HIGH);
    delayMicroseconds(100);
    digitalWrite(5, LOW); sdSpi.transfer(0x84); sdSpi.transfer(0); digitalWrite(5, HIGH);
    sdSpi.endTransaction();
    return strncmp(n, "SX12", 4) ? String() : String(n).substring(0, 6);
}

String saveName(const String& path) {
    String n = path.substring(path.lastIndexOf('/') + 1);
    if (n.endsWith(".bin")) n.remove(n.length() - 4);
    return n;
}

static String signature(const String& path) {
    File f = SD.open(path);
    return f ? path + "|" + f.size() + "|" + (uint32_t)f.getLastWrite() : String();
}
bool somethingLoaded() {
    uint8_t m = 0; Entry e{};
    esp_flash_read(nullptr, &m, APP, 1);
    for (int i = 0; i < 16 && !(e.type == 0 && e.off == APP); i++) esp_flash_read(nullptr, &e, TABLE + i * 32, 32);
    return m == 0xE9 && e.magic == 0x50AA && e.off == APP && prefs.getString("loaded").length();
}
bool isLoaded(const String& path) { return somethingLoaded() && prefs.getString("loaded") == signature(path); }

String loadedPath() {
    if (!somethingLoaded()) return String();
    String s = prefs.getString("loaded"); return s.substring(0, s.indexOf('|'));
}
void firmwareMoved(const String& from, const String& to) {
    for (const char* file : {PINS, RECENT}) {                       // still on top under its new name
        auto v = linesRead(file); bool hit = false;
        for (auto& p : v) if (p.equalsIgnoreCase(from)) { p = to; hit = true; }
        if (hit) linesWrite(file, v);
    }
    String a = saveName(from), b = saveName(to), s = prefs.getString("loaded");
    if (a != b && SD.exists(String(SAVES) + "/" + a) && !SD.exists(String(SAVES) + "/" + b)) SD.rename(String(SAVES) + "/" + a, String(SAVES) + "/" + b);
    if (!s.startsWith(from + "|")) return;
    prefs.putString("loaded", to + s.substring(from.length()));
    prefs.putString("name", b);
}

// ---------- understanding a .bin file ----------

struct Card : Source {
    File& f; uint32_t at = UINT32_MAX;
    Card(File& file) : f(file) { size = f.size(); }
    bool read(uint32_t off, uint8_t* dst, uint32_t n) override {
        if (off != at && !f.seek(off)) return false;
        bool ok = f.read(dst, n) == n; at = ok ? off + n : UINT32_MAX; return ok;
    }
};

// ---------- flash helpers ----------

// A slow SD card can keep us busy for seconds. The chip restarts when one core never gets a break, so take one now and then.
static void breathe() { static uint32_t at = 0; if (millis() - at > 250) { delay(2); at = millis(); } }

static bool blank(uint32_t off, uint32_t len) {
    for (uint32_t i = 0; i < len; i += BUF) {
        uint32_t n = min(BUF, len - i); breathe();
        if (esp_flash_read(nullptr, buf, off + i, n)) return false;
        for (uint32_t k = 0; k < n / 4; k++) if (((uint32_t*)buf)[k] != 0xFFFFFFFF) return false;
    }
    return true;
}
static bool erase(uint32_t off, uint32_t len) {
    for (uint32_t i = 0; i < len;) {
        if (job.cancel) return false;
        uint32_t a = off + i, n = (a % BLOCK == 0 && len - i >= BLOCK) ? BLOCK : SECTOR;
        if (!blank(a, n) && !loaderErase(a, n)) return job.fail("Internal memory error (erase).");
        i += n; job.done = job.done + n / 4;
    }
    return true;
}
// Erases `area` bytes at `off`, then copies `len` bytes from the file there.
static bool copyIn(Source& f, uint32_t from, uint32_t len, uint32_t off, uint32_t area) {
    if (!erase(off, area)) return false;
    uint32_t block = f.stream ? 4096 : BUF;
    for (uint32_t i = 0; i < len; i += block) {
        uint32_t n = min(block, len - i); breathe();
        if (!f.read(from + i, buf, n)) return f.stream ? false : job.fail("Could not read the SD card.");
        for (uint32_t k = n; k & 3; k++) buf[k] = 0xFF;
        if (esp_flash_write(nullptr, buf, off + i, (n + 3) & ~3u)) return job.fail("Internal memory error (write).");
        job.done = job.done + n;
    }
    return true;
}
static bool copyOut(uint32_t off, uint32_t size, const String& path) {
    uint32_t used = size;                                                  // don't store the empty end
    while (used && blank(off + used - SECTOR, SECTOR)) used -= SECTOR;
    String tmp = path + ".tmp";
    File f = SD.open(tmp, FILE_WRITE);
    if (!f) return job.fail("Could not write to the SD card.");
    for (uint32_t i = 0; i < used; i += BUF) {
        uint32_t n = min(BUF, used - i); job.done = job.done + n; breathe();
        if (esp_flash_read(nullptr, buf, off + i, n) || f.write(buf, n) != n) {
            f.close(); SD.remove(tmp); return job.fail("SD card is full or broken.");
        }
    }
    f.close(); SD.remove(path);
    return SD.rename(tmp, path) || job.fail("Could not write to the SD card.");
}
// The size is part of the name: saved files only fit back into an area of the same size.
static String savePath(const String& name, const Entry& e) {
    char label[17] = {}; memcpy(label, e.label, 16);
    for (char* c = label; *c; c++) if (!isalnum((uint8_t)*c) && *c != '_' && *c != '-') *c = '_';   // it becomes a file name
    return String(SAVES) + "/" + name + "/" + label + "-" + String(e.size / 1024) + "k.sav";
}

// An app gets the same room for its files as last time, if that is possible. Otherwise they could not come back.
static void keepSizes(Plan& p, const String& name) {
    std::vector<FileItem> saved; if (!filesList(String(SAVES) + "/" + name, saved)) return;
    for (auto& d : p.data) {
        if (SD.exists(savePath(name, d.e))) continue;
        String full = savePath(name, d.e), start = full.substring(full.lastIndexOf('/') + 1); start.remove(start.lastIndexOf('-') + 1);
        uint32_t end = p.data.back().e.off + p.data.back().e.size, best = 0;
        for (auto& s : saved) if (s.name.startsWith(start) && s.name.endsWith("k.sav")) {
            uint32_t size = strtoul(s.name.c_str() + start.length(), nullptr, 10) * 1024;
            if (size > best && size % SECTOR == 0 && size >= d.fileLen && end - d.e.size + size <= FLASH_END) best = size;
        }
        if (!best) continue;
        d.e.size = best;
        uint32_t next = p.data[0].e.off; for (auto& x : p.data) { x.e.off = next; next += x.e.size; }
    }
}

static bool saveCurrent() {
    String old = prefs.getString("name");
    if (!somethingLoaded() || !old.length()) return true;
    job.step = "Saving your settings";
    SD.mkdir(String(SAVES) + "/" + old);
    if (!copyOut(NVS, NVS_SIZE, String(SAVES) + "/" + old + "/settings.sav")) return false;
    Entry e; uint32_t before = 0;
    for (bool count : {true, false}) for (int i = 0; i < 95; i++) {          // first look how much it is, then save
        esp_flash_read(nullptr, &e, TABLE + i * 32, 32);
        if (e.magic != 0x50AA) break;
        if (e.type != 1 || e.off < APP) continue;
        if (count) { job.total = job.total + e.size; continue; }
        if (!copyOut(e.off, e.size, savePath(old, e))) return false;
        before += e.size; job.done = before;
    }
    return true;
}

static bool writeTable(const Plan& p) {
    uint8_t* t = buf; memset(t, 0xFF, SECTOR);
    std::vector<Entry> all = {
        {0x50AA, 1, 0x02, NVS, NVS_SIZE, "nvs", 0},
        {0x50AA, 1, 0x00, OTADATA, 0x2000, "otadata", 0},
        {0x50AA, 0, 0x00, 0x10000, 0x18C000, "launcher", 0},
        {0x50AA, 1, 0x02, 0x19C000, 0x4000, "dolph", 0},
        {0x50AA, 0, 0x10, APP, (p.appLen + BLOCK - 1) & ~(BLOCK - 1), "app0", 0},
    };
    for (auto& d : p.data) all.push_back(d.e);
    size_t n = all.size() * 32;
    if (n > 94 * 32) return job.fail("Internal memory error (table).");       // the bootloader would refuse it, and then nothing starts
    memcpy(t, all.data(), n);
    md5_context_t c; esp_rom_md5_init(&c); esp_rom_md5_update(&c, t, n);
    t[n] = t[n + 1] = 0xEB; esp_rom_md5_final(t + n + 16, &c);

    auto there = [t] {                                                     // is it in the flash like this?
        uint8_t now[256];
        for (uint32_t i = 0; i < SECTOR; i += sizeof now) if (esp_flash_read(nullptr, now, TABLE + i, sizeof now) || memcmp(now, t + i, sizeof now)) return false;
        return true;
    };
    if (there()) return true;
    for (int tries = 0; tries < 3; tries++) {
        esp_flash_erase_region(nullptr, TABLE, SECTOR);
        esp_flash_write(nullptr, t, TABLE, SECTOR);
        if (there()) return true;
    }
    return job.fail("Internal memory error (table).");
}

[[noreturn]] void startLoadedFirmware() {
    struct { uint32_t seq; uint8_t label[20]; uint32_t state, crc; } s;
    memset(&s, 0xFF, sizeof s);
    s.seq = 1;                                                             // 1 = first app slot
    s.crc = esp_rom_crc32_le(UINT32_MAX, (uint8_t*)&s.seq, 4);
    esp_flash_erase_region(nullptr, OTADATA, 0x2000);
    esp_flash_write(nullptr, &s, OTADATA, sizeof s);
    prefs.end(); SD.end();
    esp_restart();
}

// A download gets written while its plan is being made, because nothing can be read twice.
static bool writeImage(Image& im, uint32_t n) {
    if (!im.used) {                                                        // from here on the old app is gone
        prefs.remove("loaded");
        if (prefs.isKey("loaded") || esp_flash_erase_region(nullptr, OTADATA, 0x2000)) return job.fail("Internal memory error (erase).");
    }
    for (; im.erased < im.used + n; im.erased += BLOCK) if (!loaderErase(APP + im.erased, BLOCK)) return job.fail("Internal memory error (erase).");
    breathe(); job.done = job.done + n;
    return !esp_flash_write(nullptr, im.buf, APP + im.used, n) || job.fail("Internal memory error (write).");
}

static bool install(Source& f, const String& path) {
    Plan p;
    if (!f.stream) job.step = "Checking the file";
    esp_flash_set_dangerous_write_protection(esp_flash_default_chip, false);   // allows writing the table
    if (auto error = makePlan(f, p, buf, f.stream ? writeImage : nullptr)) return !job.cancel && !job.error.length() && job.fail(error);
    String sig = f.stream ? path : signature(path), name = saveName(path), nvsSave = String(SAVES) + "/" + name + "/settings.sav";
    uint32_t appArea = (p.appLen + BLOCK - 1) & ~(BLOCK - 1), rest = NVS_SIZE / 4;
    if (!f.stream) {
        keepSizes(p, name);
        WiFi.mode(WIFI_OFF);
        nvs_flash_deinit();
        if (!saveCurrent()) return false;
    }
    for (auto& d : p.data) rest += d.e.size / 4 + d.fileLen;
    job.done = f.stream ? p.appLen : 0; job.total = (f.stream ? 0 : appArea / 4) + p.appLen + rest;
    if (!f.stream) {
        job.step = "Copying";
        prefs.remove("loaded");
        esp_flash_erase_region(nullptr, OTADATA, 0x2000);
        if (!copyIn(f, p.appOff, p.appLen, APP, appArea)) return false;
    }

    esp_partition_pos_t pos{APP, appArea}; esp_image_metadata_t meta{};
    if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta)) return job.fail("The copy is damaged. Download the firmware again.");

    for (auto& d : p.data) {
        if (d.blank) {                                                     // did not fit: only fine when it is empty
            for (uint32_t i = 0, n; i < d.fileLen; i += n) {
                n = min<uint32_t>(4096, d.fileLen - i); breathe();
                if (!f.read(d.fileOff + i, buf, n)) return false;
                for (uint32_t k = 0; k < n; k++) if (buf[k] != 0xFF) return job.fail("Too big for the Cardputer.");
            }
            d.fileLen = 0;
        }
        File s = f.stream ? File() : SD.open(savePath(name, d.e));
        if (s && s.size() <= d.e.size) { job.step = "Bringing back your files"; Card saved(s); if (!copyIn(saved, 0, s.size(), d.e.off, d.e.size)) return false; }
        else if (!copyIn(f, d.fileOff, d.fileLen, d.e.off, d.e.size)) return false;
    }
    if (!f.finish()) return false;
    job.sealed = true;                                                     // from here on it can not be stopped any more
    if (job.cancel) return false;
    if (f.stream) { WiFi.mode(WIFI_OFF); nvs_flash_deinit(); }              // it needed Wi-Fi until now, and Wi-Fi needs nvs
    File s = !f.stream && SD.exists(nvsSave) ? SD.open(nvsSave) : File();
    Card saved(s);
    if (!copyIn(saved, 0, s ? min<uint32_t>(s.size(), NVS_SIZE) : 0, NVS, NVS_SIZE)) return false;
    if (!writeTable(p)) return false;
    prefs.putString("name", name);
    prefs.putString("loaded", sig);
    job.done = job.total;
    return true;
}

// ---------- a new Dolphfine moves in ----------
// The new version gets copied into the place for apps and started from there, like any app. It sees that, copies
// itself over the old one and restarts. If the power goes away in the middle, the old place is broken, so the
// bootloader starts the one in the app place again and it simply tries once more.

constexpr uint32_t HOME = 0x10000, HOME_SIZE = 0x18C000;
bool isGuest() { return esp_ota_get_running_partition()->address == APP; }
void goHome() { esp_flash_erase_region(nullptr, OTADATA, 0x2000); prefs.end(); SD.end(); esp_restart(); }
bool moveIn() {
    job.step = "Moving in";
    esp_partition_pos_t here{APP, HOME_SIZE}, home{HOME, HOME_SIZE}; esp_image_metadata_t meta{};
    if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &here, &meta)) return job.fail("The update is damaged.");
    uint32_t len = (meta.image_len + SECTOR - 1) & ~(SECTOR - 1);
    if (len > HOME_SIZE) return job.fail("The update is too big.");
    buf = (uint8_t*)heap_caps_malloc(BUF, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (!buf) return job.fail("Out of memory. Switch off and on.");
    esp_flash_set_dangerous_write_protection(esp_flash_default_chip, false);
    bool ok = false;
    for (int tries = 0; tries < 3 && !ok; tries++) {
        job.done = 0; job.total = len;
        ok = true;
        for (uint32_t i = 0; ok && i < len; i += BUF) {
            uint32_t n = min(BUF, len - i); breathe();
            ok = loaderErase(HOME + i, n) && !esp_flash_read(nullptr, buf, APP + i, n) && !esp_flash_write(nullptr, buf, HOME + i, n);
            job.done = i + n;
        }
        ok = ok && !esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &home, &meta);
    }
    free(buf); buf = nullptr;
    if (!ok) return job.fail("The copy did not work. Switch off and on, it tries again.");
    prefs.remove("loaded"); prefs.remove("name");                          // the app place is free again
    if (SD.exists(UPDATE_FILE)) SD.remove(UPDATE_FILE);
    esp_flash_erase_region(nullptr, OTADATA, 0x2000);
    return true;
}

bool startFresh(const String& path) {
    String dir = String(SAVES) + "/" + saveName(path);
    if (prefs.getString("name") == saveName(path)) { prefs.remove("loaded"); prefs.remove("name"); }      // or its settings would be saved again
    return !SD.exists(dir) || filesDelete(dir);
}

bool installSource(Source& f, const String& path) {
    if (isGuest()) return job.fail("Switch off and on first.");        // we run from the place for apps, this would erase us
    BUF = f.stream ? 4096 : 16384;                                     // a download needs the memory itself
    buf = (uint8_t*)heap_caps_malloc(BUF, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (!buf) { BUF = 16384; return job.fail("Out of memory. Switch off and on."); }
    bool ok = install(f, path);
    if (!ok) nvs_flash_init();                                         // Wi-Fi needs it after a failed copy
    free(buf); buf = nullptr; BUF = 16384;
    return ok;
}

bool installFirmware(const String& path) {
    File f = SD.open(path);
    if (!f) return job.fail("File not found on the SD card.");
    Card card(f);
    return installSource(card, path);
}
