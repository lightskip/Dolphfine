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
#include "install.h"
#include "files.h"
#include "job.h"
#include "loader.h"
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

constexpr uint32_t TABLE = 0x8000, NVS = 0x9000, NVS_SIZE = 0x5000, OTADATA = 0xE000;
constexpr uint32_t APP = 0x1A0000, FLASH_END = 0x800000, BLOCK = 0x10000, SECTOR = 0x1000;

struct __attribute__((packed)) Entry { uint16_t magic; uint8_t type, sub; uint32_t off, size; char label[16]; uint32_t flags; };
static_assert(sizeof(Entry) == 32);
struct DataPart { Entry e; uint32_t fileOff, fileLen; };
struct Plan { uint32_t appOff = 0, appLen = 0; std::vector<DataPart> data; };

static uint8_t* buf = nullptr;                   // one 64 KB block is too much RAM, 16 KB is plenty
constexpr uint32_t BUF = 0x4000;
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

// Length of the program starting at `off`, 0 if there is none. wrongChip is set for other devices.
static uint32_t imageLength(File& f, uint32_t off, bool& wrongChip) {
    uint8_t h[24];
    if (!f.seek(off) || f.read(h, 24) != 24 || h[0] != 0xE9 || h[1] == 0 || h[1] > 16) return 0;
    if ((h[12] | h[13] << 8) != 9) { wrongChip = true; return 0; }          // 9 = ESP32-S3
    uint32_t pos = off + 24;
    for (int i = 0; i < h[1]; i++) {
        uint32_t s[2];
        if (!f.seek(pos) || f.read((uint8_t*)s, 8) != 8 || s[1] > FLASH_END) return 0;
        pos += 8 + s[1];
    }
    uint32_t len = ((pos - off) + 16) & ~15u;                               // checksum, padded to 16
    return len + (h[23] ? 32 : 0);
}

