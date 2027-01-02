// Understanding a .bin file. Only the thinking is here, tools/charge_test/plan_test.cpp checks it on the PC.
#pragma once
#include <stdint.h>
#include <string.h>
#include <vector>
#include <algorithm>
using std::min;

constexpr uint32_t TABLE = 0x8000, NVS = 0x9000, NVS_SIZE = 0x5000, OTADATA = 0xE000;
constexpr uint32_t APP = 0x1A0000, FLASH_END = 0x800000, BLOCK = 0x10000, SECTOR = 0x1000;

struct __attribute__((packed)) Entry { uint16_t magic; uint8_t type, sub; uint32_t off, size; char label[16]; uint32_t flags; };
static_assert(sizeof(Entry) == 32);
struct DataPart { Entry e; uint32_t fileOff, fileLen; bool blank = false; };
constexpr size_t MOST_PARTS = 89;                         // the bootloader reads 96 lines: 5 of ours, these, the checksum and an empty one. One more and nothing starts
struct Plan { uint32_t appOff = 0, appLen = 0; std::vector<DataPart> data; };

// Where a .bin comes from: a file on the card, or a download that can only run forward without losing time (stream).
struct Source {
    uint32_t size = 0;
    bool stream = false;
    virtual bool read(uint32_t off, uint8_t* dst, uint32_t n) = 0;
    virtual bool finish() { return true; }
};

// Reads exactly n bytes, also when the connection breaks in between.
template<class Connection>
static bool receive(Connection& c, uint8_t* dst, uint32_t n) {
    int tries = 0;
    while (n && !c.cancelled()) {
        int k = c.pull(dst, n);
        if (k <= 0) {
            if (++tries > 6) return false;
            c.resume(tries);
            continue;
        }
        c.accept(dst, k);
        dst += k; n -= k; tries = 0;
    }
    return !n;
}

struct Image {
    uint32_t off, used = 0, erased = 0;
    uint8_t* buf;
    bool (*write)(Image&, uint32_t);
    bool take(Source& f, uint32_t n) {
        if (!write) { used += n; return true; }                            // only counting, makePlan() compares it with the file
        if (off > f.size || used > f.size - off || n > f.size - off - used || n > FLASH_END - APP - used) return false;
        while (n) {
            uint32_t k = min<uint32_t>(n, 4096);
            if (!f.read(off + used, buf, k) || !write(*this, k)) return false;
            used += k; n -= k;
        }
        return true;
    }
};

// Length of the program starting at im.off, 0 if there is none. With im.write it gets written on the way, in one go.
static uint32_t imageLength(Source& f, Image& im, bool& wrongChip) {
    auto h = im.buf;
    if (!f.read(im.off, h, 24) || h[0] != 0xE9 || !h[1] || h[1] > 16) return 0;
    if ((h[12] | h[13] << 8) != 9) { wrongChip = true; return 0; }
    int count = h[1], hash = h[23];
    if (im.write && !im.write(im, 24)) return 0;
    im.used = 24;
    while (count--) {
        uint32_t seg[2];
        if ((im.write && im.used > FLASH_END - APP - 8) || !f.read(im.off + im.used, im.buf, 8)) return 0;
        memcpy(seg, im.buf, 8);
        if (seg[1] > FLASH_END || (im.write && ((seg[1] & 3) || !im.write(im, 8)))) return 0;
        im.used += 8;
        if (!im.take(f, seg[1])) return 0;
    }
    uint32_t end = ((im.used + 16) & ~15u) + (hash ? 32 : 0);
    return im.take(f, end - im.used) ? end : 0;
}

