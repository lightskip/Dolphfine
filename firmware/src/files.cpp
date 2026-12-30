#include "files.h"
#include "job.h"
#include <SD.h>
#include <algorithm>
#include <ff.h>

// We ask the file system directly: one pass gives name, size and date, so big folders open fast.
static String real(const String& p) { return "0:" + p; }

String filesJoin(const String& dir, const String& name) { return dir == "/" ? "/" + name : dir + "/" + name; }
String filesSize(uint32_t b) {
    return b < 1024 ? String(b) + " B" : b < 1048576 ? String(b / 1024) + " KB" : String(b / 1048576.0f, 1) + " MB";
}

bool filesList(const String& dir, std::vector<FileItem>& out) {
    out.clear();
    FF_DIR d; static FILINFO i;
    if (f_opendir(&d, real(dir).c_str()) != FR_OK) return false;
    bool ok = true;
    while (out.size() < 400) {                                     // more would not fit into memory
        if (f_readdir(&d, &i) != FR_OK) { ok = false; break; }
        if (!i.fname[0]) break;
        if (i.fname[0] == '.' || (i.fattrib & (AM_HID | AM_SYS))) continue;
        out.push_back({i.fname, (uint32_t)i.fsize, i.fdate, (i.fattrib & AM_DIR) != 0});
    }
    f_closedir(&d);
    std::sort(out.begin(), out.end(), [](const FileItem& a, const FileItem& b) {
        return a.folder != b.folder ? a.folder : strcasecmp(a.name.c_str(), b.name.c_str()) < 0; });
    return ok;
}

bool filesDelete(const String& path) {
    static FILINFO i;
    if (f_stat(real(path).c_str(), &i) != FR_OK) return false;
    if (i.fattrib & AM_DIR) for (;;) {                             // empty the folder first
        if (job.cancel) return false;
        FF_DIR d;
        if (f_opendir(&d, real(path).c_str()) != FR_OK) return false;
        bool ok = f_readdir(&d, &i) == FR_OK;
        f_closedir(&d);
        if (!ok) return false;
        if (!i.fname[0]) break;
        if (!filesDelete(filesJoin(path, i.fname))) return false;
    }
    return f_unlink(real(path).c_str()) == FR_OK;
}

std::vector<String> linesRead(const char* file) {
    std::vector<String> v;
    if (SD.exists(file)) if (File f = SD.open(file)) while (f.available() && v.size() < 40) { String s = f.readStringUntil('\n'); s.trim(); if (s.length()) v.push_back(s); }
    return v;
}
void linesWrite(const char* file, const std::vector<String>& v) { if (File f = SD.open(file, FILE_WRITE)) for (auto& s : v) f.println(s); }
bool filesSpace(uint64_t& free, uint64_t& total) {
    FATFS* fs; DWORD n;
    if (f_getfree("0:", &n, &fs) != FR_OK) return job.fail("The SD card did not answer.");
    free = (uint64_t)n * fs->csize * 512; total = (uint64_t)(fs->n_fatent - 2) * fs->csize * 512;
    return true;
}

String filesFree(const String& path) {
    if (!SD.exists(path)) return path;
    int dot = path.lastIndexOf('.'); if (dot < path.lastIndexOf('/')) dot = path.length();
    for (int n = 2;; n++) {
        String p = path.substring(0, dot) + " (" + n + ")" + path.substring(dot);
        if (!SD.exists(p)) return p;
    }
}

bool filesCopy(const String& from, const String& to) {
    job.step = "Copying";
    constexpr int N = 16384;
    File a = SD.open(from), b = SD.open(to, FILE_WRITE);
    uint8_t* m = (uint8_t*)heap_caps_malloc(N, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    bool ok = a && b && m;
    if (!ok) job.fail(m ? "Could not write to the SD card." : "Out of memory. Switch off and on.");
    job.done = 0; job.total = a ? a.size() : 0;
    while (ok && job.done < job.total) {
        int n = a.read(m, N);
        if (n <= 0 || b.write(m, n) != (size_t)n) ok = job.fail("SD card is full or broken.");
        else { job.done = job.done + n; delay(1); }                  // a break for the core, or its watchdog gets angry
        if (job.cancel) ok = job.fail("");
    }
    free(m); a.close(); b.close();
    if (!ok) SD.remove(to);
    return ok;
}