static bool makePlan(File& f, Plan& p) {
    bool wrongChip = false;
    Entry e; std::vector<Entry> table;
    if (f.size() > 0x9000) {
        for (int i = 0; i < 95; i++) {
            f.seek(TABLE + i * 32);
            if (f.read((uint8_t*)&e, 32) != 32 || e.magic != 0x50AA) break;
            table.push_back(e);
        }
    }
    // Full file: has its own table. Some also pack another launcher ("test" app, 0x20), so look at that last.
    for (bool launcherToo : {false, true}) for (auto& t : table) {
        if (t.type == 0 && !p.appLen && (launcherToo || t.sub != 0x20)) { p.appLen = imageLength(f, t.off, wrongChip); p.appOff = t.off; }
    }
    bool full = p.appLen;
    if (!full) { p.appOff = 0; p.appLen = imageLength(f, 0, wrongChip); }  // plain program
    if (!p.appLen) return job.fail(wrongChip ? "This file is for a different device." : "This is not a firmware file.");
    if (p.appOff + p.appLen > f.size()) return job.fail("The file is incomplete. Download it again.");

    uint32_t next = APP + ((p.appLen + BLOCK - 1) & ~(BLOCK - 1));
    if (next > FLASH_END) return job.fail("Too big for the Cardputer.");
    uint32_t room = FLASH_END - next;

    if (full) {
        uint32_t want = 0; int biggest = -1;
        for (auto& t : table) {
            // nvs, otadata, phy and coredump (sub types 0..3) are ours or not needed
            if (t.type != 1 || strncmp(t.label, "dolph", 16) == 0 || (t.sub <= 3 && strncmp(t.label, "nvs", 16) == 0) || t.sub == 0 || t.sub == 1 || t.sub == 3) continue;
            uint32_t inFile = t.off < f.size() ? min<uint32_t>(t.size, f.size() - t.off) : 0;
            t.size = (t.size + SECTOR - 1) & ~(SECTOR - 1);
            p.data.push_back({t, t.off, inFile});
            want += t.size;
            if (biggest < 0 || t.size > p.data[biggest].e.size) biggest = p.data.size() - 1;
        }
        if (want > room) {                                                 // shrink the biggest file area
            auto& b = p.data[biggest];
            uint32_t over = want - room;
            if (over + 0x10000 > b.e.size) return job.fail("Too big for the Cardputer.");
            b.e.size -= over;
            if (b.fileLen > b.e.size) {
                f.seek(b.fileOff);                                         // packed files can't be cut, blank can
                for (uint32_t i = 0; i < b.fileLen; i += BUF) {
                    size_t n = f.read(buf, min(BUF, b.fileLen - i));
                    for (size_t k = 0; k < n; k++) if (buf[k] != 0xFF) return job.fail("Too big for the Cardputer.");
                }
                b.fileLen = 0;
            }
        }
    } else if (room >= 0x20000) {
        Entry s{0x50AA, 1, 0x82, 0, min<uint32_t>(room, 0x100000), "spiffs", 0};
        p.data.push_back({s, 0, 0});
    }
    for (auto& d : p.data) { d.e.off = next; next += d.e.size; }
    return true;
}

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
        uint32_t a = off + i, n = (a % BLOCK == 0 && len - i >= BLOCK) ? BLOCK : SECTOR;
        if (!blank(a, n) && !loaderErase(a, n)) return job.fail("Internal memory error (erase).");
        i += n; job.done = job.done + n / 4;
    }
    return true;
}
// Erases `area` bytes at `off`, then copies `len` bytes from the file there.
static bool copyIn(File& f, uint32_t from, uint32_t len, uint32_t off, uint32_t area) {
    if (!erase(off, area)) return false;
    if (len && !f.seek(from)) return job.fail("Could not read the SD card.");
    for (uint32_t i = 0; i < len; i += BUF) {
        uint32_t n = min(BUF, len - i); breathe();
        if (f.read(buf, n) != n) return job.fail("Could not read the SD card.");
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
    memcpy(t, all.data(), n);
    md5_context_t c; esp_rom_md5_init(&c); esp_rom_md5_update(&c, t, n);
    t[n] = t[n + 1] = 0xEB; esp_rom_md5_final(t + n + 16, &c);

    uint8_t* now = t + SECTOR;
    esp_flash_read(nullptr, now, TABLE, SECTOR);
    if (memcmp(now, t, SECTOR) == 0) return true;
    for (int tries = 0; tries < 3; tries++) {
        esp_flash_erase_region(nullptr, TABLE, SECTOR);
        esp_flash_write(nullptr, t, TABLE, SECTOR);
        esp_flash_read(nullptr, now, TABLE, SECTOR);
        if (memcmp(now, t, SECTOR) == 0) return true;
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

static bool install(const String& path) {
    File f = SD.open(path);
    if (!f) return job.fail("File not found on the SD card.");
    Plan p;
    job.step = "Checking the file";
    if (!makePlan(f, p)) return false;
    String sig = signature(path), name = saveName(path), nvsSave = String(SAVES) + "/" + name + "/settings.sav";

    keepSizes(p, name);

    WiFi.mode(WIFI_OFF);
    nvs_flash_deinit();
    esp_flash_set_dangerous_write_protection(esp_flash_default_chip, false);   // allows writing the table
    if (!saveCurrent()) return false;

    uint32_t appArea = (p.appLen + BLOCK - 1) & ~(BLOCK - 1), total = appArea / 4 + p.appLen;
    for (auto& d : p.data) total += d.e.size / 4 + d.fileLen;
    job.done = 0; job.total = total;

    job.step = "Copying";
    prefs.remove("loaded");
    esp_flash_erase_region(nullptr, OTADATA, 0x2000);
    if (!copyIn(f, p.appOff, p.appLen, APP, appArea)) return false;

    esp_partition_pos_t pos{APP, appArea}; esp_image_metadata_t meta{};
    if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta)) return job.fail("The copy is damaged. Download the firmware again.");

    for (auto& d : p.data) {
        File s = SD.open(savePath(name, d.e));
        if (s && s.size() <= d.e.size) { job.step = "Bringing back your files"; if (!copyIn(s, 0, s.size(), d.e.off, d.e.size)) return false; }
        else if (!copyIn(f, d.fileOff, d.fileLen, d.e.off, d.e.size)) return false;
    }
    File s = SD.exists(nvsSave) ? SD.open(nvsSave) : File();
    if (!copyIn(s, 0, s ? min<uint32_t>(s.size(), NVS_SIZE) : 0, NVS, NVS_SIZE)) return false;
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

bool installFirmware(const String& path) {
    if (isGuest()) return job.fail("Switch off and on first.");        // we run from the place for apps, this would erase us
    buf = (uint8_t*)heap_caps_malloc(BUF, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (!buf) return job.fail("Out of memory. Switch off and on.");
    bool ok = install(path);
    if (!ok) nvs_flash_init();                                         // it was closed for the copying, and Wi-Fi does not work without it
    free(buf); buf = nullptr;
    return ok;
}