static const char* makePlan(Source& f, Plan& p, uint8_t* buf, bool (*write)(Image&, uint32_t) = nullptr) {
    bool wrongChip = false;
    Entry e; std::vector<Entry> table;
    if (f.size > 0x9000) {
        for (int i = 0; i < 95; i++) {
            if (!f.read(TABLE + i * 32, (uint8_t*)&e, 32)) return "The file is incomplete.";
            if (e.magic != 0x50AA) break;
            table.push_back(e);
        }
    }
    // Two bytes of a plain program can look like a table. A real one has a program in it.
    if (std::none_of(table.begin(), table.end(), [](const Entry& t) { return t.type == 0; })) table.clear();
    // Full file: has its own table. Some also pack another launcher ("test" app, 0x20), so look at that last.
    for (bool launcherToo : {false, true}) for (auto& t : table) {
        if (t.type || p.appLen || (!launcherToo && t.sub == 0x20) || t.off > f.size - 24) continue;
        if (f.stream && t.off < 0x9000) continue;
        Image im{t.off, 0, 0, buf, write};
        p.appLen = imageLength(f, im, wrongChip); p.appOff = t.off;
        if (write && im.used && !p.appLen) return "The file is incomplete.";
    }
    bool full = p.appLen;
    if (f.stream && table.empty() && f.size > FLASH_END - APP) return "Too big for the Cardputer.";       // before the old app gets erased
    if (!full && f.size >= 24 && (!f.stream || table.empty())) {
        Image im{0, 0, 0, buf, write};
        p.appOff = 0; p.appLen = imageLength(f, im, wrongChip);
    }
    if (!p.appLen) return wrongChip ? "This file is for a different device." : "This is not a firmware file.";
    if (p.appOff + p.appLen > f.size) return "The file is incomplete. Download it again.";
    uint32_t next = APP + ((p.appLen + BLOCK - 1) & ~(BLOCK - 1));
    if (next > FLASH_END) return "Too big for the Cardputer.";
    uint32_t room = FLASH_END - next;

    if (full) {
        uint32_t want = 0; int biggest = -1;
        for (auto& t : table) {
            // nvs, otadata, phy and coredump (sub types 0..3) are ours or not needed
            if (t.type != 1 || strncmp(t.label, "dolph", 16) == 0 || (t.sub <= 3 && strncmp(t.label, "nvs", 16) == 0) || t.sub == 0 || t.sub == 1 || t.sub == 3) continue;
            if (t.size > FLASH_END * 4 || t.off > FLASH_END * 4 || p.data.size() >= MOST_PARTS) return "The file is broken. Download it again.";   // files for bigger chips are fine, they shrink
            uint32_t inFile = t.off < f.size ? min<uint32_t>(t.size, f.size - t.off) : 0;
            t.size = (t.size + SECTOR - 1) & ~(SECTOR - 1);
            p.data.push_back({t, t.off, inFile});
            want += t.size;
            if (biggest < 0 || t.size > p.data[biggest].e.size) biggest = p.data.size() - 1;
        }
        if (want > room) {                                                 // shrink the biggest file area
            auto& b = p.data[biggest];
            uint32_t over = want - room;
            if (over + 0x10000 > b.e.size) return "Too big for the Cardputer.";
            b.e.size -= over;
            if (b.fileLen > b.e.size) {
                if (f.stream) b.blank = true;
                else {
                    for (uint32_t i = 0; i < b.fileLen; i += 4096) {
                        size_t n = min<uint32_t>(4096, b.fileLen - i);
                        if (!f.read(b.fileOff + i, buf, n)) return "The file is incomplete.";
                        for (size_t k = 0; k < n; k++) if (buf[k] != 0xFF) return "Too big for the Cardputer.";
                    }
                    b.fileLen = 0;
                }
            }
        }
    } else if (room >= 0x20000) {
        Entry s{0x50AA, 1, 0x82, 0, min<uint32_t>(room, 0x100000), "spiffs", 0};
        p.data.push_back({s, 0, 0});
    }
    if (f.stream) {
        for (auto& a : p.data) for (auto& b : p.data) if (&a < &b && a.fileOff > b.fileOff) std::swap(a, b);      // in the order they come in
    }
    for (auto& d : p.data) { d.e.off = next; next += d.e.size; }
    return nullptr;
}

