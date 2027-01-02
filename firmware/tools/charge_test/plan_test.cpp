#undef NDEBUG                                            // some compilers switch assert() off when they optimise, then everything "passes"
#include "../../src/plan.h"
#include <cassert>
#include <cstdio>

struct Test : Source {
    std::vector<uint8_t> bytes;
    uint32_t pos = 0, cut = 0, resumed = 0;
    bool cancelled() { return false; }
    void resume(int) { resumed = pos; cut = 0; }
    void accept(uint8_t*, int n) { pos += n; }
    int pull(uint8_t* dst, uint32_t n) {
        if (cut && pos == cut) return -1;
        if (cut && pos < cut) n = min(n, cut - pos);
        memcpy(dst, bytes.data() + pos, n);
        return n;
    }
    bool read(uint32_t off, uint8_t* dst, uint32_t n) override {
        if (off > size || n > size - off) return false;
        pos = off;
        return receive(*this, dst, n);
    }
};

static std::vector<uint8_t> copy;
static bool write(Image& im, uint32_t n) {
    copy.insert(copy.end(), im.buf, im.buf + n);
    return true;
}
static bool plan(Test& f, Plan& p) {
    uint8_t buf[4096];
    copy.clear();
    f.size = f.bytes.size();
    return !makePlan(f, p, buf, f.stream ? write : nullptr);
}
int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        Test image;
        FILE* file = fopen(argv[i], "rb");
        assert(file);
        fseek(file, 0, SEEK_END);
        image.bytes.resize(ftell(file));
        rewind(file);
        assert(fread(image.bytes.data(), 1, image.bytes.size(), file) == image.bytes.size());
        fclose(file);
        image.stream = true;
        Plan p;
        assert(plan(image, p));
        assert(!memcmp(copy.data(), image.bytes.data() + p.appOff, p.appLen));
        printf("%s: app at 0x%x, %u bytes\n", argv[i], p.appOff, p.appLen);
    }
    Test f;
    f.bytes.resize(8272, 0);
    f.bytes[0] = 0xe9; f.bytes[1] = 1; f.bytes[12] = 9; f.bytes[29] = 32; f.bytes[23] = 1;
    for (int i = 32; i < 8224; i++) f.bytes[i] = i;
    auto plain = f.bytes;
    for (bool stream : {false, true}) {
        f.stream = stream; f.cut = 1234;
        Plan p;
        assert(plan(f, p) && p.appLen == 8272 && p.data.size() == 1);
        if (stream) assert(copy == plain && f.resumed == 1234);
    }
    for (int n : {23, 31, 200, 8255}) {
        f.bytes.resize(n); Plan p; assert(!plan(f, p));
        f.bytes = plain;
    }
    f.bytes[12] = 2; Plan wrong; assert(!plan(f, wrong));
    f.bytes[12] = 9; f.bytes[31] = 255; Plan huge; assert(!plan(f, huge));
    f.bytes.assign(0x23000, 255);
    Entry table[] = {{0x50aa,0,0x20,0x10000,0x10000,"test",0},
                     {0x50aa,1,2,0x9000,0x5000,"nvs",0},
                     {0x50aa,1,0x82,0x22000,0x1000,"files",0},
                     {0x50aa,0,0x10,0x10000,0x10000,"app",0}};
    memcpy(f.bytes.data()+TABLE, table, sizeof table);
    memcpy(f.bytes.data()+0x10000, plain.data(), plain.size());
    Plan full;
    assert(plan(f, full) && full.appOff == 0x10000 && copy == plain);
    assert(full.data.size() == 1 && full.data[0].e.off == APP + BLOCK);
    f.bytes.resize(0x10000 + plain.size() - 1);
    Plan shortFull; assert(!plan(f, shortFull));
    f.bytes.resize(0x23000);
    table[2].size = UINT32_MAX;
    memcpy(f.bytes.data()+TABLE, table, sizeof table);
    Plan bad; assert(!plan(f, bad));
    // a full file that was cut off must not turn into its own bootloader, which sits at 0 and looks like an app
    f.stream = true; table[2].size = 0x1000;
    f.bytes.assign(0x23000, 255); memcpy(f.bytes.data(), plain.data(), plain.size()); f.bytes[1] = 1;
    memcpy(f.bytes.data()+TABLE, table, sizeof table); memcpy(f.bytes.data()+0x10000, plain.data(), plain.size());
    f.bytes.resize(0x10000 + 4000); Plan cut; assert(!plan(f, cut));
    // made for 16 MB: the file area shrinks. And data in front of the app is fine
    for (bool stream : {false, true}) {
        f.stream = stream; f.bytes.assign(0x23000, 255); memcpy(f.bytes.data()+0x10000, plain.data(), plain.size());
        Entry wide[] = {{0x50aa,0,0x10,0x10000,0x10000,"app",0}, {0x50aa,1,0x82,0x22000,0xFDE000,"files",0}, {0x50aa,1,0x81,0xC000,0x2000,"early",0}};
        memcpy(f.bytes.data()+TABLE, wide, sizeof wide); memset(f.bytes.data()+TABLE+96, 255, 32);
        Plan p; assert(plan(f, p) && p.data.size() == 2 && p.data[0].e.off == APP + BLOCK && p.data[1].e.off + p.data[1].e.size == FLASH_END);
        assert(!strcmp(p.data[0].e.label, stream ? "early" : "files"));
    }
    // 89 data parts are the most the bootloader can read, one more would stop everything from starting
    for (int parts : {89, 90}) for (bool stream : {false, true}) {
        f.stream = stream; f.bytes.assign(0x23000, 255); memcpy(f.bytes.data()+0x10000, plain.data(), plain.size());
        std::vector<Entry> many{{0x50aa,0,0x10,0x10000,0x10000,"app",0}}; for (int i = 0; i < parts; i++) many.push_back({0x50aa,1,0x82,0x22000,0x1000,"d",0});
        memcpy(f.bytes.data()+TABLE, many.data(), many.size() * 32); Plan p; assert(plan(f, p) == (parts == 89));
    }
    // a plain program with two bytes that look like a table
    for (bool stream : {false, true}) {
        f.stream = stream; f.bytes.assign(0xA010, 7); memcpy(f.bytes.data(), plain.data(), 32); const uint32_t len = 0xA010 - 32 - 32 - 16;
        memcpy(f.bytes.data() + 28, &len, 4); Entry odd{0x50aa,1,7,1,1,"",0}; memcpy(f.bytes.data()+TABLE, &odd, 32);
        Plan p; assert(plan(f, p) && p.appOff == 0 && p.appLen > 0x9000);
    }
    // too big: say so before anything is written
    f.stream = true; f.bytes.assign(FLASH_END - APP + 1, 0); memcpy(f.bytes.data(), plain.data(), plain.size()); Plan big; assert(!plan(f, big) && copy.empty());
    puts("Plan checks passed");
}
