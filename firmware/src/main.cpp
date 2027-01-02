// Dolphfine, a launcher by @lightskip. This file decides what happens when you press a key.
#include "files.h"
#include "game.h"
#include "install.h"
#include "job.h"
#include "keys.h"
#include "list_data.h"
#include "loader.h"
#include "net.h"
#include "paint.h"
#include "charge.h"
#include "check.h"
#include "desk.h"
#include "motion.h"
#include "water.h"
#include "sound.h"
#include "webpage.h"
#include <Preferences.h>
#include <SD.h>
#include <WiFi.h>
#include <algorithm>

Preferences prefs;                 // Dolphfine's own settings (separate from the firmwares')
Job job;

constexpr const char* VERSION = "1.8";
constexpr int PIN_LED = 21, PIN_BATTERY = 10;

enum Mode { LIST, MENU, NETS, LIBRARY_LIST, WORKING, MESSAGE, INPUT_TEXT, WEB_PAGE, POWER, CHECKUP, PART, READER, CHOICE, PICTURE, DESK };
static Mode mode = LIST;
static bool dirty = true, sdOk = false;
enum Tab { APPS, EXPLORER, GET, SETUP };
static int tab = APPS;
static float tabGlide = 0, bob = 0, bobSpeed = 0;
static int slideDir = 1; static uint32_t slideAt = 0, menuAt = 0, checkAt = 0;
static uint8_t tween = 2; static const uint16_t TWEEN_MS[4] = {0, 140, 260, 520}; static const float TWEEN_GLIDE[4] = {1000, 34, 20, 9};     // still, fast, normal, slow
   // the page that washes in, the little menu that opens
static List lists[4], netList, pickList, lib;
static std::vector<Net> nets;

struct Fw { String name, repo, file, about; };
static std::vector<Fw> catalog;
static std::vector<String> files;  // all firmware files we know on the card, in the order Apps shows them
static String folder = DIR;        // what the explorer shows
static std::vector<FileItem> items;
static std::vector<uint8_t> offers; // what Get shows: places in the catalog, without the ones you already have
static bool listNew = true;        // read the picks again
static const Fw& offer(int i) { return catalog[offers[i]]; }

static String title, message, inputText;
static std::function<void()> onYes;                       // message: what Enter does
static std::function<void(const String&)> onInput;
static std::function<void()> onDone;                      // busy: when it worked
static std::function<void()> onRetry;                     // busy: what Enter does when it did not work
static bool canCancel = false;
static bool background = false;                          // a job runs without the loading screen
static std::function<void()> queued;                     // waits until that one has stopped

// ---------- light, battery ----------

// The LED gets its power from the same pin that dims the screen (G38). A dimmed screen means: that power goes off and on
// 500 times a second, and then the LED stays dark. So when the light has something to say (PC desk, Check-up) the pin gets
// full power, and everywhere else the LED is off while the screen is dimmed. More in HARDWARE.md.
static uint8_t level = 0;
// Green, red, blue, highest bit first. Shorter zeros than rgbLedWrite() of Arduino (0.4 us): this LED takes those for ones.
static void ledSend(uint8_t r, uint8_t g, uint8_t b) {
    rmt_data_t d[24]; const uint32_t v = g << 16 | r << 8 | b;
    for (int i = 0; i < 24; i++) { const bool one = v >> (23 - i) & 1; d[i].level0 = 1; d[i].duration0 = one ? 8 : 3; d[i].level1 = 0; d[i].duration1 = one ? 4 : 9; }      // in 0.1 us
    if (rmtInit(PIN_LED, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000)) rmtWrite(PIN_LED, d, 24, RMT_WAIT_FOR_EVER);
}
static bool ledFull = false;                            // full power right now, so the LED works
static void led() {
    const bool says = mode == DESK || (mode == PART && check.part == C_LIGHT);
    uint32_t v = mode == DESK ? desk.alone ? 0 : desk.light : says ? checkLight() : LIGHT[prefs.getUChar("color", 1) % LIGHTS].rgb;               // 1 = light blue
    static uint32_t sent = 1;
    const uint8_t now = v && says ? 255 : level; ledFull = now == 255;
    if (!ledFull) v = 0;
    if (!ledFull && !sent) return screenLight(now);                            // it is dark already, don't flash the screen
    auto soft = [](uint8_t x) { return (uint8_t)(x * x / 255 * 2 / 5); };      // the eye sees dark tones too bright
    screenLight(255); delayMicroseconds(2100);                                 // new power starts with the next of the 500
    ledSend(soft(v >> 16), soft(v >> 8), soft(v)); sent = v;
    delayMicroseconds(300);                                                    // the LED takes the colour over after this pause
    screenLight(now);
}
static void light(uint8_t v) { level = v; led(); }
// This screen goes fully black below about 75, so "low" stays well above that.
static const uint8_t LEVELS[4] = {115, 150, 195, 255};
static void light() { light(LEVELS[prefs.getUChar("bright", 3) & 3]); }
// Same formula as M5Stack's own library, so apps made with it show about the same number.
// -1 = we see the charger, not the battery: it is full, or the power switch is off (then it does not charge).
// Measured: 4224 mV on the cable with the switch off. A battery alone stays below 4190.
static int bat = 0; static float batMv = 0;
static bool charging = false; static Charge charge;         // is it filling up right now? charge.cpp finds out
// For the charging test: one reading every 2 seconds, the last 20 minutes. Remote key V sends them to the PC.
static uint16_t mvLog[MV_LOG]; static uint32_t mvCount = 0; static bool mvMark = false;
static void battery() {
    static uint32_t busyAt = 0; static bool wifi = false;
    float now = 0;
    for (int i = 0; i < 16; i++) now += analogReadMilliVolts(PIN_BATTERY) * 2 / 16.0f;
    bool pc = HWCDC::isPlugged();
    if (job.running || wifi != wifiConnected()) { wifi = wifiConnected(); busyAt = millis() | 1; }
    if (!charge.smooth) charge.remember(prefs.getInt("mv"));
    charge.step(now, pc, busyAt && millis() - busyAt < 60000, now > (bat < 0 ? 4170 : 4190));
    batMv = charge.smooth; charging = charge.on;
    static int count = 0; count++;
    if (count > 20 && bat >= 0 && abs(prefs.getInt("mv") - (int)charge.bare()) > 15) prefs.putInt("mv", charge.bare());   // for the next start
    // The charger lifts the voltage by about 110 mV. Near full it pushes less, so take off less.
    float lift = charging ? constrain((4190 - batMv) * 0.9f, 0.0f, Charge::LIFT) : 0;
    float p = constrain((batMv - lift - 3300) / 8, 0.0f, 100.0f);
    int show = batMv > (bat < 0 ? 4170 : 4190) ? -1 : bat < 0 || count < 5 || fabsf(p - bat) >= 1 ? (int)lroundf(p) : bat;   // no jumping between two numbers
    if (show != bat) { bat = show; dirty = true; }
    static bool skip = false;
    if ((skip = !skip) && !mvMark) return;
    mvLog[mvCount++ % MV_LOG] = (uint16_t)now | (charging ? MV_CHARGING : 0) | (pc ? MV_PC : 0) | (mvMark ? MV_MARK : 0);
    mvMark = false;
    if (mode == POWER) dirty = true;
}

// ---------- jobs ----------

void jobStart(std::function<bool()> work) {
    static std::function<bool()> w; w = work;
    job.done = job.total = 0; job.error = ""; job.step = ""; job.cancel = job.finished = job.ok = job.erases = job.sealed = false; job.running = true;
    xTaskCreatePinnedToCore([](void*) {
        bool ok = w();
        job.spare = uxTaskGetStackHighWaterMark(nullptr);
        job.ok = ok; job.running = false; job.finished = true;
        vTaskDelete(nullptr);
    }, "job", 6656, nullptr, 1, nullptr, 0);
}
static void busy(const String& t, bool cancelable, std::function<bool()> work, std::function<void()> done) {
    if (background) {                                     // only one job at a time: stop the quiet one first
        job.cancel = true; title = t; canCancel = false; mode = WORKING; dirty = true;
        queued = [=] { busy(t, cancelable, work, done); };
        return;
    }
    onRetry = nullptr; title = t; canCancel = cancelable; onDone = done; mode = WORKING; dirty = true;
    jobStart(work);
}
static void say(const String& t, const String& m, std::function<void()> yes = nullptr) {
    title = t; message = m; onYes = yes; mode = MESSAGE; dirty = true;
}
static void ask(const String& t, std::function<void(const String&)> done, const String& start = "") {
    title = t; inputText = start; onInput = done; mode = INPUT_TEXT; dirty = true;
}

// ---------- the lists ----------

static void keepSel(List& l) { l.sel = constrain(l.sel, 0, max(0, l.count() - 1)); l.scroll = l.sel; }

static String news;                                    // the list also says which Dolphfine is the newest
static void addLine(String s) {
    s.trim(); if (s.startsWith("# newest: ")) news = s.substring(10);
    if (!s.length() || s[0] == '#') return;
    String p[4]; int a = 0;
    for (int i = 0; i < 4 && a <= (int)s.length(); i++) {
        int b = i == 3 ? -1 : s.indexOf('|', a); if (b < 0) b = s.length();
        p[i] = s.substring(a, b); p[i].trim(); a = b + 1;
    }
    if (p[0].length() && p[0].indexOf('/') < 0 && p[1].indexOf('/') > 0 && catalog.size() < 90) catalog.push_back({p[0], p[1], p[2], p[3].length() ? p[3] : p[1]});
}
static String targetOf(const Fw& f) { return String(DIR) + "/" + f.name + ".bin"; }

static String appName(const String& path) { return path.substring(path.lastIndexOf('/') + 1, path.length() - 4); }
static bool isBin(const String& n) { String e = n.substring(max(0, (int)n.length() - 4)); return e.equalsIgnoreCase(".bin"); }
static String readyFile;                               // name of the firmware that is loaded, if it is in this folder
static bool isText(const String& n) {
    static const char* const ENDS[] = {".txt", ".md", ".log", ".csv", ".json", ".ini", ".cfg", ".conf", ".lua", ".py", ".js", ".html", ".xml", ".yml"};
    String e = n; e.toLowerCase(); return std::any_of(std::begin(ENDS), std::end(ENDS), [&](const char* x) { return e.endsWith(x); });
}
static bool same(const std::vector<String>& v, const String& p) { return std::any_of(v.begin(), v.end(), [&](const String& s) { return s.equalsIgnoreCase(p); }); }
static bool isPicture(const String& n) { String e = n; e.toLowerCase(); return e.endsWith(".jpg") || e.endsWith(".jpeg") || e.endsWith(".png") || e.endsWith(".bmp"); }
static std::vector<String> pins, recent, mine;         // apps that stay on top, apps you started last, projects you added
static const char* const MY_LIST = "/Dolphfine/my-list.txt";
static bool extrasNew = true;                          // read those three from the card again
static bool tiles = false, byUse = false;              // Apps as tiles, the ones you started last first
static int gridRow = 0; static float gridTop = 0;
static String newest;                                  // the newest Dolphfine we heard of
static void openFolder(const String& dir, const String& select = "") {
    folder = dir; bool ok = sdOk && filesList(folder, items);
    if (sdOk && !ok) { folder = "/"; ok = filesList(folder, items); }     // that folder is gone
    if (!ok) { sdOk = false; items.clear(); folder = DIR; }               // the card is gone
    List& l = lists[EXPLORER]; l.many = items.size(); l.sel = constrain(l.sel, 0, max(0, l.many - 1));
    l.make = [](int i) { return Row{items[i].name, ""}; };
    if (select.length()) for (size_t i = 0; i < items.size(); i++) if (items[i].name == select) l.sel = i;
    l.scroll = l.sel;
    l.empty = !sdOk ? "No SD card.\nPut one in and\npress Enter." : "This folder is empty.";
    String r = loadedPath(); readyFile = "";
    for (auto& f : items) if (filesJoin(folder, f.name) == r) readyFile = f.name;
}
// What an app does, also when the file is called a bit differently than in our list ("Bruce 1.17", "My old Evil")
static String aboutApp(const String& name) {
    const char* n = name.c_str(); size_t best = 0; const Fw* it = nullptr;
    if (!strncasecmp(n, "dolphfine", 9)) { if (strcasestr(n, "chess")) return "Alone, with a friend, or puzzles"; if (strcasestr(n, "sonar")) return "Measures distance with sound"; }
    auto has = [n](const char* w, size_t len) { for (const char* p = n; *p; p++) if (!strncasecmp(p, w, len)) return true; return false; };
    for (auto& k : catalog) {                                  // the whole name, or its first word if that is long enough to mean something
        const char* w = k.name.c_str(); size_t len = k.name.length(), first = 0; while (isalpha((uint8_t)w[first])) first++;
        if (len > best && has(w, len)) { best = len; it = &k; }
        else if (first >= 4 && first > best && has(w, first)) { best = first; it = &k; }
    }
    return it ? it->about : String();
}
static void loadLists() {
    // Get
    static size_t picks = 0;
    if (listNew) {                                     // the newest list from the card, or the one packed into Dolphfine
        listNew = false; catalog.clear();
        if (sdOk) if (File f = SD.open(LIST_FILE)) while (f.available() && catalog.size() < 60) addLine(f.readStringUntil('\n'));
        if (catalog.empty()) for (const char *a = PICKS, *b; (b = strchr(a, '\n')); a = b + 1) { String l; l.concat(a, b - a); addLine(l); }
        picks = catalog.size();
        if (newerThan(news, newest)) newest = news;
        screenNews = newerThan(newest, VERSION);
    }
    catalog.resize(picks);
    if (extrasNew) {                                   // every file we open costs 5 to 10 ms, so these stay in memory
        extrasNew = !sdOk; pins.clear(); recent.clear(); mine.clear();
        if (sdOk) { pins = linesRead(PINS); recent = linesRead(RECENT); mine = linesRead(MY_LIST); }
    }
    for (auto& m : mine) addLine(m);
    // The SD card
    files.clear(); std::vector<std::pair<String, uint32_t>> sizes;
    std::vector<FileItem> found;
    if (sdOk) for (const char* dir : {DIR, "/"}) {
        filesList(dir, found);
        for (auto& f : found) if (!f.folder && isBin(f.name)) { files.push_back(filesJoin(dir, f.name)); if (!aboutApp(appName(files.back())).length()) sizes.push_back({files.back(), f.size}); }
    }
    found = {};
    openFolder(folder, lists[EXPLORER].sel < (int)items.size() ? items[lists[EXPLORER].sel].name : String());
    // Apps: the loaded one first, then the ones you keep on top, then A to Z
    auto used = [&](const String& p) { for (size_t i = 0; i < recent.size(); i++) if (recent[i].equalsIgnoreCase(p)) return (int)i; return 99; };
    List& a = lists[APPS]; String was = a.sel < (int)a.rows.size() ? a.rows[a.sel].title : String(), ready = loadedPath();
    if (ready.length() && (!sdOk || ready[0] != '/')) files.push_back(ready);      // straight from the internet: it has no file
    std::sort(files.begin(), files.end(), [&](const String& x, const String& y) {
        int a = x == ready ? 0 : same(pins, x) ? 1 : 2, b = y == ready ? 0 : same(pins, y) ? 1 : 2;
        if (a == b && byUse) { a = used(x); b = used(y); }
        return a != b ? a < b : strcasecmp(appName(x).c_str(), appName(y).c_str()) < 0; });
    a.rows.clear();
    for (auto& f : files) {
        String name = appName(f), about = aboutApp(name);
        if (!about.length()) for (auto& z : sizes) if (z.first == f) about = filesSize(z.second) + " on your SD card";
        a.rows.push_back({name, about, f == ready, picFor(name + " " + about), same(pins, f)});
        if (a.rows.back().title == was) a.sel = a.rows.size() - 1;
    }
    a.empty = sdOk ? "No apps yet.\nPress Enter and\nget your first one." : "No SD card?\nOne app fits inside.\nEnter: get one.";
    keepSel(a);

    List& g = lists[GET]; String on = g.count() ? g.get(g.sel).title : String();
    offers.clear();
    for (size_t i = 0; i < catalog.size(); i++) {
        String t = targetOf(catalog[i]);
        if (std::none_of(files.begin(), files.end(), [&](const String& f) { return f.equalsIgnoreCase(t); })) offers.push_back(i);
    }
    g.many = offers.size() + 2; g.tiles = true;
    g.make = [](int i) {
        if (!i) return Row{"Search", "400+ apps. Just type", false, LENS};
        if (i > (int)offers.size()) return Row{"Add from GitHub", "Type any project: owner/repo", false, PLUS};
        const Fw& f = offer(i - 1); return Row{f.name, f.about, false, picFor(f.name + " " + f.about)};
    };
    for (int i = 0; i < g.many; i++) if (g.get(i).title == on) g.sel = i;     // the list can change while you look at it
    keepSel(g);
}
static int setupSel = 0;
static float setupScroll = 0;
static int soundLevel() { return !prefs.getBool("sound", true) ? 0 : prefs.getBool("loud") ? 2 : 1; }
static void look() { int l = prefs.getUChar("look") % LOOKS; screenLook(l, prefs.getBool("big")); soundDeep(l == 3); }
static uint8_t dim = 0; static const uint32_t DIM_MS[3] = {60000, 300000, UINT32_MAX};      // when the screen gets darker
static SetupView setupView() {
    return {wifiConnected() ? wifiName() : wifiKnown() ? "saved" : "not set up", prefs.getUChar("bright", 3) & 3, prefs.getUChar("look") % LOOKS, bigText, tween, soundLevel(),
            prefs.getUChar("color", 1) % LIGHTS, dim, prefs.getBool("auto"), (int)prefs.getInt("best"), prefs.getBool("autoup", true), screenNews ? newest + " is here" : String(VERSION), prefs.getBool("desk", true)};
}

// ---------- search ----------
// The online list is one block of text from the SD card. We only remember where each line starts.
// A hit is a line of that text, or PICK + number for one of Dolphfine's own picks.

constexpr uint16_t PICK = 0x8000;
static String libText, libFind;
static std::vector<uint16_t> libLines, libHits;
static int libSort = 0;                                // 0 popular, 1 newest, 2 A to Z
static std::vector<String> favs;                       // names of the starred ones, kept on the card
static const String FAVS = String(DIR) + "/favourites.txt";

static String fileName(const String& s) {             // names may hold signs a file can't have
    String o; for (char ch : s) o += strchr("\\/:*?\"<>|", ch) ? ' ' : ch;
    while (o.indexOf("  ") >= 0) o.replace("  ", " ");
    if (o.length() > 36) o.remove(36);
    o.trim(); while (o.endsWith(".")) o.remove(o.length() - 1);
    return o;
}
static String libPart(int line, int part) {
    int a = libLines[line];
    while (part--) a = libText.indexOf('\t', a) + 1;
    int e = a; while (e < (int)libText.length() && libText[e] != '\t' && libText[e] != '\n') e++;
    return libText.substring(a, e);
}
static String libTarget(int line) { return String(DIR) + "/" + fileName(libPart(line, 0)) + ".bin"; }
static String libId(int line) {                       // the id stays on the card, it is only needed for a download
    File f = SD.open(libraryFile(libSort == 1));
    for (int i = 0; i < line && f.available(); i++) f.readStringUntil('\n');
    String s = f.readStringUntil('\n'); int a = s.indexOf('\t');
    return a > 0 && s.substring(a + 1).startsWith(libPart(line, 0) + "\t") ? s.substring(0, a) : String();
}
static bool haveFile(const String& path) {
    return std::any_of(files.begin(), files.end(), [&](const String& f) { return f.equalsIgnoreCase(path); });
}
static bool hitHave() {                               // is the selected one on the SD card already?
    return lib.count() && !(libHits[lib.sel] & PICK) && haveFile(libTarget(libHits[lib.sel]));
}
// Is every typed word somewhere in this text (up to the end of its line)? 2 = the text starts with it.
static int matches(const char* s) {
    int best = 2;
    for (const char* w = libFind.c_str(); *w;) {
        while (*w == ' ') w++;
        int n = strcspn(w, " "); if (!n) break;
        const char* p = s; while (*p && *p != '\n' && strncasecmp(p, w, n)) p++;
        if (!*p || *p == '\n') return 0;
        if (p != s) best = 1;
        w += n;
    }
    return best;
}
static String hitName(int h) { return h & PICK ? offer(h & ~PICK).name : libPart(h, 0); }
static bool isFav(int h) { return !favs.empty() && std::find(favs.begin(), favs.end(), hitName(h)) != favs.end(); }
static void toggleFav(int h) {
    String n = hitName(h); auto i = std::find(favs.begin(), favs.end(), n);
    if (i != favs.end()) favs.erase(i); else if (favs.size() < 60) favs.push_back(n);
    if (File f = SD.open(FAVS, FILE_WRITE)) for (auto& s : favs) f.println(s);
}
static void libSearch() {                              // starred first, then names that start with it, then the rest
    std::vector<uint16_t> start, rest; libHits.clear();
    auto add = [&](int m, uint16_t id) { if (m) (isFav(id) ? libHits : m == 2 ? start : rest).push_back(id); };
    auto picks = [&] { for (size_t i = 0; i < offers.size(); i++) add(matches((offer(i).name + " " + offer(i).about).c_str()), PICK | i); };
    if (libSort != 1) picks();
    for (size_t i = 0; i < libLines.size(); i++) add(matches(libText.c_str() + libLines[i]), i);
    if (libSort == 1) picks();
    if (libSort == 2) {
        auto name = [](int h) { return h & PICK ? offer(h & ~PICK).name.c_str() : libText.c_str() + libLines[h]; };
        std::sort(start.begin(), start.end(), [&](int a, int b) { return strcasecmp(name(a), name(b)) < 0; });
        std::sort(rest.begin(), rest.end(), [&](int a, int b) { return strcasecmp(name(a), name(b)) < 0; });
    }
    libHits.insert(libHits.end(), start.begin(), start.end());
    libHits.insert(libHits.end(), rest.begin(), rest.end());
    lib.many = libHits.size(); lib.sel = 0; lib.scroll = 0;
    lib.search = true; lib.head = libFind;
    lib.empty = "Nothing found.\nDel removes a letter.";
}
static void libKeepPlace(std::function<void()> change) {
    String n = lib.count() ? hitName(libHits[lib.sel]) : String();
    change();
    for (size_t i = 0; n.length() && i < libHits.size(); i++) if (hitName(libHits[i]) == n) { lib.scroll = lib.sel = i; break; }
}
static bool libLoad() {
    File f = SD.open(libraryFile(libSort == 1));
    if (!f || !f.size() || f.size() > 60000) return false;
    libText = ""; libText.reserve(f.size() * 2 / 3); libLines.clear(); libLines.reserve(500);
    char b[512]; int n; bool id = true;
    while ((n = f.read((uint8_t*)b, sizeof b)) > 0) {
        int from = id ? n : 0;                             // copy everything except the id in front of each line
        for (int i = 0; i < n; i++) {
            if (id && b[i] == '\t') { id = false; from = i + 1; libLines.push_back(libText.length()); }
            else if (!id && b[i] == '\n') { libText.concat(b + from, i + 1 - from); id = true; from = n; }
        }
        if (!id) libText.concat(b + from, n - from);
    }
    lib.make = [](int i) {
        int h = libHits[i];
        if (h & PICK) { const Fw& f = offer(h & ~PICK); return Row{f.name, f.about, isFav(h), picFor(f.name + " " + f.about)}; }
        String n = libPart(h, 0); return Row{n, (haveFile(libTarget(h)) ? "You have it.  By " : "by ") + libPart(h, 1), isFav(h), picFor(n)};
    };
    lib.tiles = true;
    favs.clear();
    if (File s = SD.open(FAVS)) while (s.available() && favs.size() < 60) { String n = s.readStringUntil('\n'); n.trim(); if (n.length()) favs.push_back(n); }
    libSearch();
    return true;
}
static void libFree() {                                // really give the memory back: "libText = String()" would keep all of it
    libText.~String(); new (&libText) String();
    decltype(libLines)().swap(libLines); decltype(libHits)().swap(libHits); lib.many = 0;
}

// ---------- actions ----------

static bool noCard = false;                            // remote control: pretend
static void cardIn() { sdOk = listNew = extrasNew = true; loadLists(); mode = LIST; dirty = true; }
static bool needCard(std::function<void()> then) {     // no card yet: look for one, then go on
    if (sdOk) return true;
    busy("SD card", false, [] { job.step = "Looking for it"; return (!noCard && sdBegin()) || job.fail("No SD card found. Push it in until it clicks. It has to be FAT32, not exFAT."); },
         [then] { cardIn(); if (then) then(); });
    return false;
}
static void maybeCard(std::function<void()> then) {    // the same, but it also works without one
    static bool found; if (sdOk) return then();
    busy("SD card", false, [] { job.step = "Looking for it"; found = !noCard && sdBegin(); return true; }, [then] { if (found) cardIn(); mode = LIST; then(); });
}
static bool hasFile(const String& f) { if (f[0] == '/') return true; say(appName(f), "It came without an SD card, so there is no file. Get it once more to keep it on the card."); return false; }
static void knowing(std::function<void()> go) {
    if (prefs.getBool("knows")) return go();
    say("Good to know", "To come back to Dolphfine, switch the Cardputer off and on again. Pull the cable first, or it stays on.", [go] { prefs.putBool("knows", true); go(); });
}
static void play(const String& f) {
    recent.erase(std::remove_if(recent.begin(), recent.end(), [&](const String& s) { return s.equalsIgnoreCase(f); }), recent.end());
    recent.insert(recent.begin(), f); if (recent.size() > 20) recent.resize(20);
    if (sdOk) linesWrite(RECENT, recent);
    auto dive = [f] {                                              // the water comes up, then it starts
        String name = appName(f); Pic pic = picFor(name + " " + aboutApp(name)); soundPlay(S_START);
        const uint32_t takes = tween == 1 ? 450 : 1100;                // Motion: fast = no waiting
        for (uint32_t from = millis(); tween && millis() - from < takes;) { paintDive((millis() - from) * 1.1f / takes, name, pic); screenPush(); }
        startLoadedFirmware();
    };
    if (isLoaded(f) || ((!sdOk || f[0] != '/') && f == loadedPath())) dive();       // only what is really inside
    if (!sdOk || f[0] != '/') { loadLists(); dirty = true; return say("Not there any more", "This app was on the SD card. Is the card still in?"); }
    knowing([f, dive] { busy(saveName(f), false, [f] { return installFirmware(f); }, dive); });
}

static void chooseWifi(std::function<void()> then);
static void showFile(const String& path);
static const Fw* sourceOf(const String& f) {                     // where a downloaded file came from, if we know
    for (auto& k : catalog) if (f.equalsIgnoreCase(targetOf(k))) return &k;
    return nullptr;
}
// Without a card: from the internet straight into the chip, then start it
static void getInside(const String& t, std::function<bool()> work, const String& ask, bool sure) {
    auto go = [=] { knowing([=] {
        libFree(); std::vector<Fw>().swap(catalog); std::vector<uint8_t>().swap(offers); lists[GET].many = 0; listNew = true;       // 20 KB, the download needs them. loadLists() makes them again when it fails
        busy(t, true, work, [] { startLoadedFirmware(); });
    }); };
    if (somethingLoaded()) say(ask, prefs.getString("name") + " and its settings will be gone. Only one app fits without an SD card.", go);
    else if (sure) go(); else say(ask, "Get it now? It takes a minute.", go);
}
static void get(Fw f) {
    maybeCard([f] {
        if (!wifiKnown()) return chooseWifi([f] { get(f); });
        if (!sdOk) return getInside(f.name, [f] { Version v; return versionNewest(f.repo, f.file, v) && downloadApp(v, f.name + ".bin"); }, "Replace the app?", true);
        busy(f.name, true, [f] { return download(f.repo, f.file, targetOf(f)); }, [f] { showFile(targetOf(f)); });
    });
}
static void addRepo(String r) {
    r.trim(); r.replace("https://", ""); r.replace("github.com/", "");
    while (r.endsWith("/")) r.remove(r.length() - 1);
    int a = r.indexOf('/');
    if (a < 1 || a == (int)r.length() - 1 || r.indexOf('/', a + 1) > 0) return say("Not quite", "Type it like this:\nowner/repo\nfor example d4rkmen/plai");
    String name = r.substring(a + 1); if (name.length() > 20) name.remove(20);
    if (!needCard([r] { addRepo(r); })) return;
    bool known = std::any_of(catalog.begin(), catalog.end(), [&](const Fw& k) { return k.repo.equalsIgnoreCase(r); });
    if (!known) if (File f = SD.open(MY_LIST, FILE_APPEND)) { f.println(name + " | " + r + " | | " + r); extrasNew = true; }
    loadLists();
    for (auto& k : catalog) if (k.repo.equalsIgnoreCase(r)) return get(Fw(k));
}

static std::function<void()> afterWifi;
static void chooseWifi(std::function<void()> then) {
    afterWifi = then;
    busy("Wi-Fi", true, [] { return wifiScan(nets); }, [] {
        netList.head = "Pick your Wi-Fi"; netList.rows.clear(); netList.sel = 0; netList.scroll = 0;
        for (auto& n : nets) netList.rows.push_back({n.ssid, String(wifiIsSaved(n.ssid) ? "Saved. " : "") + (n.rssi > -60 ? "Strong" : n.rssi > -75 ? "Okay" : "Weak") + (n.open ? ", no password" : "")});
        netList.rows.push_back({"Other network", "Hidden? Type its name"});
        mode = NETS; dirty = true;
    });
}
static void askPassword(const String& ssid, const String& typed = "");
static void join(const String& ssid, const String& pw, bool saved = false) {
    busy(ssid, true, [=] { return saved ? wifiJoinSaved(ssid) : wifiJoin(ssid, pw); }, [] {
        mode = LIST; dirty = true;
        if (afterWifi) { auto f = afterWifi; afterWifi = nullptr; f(); }
    });
    onRetry = [=] { askPassword(ssid, pw); };              // what you typed is still there
}
static void askPassword(const String& ssid, const String& typed) { ask("Password for " + ssid, [ssid](const String& pw) { join(ssid, pw); }, typed); }
static bool netSaved() { return netList.sel < (int)nets.size() && wifiIsSaved(nets[netList.sel].ssid); }
static uint32_t libAt[2] = {0, 0};                     // when we last got each list
static bool libStale = false;                          // a newer list is on the card already
static bool libGetting = false;                        // which one is on its way
static void libRefresh() {                             // fetch the newest list quietly, at most every 5 minutes
    bool newest = libSort == 1;
    if (background || !wifiKnown() || (libAt[newest] && millis() - libAt[newest] < 300000)) return;
    background = true; libGetting = newest; jobStart([] { return libraryUpdate(libGetting); });
}
static uint32_t listAt = 0; static bool listGetting = false;
static void listRefresh() {                            // the same for Dolphfine's own picks, while you look at Get
    if (background || job.running || job.finished || !sdOk || !wifiConnected() || (listAt && millis() - listAt < 300000)) return;
    background = listGetting = true; jobStart(listUpdate);
}
static void openLibrary(bool refresh) {
    if (!needCard([refresh] { openLibrary(refresh); })) return;
    if (!refresh && libLoad()) {                          // show the saved list now, fetch the newest quietly
        mode = LIBRARY_LIST; dirty = true;
        libRefresh();
        return;
    }
    if (!wifiKnown()) return chooseWifi([] { openLibrary(true); });
    libFree();
    busy("Search", true, [] { libGetting = libSort == 1; return libraryUpdate(libGetting); }, [] {
        libAt[libGetting] = millis() | 1;
        if (libLoad()) mode = LIBRARY_LIST; else mode = LIST;
        dirty = true;
    });
}
static void showFile(const String& path) {
    loadLists(); mode = LIST; tab = APPS; dirty = true;    // Enter starts it from there
    List& l = lists[APPS]; for (size_t i = 0; i < files.size(); i++) if (files[i].equalsIgnoreCase(path)) l.scroll = l.sel = i;
}
static void leaveSearch() { libFree(); mode = LIST; libRefresh(); }   // a running one may finish, there is more memory now
static void getFromLibrary() {
    if (!lib.count()) return;
    int h = libHits[lib.sel];
    if (h & PICK) { Fw f = offer(h & ~PICK); leaveSearch(); return get(f); }
    String id = libId(h), name = fileName(libPart(h, 0)), path = libTarget(h);
    if (hitHave()) { leaveSearch(); return showFile(path); }
    if (!id.length()) return;                              // list just changed, press again
    auto go = [=] { libFree(); busy(name, true, [=] { return libraryDownload(id, path); }, [=] { showFile(path); }); };
    if (wifiKnown()) go(); else chooseWifi(go);
}
// ---------- older versions ----------

static std::function<void(int)> onPick;
static std::vector<Version> versions;
static void showVersions(const String& name, std::function<bool()> load) {
    if (!needCard([=] { showVersions(name, load); })) return;
    if (!wifiKnown()) return chooseWifi([=] { showVersions(name, load); });
    busy(name, true, load, [name] {
        pickList = List(); pickList.head = name;
        for (auto& v : versions) pickList.rows.push_back({v.name, v.info});
        onPick = [name](int i) {                           // gets its own name, so it can stay next to the newest one
            Version v = versions[i]; decltype(versions)().swap(versions);
            String n = name, tail = " " + fileName(v.name); if (n.length() + tail.length() > 36) n.remove(36 - tail.length());
            String target = String(DIR) + "/" + fileName(n + tail) + ".bin";
            busy(n + tail, true, [=] { return downloadFile(v, target); }, [=] { showFile(target); });
        };
        mode = CHOICE; dirty = true;
    });
}
static void versionsOf(const Fw& f) { Fw k = f; showVersions(k.name, [k] { return versionsGithub(k.repo, k.file, versions, 8); }); }

// ---------- a new Dolphfine ----------

static const char* const GET_IT = "Get it now? It takes a minute. Your apps and settings stay.";
static void update(bool sure) {                        // sure = no need to ask any more
    if (!sdOk) { static bool looked = false; if ((looked = !looked)) return maybeCard([sure] { update(sure); }); }
    if (!wifiKnown()) return chooseWifi([sure] { update(sure); });
    static Version found;
    busy("Update", true, [] { return versionNewest("lightskip/Dolphfine", "Dolphfine.bin", found); }, [sure] {
        Version v = found;
        newest = v.name; screenNews = newerThan(newest, VERSION);
        if (!screenNews) return say("All good", String("Version ") + VERSION + " is the newest one.");
        auto go = [v] {
            busy("Dolphfine " + v.name, true, [v] { return downloadFile(v, UPDATE_FILE); }, [] {
                busy("Update", false, [] { return installFirmware(UPDATE_FILE); }, [] { startLoadedFirmware(); });
            });
        };
        if (!sdOk) return getInside("Dolphfine " + v.name, [v] { return downloadApp(v, "Dolphfine.bin"); }, "Update to " + v.name + "?", sure);
        if (sure) go(); else say("Version " + v.name + " is here", GET_IT, go);
    });
}
// ---------- the game ----------

static Game game;                                      // game.on: it covers whatever is behind it, Setup or a download
static bool canPlay() { return canCancel && job.running && job.total; }        // offer it while something downloads or copies
static void playGame() { game.best = prefs.getInt("best"); game.start(esp_random()); }
static void gameKey(const Key& k) {
    if (k.code == K_ESC || k.code == K_DEL) game.on = false;
    else if (!game.over) game.jump();
    else if (k.code == K_ENTER) playGame();
}

// Auto update: some seconds after the start it looks once for a new version and asks. Every version only once.
static String heard;                                   // without a card: what GitHub said, in the other core's hands until its job is over
static void autoUpdate(uint32_t idle) {
    static int step = 0;
    if (step > 3 || mode != LIST || game.on || idle < 1500 || background || job.running) return;
    if (step == 0 && millis() > 6000) {
        step = prefs.getBool("autoup", true) && wifiKnown() ? 1 : 4;
        if (step == 1) wifiWarmUp();
    }
    else if (step == 1 && wifiConnected()) {
        if (sdOk) { if (!listAt) listRefresh(); }
        else {
            background = listGetting = true;
            jobStart([] {
                Version v;
                if (!versionNewest("lightskip/Dolphfine", "Dolphfine.bin", v)) return false;
                heard = v.name;
                return true;
            });
        }
        step = 2;
    }
    else if (step == 1 && millis() > 40000) { step = 4; if (tab != GET) wifiRest(); }                                      // no Wi-Fi here, try at the next start
    else if (step == 2) { step = 3; if (tab != GET) wifiRest(); }
    else if (step == 3) {
        step = 4;
        if (newerThan(heard, newest)) { newest = heard; screenNews = newerThan(newest, VERSION); }
        if (!screenNews || prefs.getString("asked") == newest) return;
        prefs.putString("asked", newest);
        say("Version " + newest + " is here", sdOk ? GET_IT : "Get it now?", [] { update(true); });
    }
}
static int checkSel = 0;
static void openPart(int p) {
    if (p == C_BATTERY) { mode = POWER; return; }
    if (p == C_CARD && !needCard([p] { openPart(p); })) return;
    checkOpen((Part)p);
    if (p == C_CARD) busy("SD card", true, checkCard, [] { mode = PART; });
    else if (p == C_WIFI) busy("Wi-Fi", false, checkAir, [] { mode = PART; });
    else { mode = PART; if (p == C_LIGHT) led(); }
}
static void openDesk() {                               // PC desk, see desk.cpp
    job.cancel |= background; queued = nullptr;             // a list that still loads is not worth the memory
    if (deskOpen()) mode = DESK; else say("That did not work", "Out of memory. Switch off and on.");
}
static void setup_(int i) {
    dirty = true;
    switch (i) {
        case SET_DESK: openDesk(); break;
        case SET_WIFI: chooseWifi(nullptr); break;
        case SET_LOOK: prefs.putUChar("look", (prefs.getUChar("look") + 1) % LOOKS); look(); slideDir = 1; slideAt = millis(); break;
        case SET_TEXT: prefs.putBool("big", !bigText); look(); setupScroll = constrain(setupSel - 1, 0, SETTINGS - setupRows()); break;
        case SET_DIM: dim = (dim + 1) % 3; prefs.putUChar("dim", dim); break;
        case SET_BRIGHT: prefs.putUChar("bright", (prefs.getUChar("bright", 3) + 1) & 3); light(); break;
        case SET_LIGHT: prefs.putUChar("color", (prefs.getUChar("color", 1) + 1) % LIGHTS); led(); break;
        case SET_SOUND: { int v = (soundLevel() + 1) % 3; prefs.putBool("sound", v); prefs.putBool("loud", v == 2); soundLoud(v); break; }
        case SET_AUTO: prefs.putBool("auto", !prefs.getBool("auto")); break;
        case SET_MOTION: tween = (tween + 1) % 4; prefs.putUChar("tween", tween); slideDir = 1; slideAt = millis(); break;      // and shows it right away
        case SET_WEB: if (!needCard([] { setup_(SET_WEB); })) break;
                if (!wifiKnown()) { chooseWifi([] { setup_(SET_WEB); }); break; }
                busy("Web page", true, [] { return wifiOnline() && (webStart() || job.fail("Out of memory. Switch off and on.")); }, [] { mode = WEB_PAGE; dirty = true; });
                break;
        case SET_GAME: playGame(); break;
        case SET_CHECK: checkAt = millis(); mode = CHECKUP; break;
        case SET_UPDATE: update(false); break;
        case SET_AUTOUP: prefs.putBool("autoup", !prefs.getBool("autoup", true)); break;
        case SET_HELP: say("Help", String("Typing finds a name.\n1 to 9 at the start: that app.\nBack here: off and on.\nVersion ") + VERSION + " by @lightskip"); break;
    }
}

// ---------- explorer ----------

struct MenuItem { const char* name; std::function<void()> go; };
static std::vector<MenuItem> menu;
static int menuSel = 0;
static Mode menuOver = LIST;                           // what the menu lies on: a tab or the library
static String clip; static bool clipCut = false;       // what Copy or Cut remembered

static bool locked(const String& p) { return p == DIR || p == SAVES; }     // Dolphfine needs these two
static void refresh(const String& select = "") { extrasNew = true; loadLists(); if (select.length()) openFolder(folder, select); mode = LIST; dirty = true; }
static void folderUp() {
    if (folder == "/") return;
    int a = folder.lastIndexOf('/'); String was = folder.substring(a + 1);
    openFolder(a > 0 ? folder.substring(0, a) : "/", was); bobSpeed += 30;
}
static void removeItem(const String& p, bool isFolder = false) {
    if (locked(p)) return say("Better not", "Dolphfine needs this folder to work.");
    say("Delete?", p.substring(p.lastIndexOf('/') + 1) + (isFolder ? " and everything in it" : "") + " will be gone for good.", [p] {
        busy("Delete", false, [p] { job.step = "Deleting"; return filesDelete(p) || job.fail("Not everything could be deleted."); }, [] { refresh(); });
    });
}
static void renameItem(const FileItem& f) {
    String ext; int dot = f.name.lastIndexOf('.');
    if (!f.folder && dot > 0) ext = f.name.substring(dot);
    String base = f.name.substring(0, f.name.length() - ext.length()), from = filesJoin(folder, f.name);
    ask("New name", [=](const String& typed) {
        String n = fileName(typed) + ext, to = filesJoin(folder, n);
        if (n == ext || to == from) return;
        if (!to.equalsIgnoreCase(from) && SD.exists(to)) return say("Already there", "Something here has that name already.");
        if (!SD.rename(from, to)) return say("That did not work", "The SD card did not accept that name.");
        if (isBin(from)) firmwareMoved(from, to);
        if (clip == from) clip = "";
        refresh(n);
    }, base);
}
static void paste() {
    String from = clip, name = from.substring(from.lastIndexOf('/') + 1), to = filesJoin(folder, name);
    if (!SD.exists(from)) { clip = ""; return say("It is gone", "The copied file does not exist any more."); }
    if (clipCut) {
        if (to == from) { clip = ""; return; }
        if ((to + "/").startsWith(from + "/")) return say("Not possible", "A folder can't go into itself.");
        to = filesFree(to);
        if (!SD.rename(from, to)) return say("That did not work", "Could not move it.");
        if (isBin(from)) firmwareMoved(from, to);
        clip = ""; return refresh(to.substring(to.lastIndexOf('/') + 1));
    }
    to = filesFree(to);
    busy(name, true, [=] { return filesCopy(from, to); }, [to] { refresh(to.substring(to.lastIndexOf('/') + 1)); });
}
static void pin(const String& p) {                     // keep it on top, or not any more
    std::vector<String> v; bool was = false;
    for (auto& s : pins) if (s.equalsIgnoreCase(p)) was = true; else if (SD.exists(s)) v.push_back(s);
    if (!was) v.push_back(p);
    linesWrite(PINS, v); pins = v; loadLists();
}
static String picPath; static int picState = 0;        // 0 = has to be painted, 1 = is on the screen
static void openPicture(const String& p) { picPath = p; picState = 0; mode = PICTURE; dirty = true; }
static void pictureKey(const Key& k) {
    if (k.code == K_ESC || k.code == K_DEL || k.code == K_ENTER) { mode = LIST; return; }
    int by = k.code == K_LEFT || k.code == K_UP ? -1 : k.code == K_RIGHT || k.code == K_DOWN ? 1 : 0, n = items.size();
    List& l = lists[EXPLORER];
    for (int i = 1; by && i < n; i++) {                                  // the next picture in this folder
        int k2 = (l.sel + by * i % n + n) % n;
        if (!items[k2].folder && isPicture(items[k2].name)) { l.scroll = l.sel = k2; return openPicture(filesJoin(folder, items[k2].name)); }
    }
}
static void cardSpace() {
    static uint64_t free, total;
    busy("SD card", false, [] { job.step = "Counting"; return filesSpace(free, total); }, [] {
        auto gb = [](uint64_t b) { return b >= 1ull << 30 ? String(b / 1073741824.0f, 1) + " GB" : String((uint32_t)(b >> 20)) + " MB"; };
        say("SD card", gb(free) + " free\nof " + gb(total) + ", " + String((int)((total - free) * 100 / max<uint64_t>(1, total))) + "% used");
    });
}
// Reading a text file, page by page. We only remember where each page starts.
static String readPath, readText; static std::vector<uint32_t> readAt; static uint32_t readSize = 0; static int readUsed = 0;
static bool readPage() {
    char b[701]; File f = SD.open(readPath); if (!f) return false;
    readSize = f.size(); f.seek(readAt.back());
    int n = max(0, (int)f.read((uint8_t*)b, 700));
    for (int i = 0; i < n; i++) if (!b[i]) b[i] = ' ';
    readText = ""; readText.concat(b, n); readUsed = 0; dirty = true; return true;
}
static void openText(const String& p) {
    readPath = p; readAt = {0};
    if (readPage()) mode = READER; else say("That did not work", "The SD card could not read this file.");
}
static void readKey(const Key& k) {
    if (k.code == K_ESC || k.code == K_DEL) { mode = LIST; decltype(readAt)().swap(readAt); readText = ""; return; }
    if (k.code == K_UP || k.code == K_LEFT) { if (readAt.size() < 2) return; readAt.pop_back(); }
    else if (k.code == K_DOWN || k.code == K_RIGHT || k.code == K_ENTER) {
        if (!readUsed || readAt.back() + readUsed >= readSize) return;
        if (readAt.size() > 1500) readAt.erase(readAt.begin());          // huge file: forget the first pages
        readAt.push_back(readAt.back() + readUsed);
    } else return;
    if (!readPage()) { mode = LIST; say("That did not work", "The SD card could not read this file."); }
}
static void openAppMenu() {
    menu.clear(); menuSel = 0;
    String p = files[lists[APPS].sel];
    menu.push_back({"Start", [p] { play(p); }});
    menu.push_back({same(pins, p) ? "Not on top" : "Keep on top", [p] { pin(p); }});
    if (auto k = sourceOf(p)) { Fw fw = *k; menu.push_back({"Get newest", [fw] { get(fw); }}); menu.push_back({"Older versions", [fw] { versionsOf(fw); }}); }
    menu.push_back({tiles ? "Show as list" : "Show as tiles", [] { tiles = !tiles; prefs.putBool("tiles", tiles); }});
    menu.push_back({byUse ? "Sort A to Z" : "Sort: last used", [] { byUse = !byUse; prefs.putBool("byuse", byUse); loadLists(); }});
    menu.push_back({"Details", [p] {
        File f = SD.open(p); String t = f ? filesSize(f.size()) : String(), about = aboutApp(appName(p)); if (f) f.close();
        if (about.length()) t += "\n" + about;
        if (auto k = sourceOf(p)) t += "\n" + k->repo;
        if (p == loadedPath()) t += "\nLoaded, starts at once";
        say(appName(p), t);
    }});
    menu.push_back({"Start fresh", [p] {
        say("Start fresh?", "Settings and files that " + appName(p) + " saved will be gone. The app stays.", [p] {
            busy("Start fresh", false, [p] { job.step = "Deleting"; return startFresh(p) || job.fail("Not everything could be deleted."); }, [] { refresh(); });
        });
    }});
    menu.push_back({"Show file", [p] { int a = p.lastIndexOf('/'); openFolder(a > 0 ? p.substring(0, a) : "/", p.substring(a + 1)); tab = EXPLORER; }});
    menu.push_back({"Delete", [p] { removeItem(p); }});
    menuOver = LIST; menuAt = millis(); mode = MENU;
}
static void openGetMenu() {                            // Get and the library
    menu.clear(); menuSel = 0;
    if (mode == LIBRARY_LIST) {
        if (lib.count()) {
            int h = libHits[lib.sel]; String name = hitName(h);
            menu.push_back({"Get it", [] { mode = LIBRARY_LIST; getFromLibrary(); }});
            menu.push_back({"Older versions", [h, name] {
                if (h & PICK) { Fw f = offer(h & ~PICK); leaveSearch(); return versionsOf(f); }
                String id = libId(h); if (!id.length()) { mode = LIBRARY_LIST; return; }
                leaveSearch(); showVersions(name, [id] { return versionsLibrary(id, versions); });
            }});
            menu.push_back({isFav(h) ? "Take star away" : "Give a star", [h] { mode = LIBRARY_LIST; libKeepPlace([h] { toggleFav(h); libSearch(); }); }});
        }
        static const char* const BY[3] = {"Sort: popular", "Sort: newest", "Sort: A to Z"};
        for (int i = 0; i < 3; i++) if (i != libSort) menu.push_back({BY[i], [i] { libSort = i; prefs.putUChar("sort", i); openLibrary(false); }});
    } else {
        int s = lists[GET].sel; if (s < 1 || s > (int)offers.size()) return;
        Fw f = offer(s - 1);
        menu.push_back({"Get it", [f] { get(f); }});
        menu.push_back({"Older versions", [f] { versionsOf(f); }});
        menu.push_back({"Details", [f] { say(f.name, f.about + "\nFrom " + f.repo); }});
    }
    menuOver = mode; menuAt = millis(); mode = MENU;
}
static void openMenu() {
    menu.clear(); menuSel = 0;
    int s = lists[EXPLORER].sel;
    if (s < (int)items.size()) {
        FileItem f = items[s]; String p = filesJoin(folder, f.name);
        if (f.folder) menu.push_back({"Open", [p] { lists[EXPLORER].sel = 0; openFolder(p); }});
        else if (isBin(p)) {
            menu.push_back({"Start", [p] { play(p); }});
            if (auto k = sourceOf(p)) { Fw fw = *k; menu.push_back({"Get newest", [fw] { get(fw); }}); }
        }
        else if (isPicture(p)) menu.push_back({"Look at it", [p] { openPicture(p); }});
        else if (isText(p)) menu.push_back({"Read", [p] { openText(p); }});
        if (!locked(p)) {
            if (!f.folder) menu.push_back({"Copy", [p] { clip = p; clipCut = false; }});
            menu.push_back({"Cut", [p] { clip = p; clipCut = true; }});
        }
        if (clip.length()) menu.push_back({"Paste", paste});
        if (!locked(p)) {
            menu.push_back({"Rename", [f] { renameItem(f); }});
            menu.push_back({"Delete", [f, p] { removeItem(p, f.folder); }});
        }
        menu.push_back({"Details", [f, p] {
            String t = f.folder ? String("Folder") : filesSize(f.size);
            if (f.date >> 9 > 1) { char d[16]; snprintf(d, 16, ", %d.%d.%d", f.date & 31, f.date >> 5 & 15, 1980 + (f.date >> 9)); t += d; }
            if (auto k = sourceOf(p)) t += "\n" + k->about;
            if (p == loadedPath()) t += "\nLoaded, starts at once";
            say(f.name, t);
        }});
    } else if (clip.length()) menu.push_back({"Paste", paste});
    menu.push_back({"New folder", [] {
        ask("Name of the folder", [](const String& typed) {
            String n = fileName(typed); if (!n.length()) return;
            if (SD.mkdir(filesFree(filesJoin(folder, n)))) refresh(n); else say("That did not work", "Could not make that folder.");
        });
    }});
    menu.push_back({"Card space", cardSpace});
    menuOver = LIST; menuAt = millis(); mode = MENU;
}

// ---------- keys ----------

static void move(List& l, int by) {
    int n = l.count(); if (!n) return;
    int to = l.sel + by;
    if (to < 0 || to >= n) { if (keysHeld() && n > 3) return; to = (to + n) % n; l.scroll = to - by * 0.6f; }  // round the corner
    l.sel = to; bobSpeed += by * 26; dirty = true;
}
static void jump(List& l, char ch) {
    static String typed; static uint32_t last = 0;
    if (millis() - last > 900) typed = "";
    last = millis(); typed += (char)tolower(ch);
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < l.count(); i++) {
            String t = l.get(i).title; t.toLowerCase();
            if (t.startsWith(typed)) { l.sel = i; dirty = true; return; }
        }
        typed = String((char)tolower(ch));
    }
}
static void setTab(int t) {
    slideDir = t > tab ? 1 : -1; t = (t + 4) % 4;                      // left of Apps is Setup and the other way round slideAt = millis();
    tab = t; bobSpeed += 30; dirty = true;
    if (tab == GET) wifiWarmUp();                       // so a download can start without waiting
}

// Apps as tiles: the arrows go where you expect, at the left and right edge they switch tabs.
static bool gridKey(const Key& k) {
    List& l = lists[APPS]; int n = l.count(), cols = gridCols(), s = l.sel, last = (n - 1) / cols;
    if (k.code == K_UP) s = s >= cols ? s - cols : keysHeld() ? s : min(n - 1, last * cols + s);
    else if (k.code == K_DOWN) s = s + cols < n ? s + cols : s / cols < last ? n - 1 : keysHeld() ? s : s % cols;
    else if (k.code == K_LEFT) { if (s % cols) s--; else return false; }
    else if (k.code == K_RIGHT) { if (s % cols < cols - 1 && s + 1 < n) s++; else return false; }
    else return false;
    if (s != l.sel) bobSpeed += 26;
    l.scroll = l.sel = s; return true;
}
static void handleKey(const Key& k) {
    dirty = true;
    if (game.on) return gameKey(k);
    switch (mode) {
    case LIST: {
        List& l = lists[tab];
        if (tab == APPS && tiles && l.count() && gridKey(k)) break;
        switch (k.code) {
            case K_UP: if (tab == SETUP) setupSel = (setupSel + SETTINGS - 1) % SETTINGS; else move(l, -1); break;
            case K_DOWN: if (tab == SETUP) setupSel = (setupSel + 1) % SETTINGS; else move(l, 1); break;
            case K_LEFT: setTab(tab - 1); break;
            case K_RIGHT: setTab(tab + 1); break;
            case K_TAB:
                if (tab == SETUP && setupSel == SET_DESK) prefs.putBool("desk", !prefs.getBool("desk", true));
                else if (tab == EXPLORER && needCard(nullptr)) openMenu();
                else if (tab == APPS && l.count() && needCard(nullptr) && hasFile(files[l.sel])) openAppMenu();
                else if (tab == GET) openGetMenu();
                break;
            case K_ESC: if (tab == EXPLORER && folder != "/") folderUp(); else setTab(APPS); break;
            case K_DEL: if (l.count()) { if (tab == EXPLORER) removeItem(filesJoin(folder, items[l.sel].name), items[l.sel].folder); else if (tab == APPS && needCard(nullptr) && hasFile(files[l.sel])) removeItem(files[l.sel]); } break;
            case K_CHAR: if (tab == APPS && k.ch >= '1' && k.ch <= '9') { if (k.ch - '1' < l.count()) l.sel = k.ch - '1'; }        // 1 to 9: that app
                         else if (tab == APPS || tab == EXPLORER) jump(l, k.ch);
                         else if (tab == SETUP) { for (int i = 1; i <= SETTINGS; i++) { int s = (setupSel + i) % SETTINGS; if (tolower(SETTING[s][0]) == tolower(k.ch)) { setupSel = s; break; } } }
                         else if (tab == GET) { libFind = String((char)tolower(k.ch)); openLibrary(false); }
                         break;
            case K_ENTER:
                if (tab == APPS) {
                    if (l.count()) play(String(files[l.sel])); else setTab(GET);
                }
                else if (tab == EXPLORER) {
                    if (!needCard(nullptr)) break;
                    if (l.count() && items[l.sel].folder) { String p = filesJoin(folder, items[l.sel].name); l.sel = 0; openFolder(p); }
                    else openMenu();
                }
                else if (tab == SETUP) setup_(setupSel);
                else if (l.sel == 0) { libFind = ""; openLibrary(false); }
                else if (l.sel <= (int)offers.size()) get(offer(l.sel - 1));
                else ask("GitHub project (owner/repo)", addRepo);
                break;
            default: break;
        }
        break;
    }
    case MENU:
        if (k.code == K_UP) menuSel = (menuSel + menu.size() - 1) % menu.size();
        else if (k.code == K_DOWN) menuSel = (menuSel + 1) % menu.size();
        else if (k.code == K_ENTER) { auto f = menu[menuSel].go; mode = LIST; f(); }
        else if (k.code != K_CHAR) mode = menuOver;
        break;
    case CHOICE:
        if (k.code == K_UP) move(pickList, -1);
        else if (k.code == K_DOWN) move(pickList, 1);
        else if (k.code == K_CHAR) jump(pickList, k.ch);
        else if (k.code == K_ENTER) { mode = LIST; auto f = onPick; f(pickList.sel); }
        else if (k.code != K_RIGHT && k.code != K_TAB) mode = LIST;
        break;
    case PICTURE: pictureKey(k); break;
    case NETS:
        if (k.code == K_UP) move(netList, -1);
        else if (k.code == K_DOWN) move(netList, 1);
        else if (k.code == K_DEL && netSaved()) { String s = nets[netList.sel].ssid; say("Forget it?", s + "\nYou can always type the password again.", [s] { wifiForget(s); }); }
        else if (k.code == K_ESC || k.code == K_LEFT || k.code == K_DEL) mode = LIST;
        else if (k.code == K_CHAR) jump(netList, k.ch);
        else if (k.code == K_ENTER) {
            if (netList.sel >= (int)nets.size()) {                       // a hidden one
                ask("Name of the network", [](const String& name) { if (name.length()) ask("Password, empty = none", [name](const String& pw) { join(name, pw); }); });
                break;
            }
            Net n = nets[netList.sel];
            if (n.open) join(n.ssid, ""); else if (wifiIsSaved(n.ssid)) join(n.ssid, "", true); else askPassword(n.ssid);
        }
        break;
    case LIBRARY_LIST:
        if (k.code == K_UP) move(lib, -1);
        else if (k.code == K_DOWN) move(lib, 1);
        else if (k.code == K_ENTER) getFromLibrary();
        else if (k.code == K_RIGHT) { if (lib.count()) libKeepPlace([] { toggleFav(libHits[lib.sel]); libSearch(); }); }
        else if (k.code == K_TAB) openGetMenu();
        else if (k.code == K_CHAR && libFind.length() < 24) { libFind += (char)tolower(k.ch); libSearch(); }
        else if (k.code == K_DEL && libFind.length()) { libFind.remove(libFind.length() - 1); libSearch(); }
        else if (k.code == K_ESC && libFind.length()) { libFind = ""; libSearch(); }
        else if (k.code != K_CHAR) leaveSearch();
        break;
    case WORKING:
        if (canCancel && !job.sealed && k.code == K_ESC) job.cancel = true;
        else if (k.code == K_ENTER && canPlay()) playGame();
        break;
    case MESSAGE:
        if (k.code == K_ENTER && onYes) { auto f = onYes; onYes = nullptr; mode = LIST; f(); }
        else if (k.code == K_ENTER || k.code == K_ESC || k.code == K_DEL) mode = LIST;
        break;
    case POWER:
        if (k.code == K_ESC || k.code == K_DEL) { mode = CHECKUP; checkFine |= 1 << C_BATTERY; }
        else if (k.code == K_ENTER) mvMark = true;
        break;
    case CHECKUP: {
        int by = k.code == K_LEFT ? -1 : k.code == K_RIGHT ? 1 : k.code == K_UP ? -4 : k.code == K_DOWN ? 4 : 0;
        checkSel = (checkSel + by + PARTS) % PARTS;
        if (k.code == K_ENTER) openPart(checkSel);
        else if (k.code == K_ESC || k.code == K_DEL) mode = LIST;
        break;
    }
    case PART:
        if (k.code == K_ENTER && (check.part == C_CARD || check.part == C_WIFI)) { openPart(check.part); break; }
        if (!checkKey(k)) { checkClose(); mode = CHECKUP; led(); } else if (check.part == C_LIGHT) led();
        break;
    case READER: readKey(k); break;
    case WEB_PAGE:
        if (k.code == K_ESC || k.code == K_ENTER) { webStop(); mode = LIST; extrasNew = true; loadLists(); }
        break;
    case INPUT_TEXT:
        if (k.code == K_ENTER) { mode = LIST; auto f = onInput; String t = inputText; f(t); }      // copies, because f may ask the next question
        else if (k.code == K_ESC && k.ch == '`') mode = LIST;
        else if (k.code == K_DEL) { if (inputText.length()) inputText.remove(inputText.length() - 1); }
        else if (k.code != K_TAB && k.ch >= ' ' && inputText.length() < 64) inputText += k.ch;
        break;
    }
}

// Picks the sound from what the key changed, so every screen sounds the same way.
static void onKey(const Key& k) {
    Mode m = mode; int t = tab, s = setupSel, a = lists[tab].sel, b = lib.sel, n = netList.sel, u = menuSel, w = pickList.sel;
    handleKey(k);
    if (tab != t && mode == m) soundPlay(S_TAB);
    else if (k.code == K_ENTER || mode == MENU && m == LIST) soundPlay(m == LIST && t == SETUP && mode == LIST ? S_TOGGLE : S_ENTER);
    else if (m != mode || k.code == K_ESC) soundPlay(S_BACK);
    else if (setupSel != s || lists[tab].sel != a || lib.sel != b || netList.sel != n || pickList.sel != w || menuSel != u || m == INPUT_TEXT || m == READER) soundPlay(S_MOVE);
}

// ---------- painting ----------

static bool glide(float& v, float to, float dt, float speed = 22) {
    float d = to - v; if (d == 0) return false;
    v = fabsf(d) < 0.012f ? to : v + d * min(1.0f, dt * speed);
    return true;
}
static bool tank = false; static uint32_t tankAt = 0;   // the charging picture is on
static int tankTest = -1;                              // remote control: pretend this percentage
static uint32_t painted = 0;                          // when
static uint32_t workUs = 0, workFrom = 0, readyAt = 0;   // time spent painting since the last look, when the first list was there
static uint32_t paintUs = 0, pushUs = 0;              // slowest times, for testing
static uint32_t loadPics = 0, loadGap = 0, loadFrom = 0, loadLast = 0, loadHand = 0, loadAt = 0, loadBig[4]; static const char* loadStep = "";               // the loading screen: how many pictures, and the longest wait between two
static void countPic() { uint32_t now = millis(); if (!loadPics++) loadFrom = now; else { uint32_t g = now - loadLast; loadBig[g < 50 ? 0 : g < 100 ? 1 : g < 200 ? 2 : 3]++; if (g > loadGap) { loadGap = g; loadAt = job.done; loadStep = job.step; } } loadLast = now; }
// "Downloading, 2.7 of 4.4 MB" and how long it will still take
static float loadPart() { return job.total ? min(1.0f, (float)job.done / job.total) : -1; }
static String loadDetail() {
    static uint32_t total = 0, from = 0, start = 0, shown = 0; static int left = -1;
    if (!job.total) { total = 0; return ""; }
    if (total != job.total || job.done < start) { total = job.total; from = millis(); start = job.done; left = -1; shown = 0; }
    uint32_t ms = millis() - from, got = job.done - start;
    if (ms > 2500 && got > total / 50 && millis() - shown > 1000) { shown = millis(); left = (uint64_t)ms * (total - min((uint32_t)job.done, total)) / got / 1000 + 1; }
    String time = left < 0 ? String() : left < 60 ? String(left) + " s left" : String((left + 30) / 60) + " min left";
    if (!canCancel) return time;                          // copying: the megabytes would only confuse
    return String(job.done / 1048576.0f, 1) + " of " + String(total / 1048576.0f, 1) + " MB" + (time.length() ? "  " + time : time);
}
static void paintAppsTab(const String& hint) {
    if (tiles && !files.empty() && sdOk) paintGrid(lists[APPS], gridTop, tabGlide, bob, hint.length() ? "Enter: start" : "", bat);
    else paintApps(lists[APPS], tabGlide, bob, hint, bat);
}
static void paintLibrary() { paintList(lib, 0, 0, bob, mode == MENU ? String() : hitHave() ? String("You have it. Enter: show it") : background ? String("Getting the newest list..") : String("Enter: get  Tab: more  >: star"), bat); }
static void paint() {
    if (loader && (mode != WORKING || game.on)) loaderEnd();
    Hold hold;                                                             // while the chip gets erased, loader.cpp paints
    uint32_t t0 = micros();
    if (game.on) paintGame(game, title, mode != WORKING ? -1 : job.total ? (int)(100.0f * job.done / job.total) : 0, mode == WORKING && job.finished);
    else if (tank) paintCharging(tankTest >= 0 ? tankTest : bat, tween ? (millis() - tankAt) / 1000.0f : 9.3f);
    else
    switch (mode) {
    case LIST: {
        if (tab == SETUP) { paintSetup(setupView(), setupSel, setupScroll, tabGlide, bob, bat); break; }
        if (tab == APPS) { paintAppsTab(files.empty() ? "Enter: go to Get" : "Enter: start  Tab: more  > tabs"); break; }
        if (tab == EXPLORER) {
            bool f = lists[EXPLORER].count() && items[lists[EXPLORER].sel].folder;
            paintExplorer(lists[EXPLORER], items, folder, readyFile, tabGlide, bob, !sdOk ? "Enter: look again   < > tabs" : f ? "Enter: open  Tab: options  esc: up" : "Enter: options   esc: up", bat);
            break;
        }
        String hint = lists[GET].sel == 0 ? "Type to search   < > tabs" : lists[GET].sel > (int)offers.size() ? "Enter: type it   < > tabs" : "Enter: download  Tab: more  < > tabs";
        paintList(lists[tab], tab, tabGlide, bob, hint, bat); break;
    }
    case MENU: {
        if (menuOver == LIBRARY_LIST) paintLibrary();
        else if (tab == APPS) paintAppsTab("");
        else if (tab == GET) paintList(lists[GET], tab, tabGlide, bob, "", bat);
        else paintExplorer(lists[EXPLORER], items, folder, readyFile, tabGlide, bob, "", bat);
        std::vector<const char*> names; for (auto& m : menu) names.push_back(m.name);
        paintMenu(names, menuSel, tween ? (millis() - menuAt) / 1000.0f : 1); break;
    }
    case NETS: paintList(netList, 0, 0, bob, netSaved() ? "Enter: connect  Del: forget" : "Enter: connect   esc: back", bat); break;
    case LIBRARY_LIST: paintLibrary(); break;
    case CHOICE: paintList(pickList, 0, 0, bob, "Enter: get this one   esc: back", bat); break;
    case PICTURE:
        if (picState) return;                                             // it stays as it is
        paintProgress(picPath.substring(picPath.lastIndexOf('/') + 1), "Opening", -1, "", ""); screenPush(); picState = 1;
        if (!paintPicture(picPath, "< >: next picture   esc: back")) {
            if (wifiConnected() && !job.running) { wifiRest(); if (paintPicture(picPath, "< >: next picture   esc: back")) break; }     // png needs one big piece of memory, Wi-Fi may sit on it
            text("Can't show this picture", W / 2, 50, F_ROW, TFT_WHITE, lgfx::middle_center); String e = picPath; e.toLowerCase(); text(e.endsWith(".png") && ESP.getMaxAllocHeap() < 60000 ? "Not enough memory. Switch off and on." : e.endsWith("g") && !e.endsWith(".png") ? "Broken, or a \"progressive\" JPG" : "Broken, or a kind I don't know", W / 2, 72, F_SMALL, TFT_WHITE, lgfx::middle_center);
        }
        break;
    case WORKING:
        paintProgress(title, job.cancel ? "Stopping" : (const char*)job.step, loadPart(), loadDetail(), canPlay() ? "Enter: play   esc: stop" : canCancel && !job.sealed ? "esc: stop" : "Keep it switched on", !canCancel || job.erases);
        break;
    case MESSAGE: paintMessage(title, message, onYes ? "Enter: yes   esc: no" : "Enter: ok"); break;
    case POWER: paintPower(mvLog, mvCount, (int)batMv, bat, charging, HWCDC::isPlugged(), "Enter: cable moved   esc: back"); break;
    case CHECKUP: paintCheckup(checkSel, tween ? (millis() - checkAt) / 1000.0f : 9); break;
    case PART: paintPart(); break;
    case WEB_PAGE: { int n = webMoved(); paintWeb(webAddress(), webCode(), n ? String(n) + (n == 1 ? " file moved" : " files moved") : String("Same Wi-Fi needed"), "esc: close the page"); break; }
    case INPUT_TEXT: paintInput(title, inputText, "Enter: done   esc: back   Aa: capital", keysCapital()); break;
    case DESK: return;                                                    // desk.cpp paints
    case READER: readUsed = paintReader(readPath.substring(readPath.lastIndexOf('/') + 1), readText, readAt.back(), readSize); break;
    }
    if (!game.on && !tank) { if (mode == LIST && slideAt && tween) paintSlide((millis() - slideAt) / (float)TWEEN_MS[tween], slideDir); paintLeap(); }
    uint32_t t1 = micros(); screenPush(); if (mode == WORKING) { countPic(); loaderSeen(micros()); }
    workUs += micros() - t0; paintUs = max(paintUs, t1 - t0); pushUs = max(pushUs, (uint32_t)micros() - t1);
}

// ---------- remote control from the PC (tools/remote.py), for testing ----------

static uint32_t holdPreview = 0;
static float leanTest = 0, tiltX = 0, tiltY = 0, tiltZ = 0;
static void tellCrash();
static uint32_t latWorst = 0, latSum = 0, latCount = 0;
static void remote() {
    while (usbHas()) {
        char ch = usbRead(); Key k;
        switch (ch) {
            case '\xD5': { uint32_t t = micros(); deskPacket(); workUs += micros() - t; } if (desk.leave) return; continue;                                                         // from Dolphfine Desk on the PC
            case 'Y': case 'y': { delay(2); int n = usbRead() - '0'; if (keysRaw && n >= 0 && n <= 56) keysRaw(n, ch == 'Y'); continue; }      // PC desk: pretend a key goes down (Y) or up (y)
            case 'U': k.code = K_UP; k.ch = ';'; break;
            case 'D': k.code = K_DOWN; k.ch = '.'; break;
            case 'L': k.code = K_LEFT; k.ch = ','; break;
            case 'R': k.code = K_RIGHT; k.ch = '/'; break;
            case 'E': k.code = K_ENTER; k.ch = '\n'; break;
            case 'B': k.code = K_ESC; k.ch = '`'; break;
            case 'N': k.code = K_TAB; k.ch = '\t'; break;
            case 'X': k.code = K_DEL; k.ch = '\b'; break;
            case 'T': delay(2); k.code = K_CHAR; k.ch = usbRead(); break;
            case 'S': Serial.write("PIC!"); { uint8_t* p = (uint8_t*)screenPixels(); for (size_t i = 0; i < 64800; ) i += Serial.write(p + i, min<size_t>(1024, 64800 - i)); } Serial.flush(); continue;
            case 'C': delay(2); tankTest = (usbRead() - '0') * 11; tank = true; tankAt = millis(); continue;               // preview: C0..C9 charging picture
            case 'G': busy("Practice", true, [] { job.step = "Testing"; for (job.total = 600; job.done < 600 && !job.cancel; job.done = job.done + 1) delay(100); return job.done == 600 || job.fail(""); }, [] { mode = LIST; dirty = true; }); continue;   // a pretend download of a minute
            case 'F': if (job.running || mode != LIST) continue; noCard = true; sdOk = false; listNew = extrasNew = true; loadLists(); dirty = true; continue;               // pretend there is no SD card until the next start
            case 'K': { if (!sdOk || files.empty() || files[lists[APPS].sel][0] != '/') continue; loadPics = loadGap = 0; memset(loadBig, 0, sizeof loadBig); { uint32_t a, b; loaderStats(a, b); } String f = files[lists[APPS].sel]; busy(saveName(f), false, [f] { return installFirmware(f); }, [] { mode = LIST; dirty = true; uint32_t hand, gap; loaderStats(hand, gap); Serial.printf("\nloading: %u + %u pictures in %u ms, longest gap %u ms\n", loadPics, hand, loadLast - loadFrom, gap); Serial.printf("without those made while erasing: longest %u ms at %u of %u (%s), %u below 50 ms, %u below 100, %u below 200, %u above\n", loadGap, loadAt, job.total, loadStep, loadBig[0], loadBig[1], loadBig[2], loadBig[3]); }); continue; }   // really copies the selected app, but does not start it
            case 'V': for (uint32_t i = mvCount > MV_LOG ? mvCount - MV_LOG : 0; i < mvCount; i++) { uint16_t v = mvLog[i % MV_LOG]; Serial.printf("%u %u %d %d %d\n", i * 2, v & MV_VALUE, !!(v & MV_CHARGING), !!(v & MV_PC), !!(v & MV_MARK)); } Serial.println("end"); continue;   // second, mV, charging, pc, mark
            case 'J': leapT = 0; continue;                                                                                      // jump, dolphin
            case 'Q': { delay(2); leanTest = (usbRead() - '5') * 0.12f; continue; }                                         // Q0..Q9: pretend it is tilted, Q5 = flat
            case 'Z': WiFi.disconnect(); continue;                                                                             // pretend the Wi-Fi breaks
            case 'P': paintSplash(1); screenPush(); holdPreview = millis() + 2500; dirty = true; continue;                      // preview: start screen
            case 'W': paintProgress("Bruce", "Downloading", .62f, "2.7 of 4.4 MB  9 s left", "esc: stop"); screenPush(); holdPreview = millis() + 2500; dirty = true; continue;
            case 'M': {                                                                                                        // how long does every screen take to paint?
                auto t = [](const char* n, std::function<void()> f) { uint32_t a = micros(); for (int i = 0; i < 20; i++) f(); Serial.printf("%s=%uus ", n, (unsigned)(micros() - a) / 20); };
                t("apps", [] { paintApps(lists[APPS], 0, 0, "Enter: start  Tab: more", 50); }); t("tiles", [] { paintGrid(lists[APPS], 0, 0, 0, "Enter: start", 50); });
                t("explorer", [] { paintExplorer(lists[EXPLORER], items, folder, "", 1, 0, "Enter: open", 50); }); t("get", [] { paintList(lists[GET], 2, 2, 0, "Enter: download", 50); });
                t("setup", [] { paintSetup(setupView(), setupSel, setupScroll, 3, 0, 50); }); t("slide", [] { paintSlide(0.3f, 1); }); t("menu", [] { paintMenu({"Start", "Delete"}, 0, 1); });
                t("load", [] { paintProgress("Bruce", "Downloading", .5f, "", ""); }); t("lists", [] { loadLists(); }); t("push", screenPush); Serial.println(); dirty = true; continue;
            }
            case 'I':
                Serial.printf("\nbusy=%u%% temp=%.1f cpu=%u ready=%ums", (unsigned)(workUs / max<uint32_t>(1, (millis() - workFrom) * 10)), temperatureRead(), (unsigned)getCpuFrequencyMhz(), (unsigned)readyAt); workUs = 0; workFrom = millis();
                Serial.printf("\nmode=%d tab=%d sd=%d wifi=%d heap=%u lowest=%u battery=%d%% %dmV pc=%d charging=%d ear=%d light=%u tilt=%.2f/%.2f/%.2f paint=%u push=%u block=%u keys=%u avg=%.1fms worst=%.1fms spare=%u loop=%u step=%s done=%u/%u err=%s\n", mode, tab, sdOk,
                    wifiConnected(), ESP.getFreeHeap(), ESP.getMinFreeHeap(), bat, (int)batMv, HWCDC::isPlugged(), charging, (int)check.hz, level, tiltX, tiltY, tiltZ, paintUs, pushUs, ESP.getMaxAllocHeap(), latCount, latCount ? latSum / 1000.0 / latCount : 0, latWorst / 1000.0, job.spare, uxTaskGetStackHighWaterMark(nullptr), job.step, job.done, job.total, job.error.c_str());
                tellCrash();
                latWorst = latSum = latCount = paintUs = pushUs = 0; continue;
            default: continue;
        }
        keysInject(k);
    }
}

// ---------- start and main loop ----------

// We never set a time zone. The C library would look for one and bring 8 KB along for reading it (see platformio.ini).
extern "C" void __wrap__tzset_unlocked_r(struct _reent*) {}

// If it ever crashes, remember where. The key "I" of the remote control shows it after the restart.
static RTC_NOINIT_ATTR struct { uint32_t magic, n, at[16]; char why[40]; } crash;
static void onCrash(arduino_panic_info_t* i, void*) {
    crash.magic = 0xD01F; strlcpy(crash.why, i->reason ? i->reason : "?", sizeof crash.why);
    crash.n = min<uint32_t>(16, i->backtrace_len); for (uint32_t k = 0; k < crash.n; k++) crash.at[k] = i->backtrace[k];
}
static void tellCrash() {
    Serial.printf("reset=%d", esp_reset_reason());
    if (crash.magic == 0xD01F) { Serial.printf(" crash=%s at", crash.why); for (uint32_t k = 0; k < min<uint32_t>(16, crash.n); k++) Serial.printf(" %x", crash.at[k]); }
    Serial.println();
}

// The water gets its push from the hand that holds it. A hard shake makes the dolphin jump.
static bool feels = false;
static void feel(float dt) {
    static uint32_t at = 0, shookAt = 0; static float lean = 0; static int shakes = 0;
    if (feels && millis() - at >= 20) {
        at = millis();
        float ox = tiltX, oy = tiltY, oz = tiltZ;
        if (motionRead(tiltX, tiltY, tiltZ)) {
            float want = constrain(-tiltX / max(0.35f, sqrtf(tiltY * tiltY + tiltZ * tiltZ)), -0.6f, 0.6f);
            if (fabsf(want - lean) > 0.025f) lean += (want - lean) * 0.35f;                // a hand is never quite still, that does not count
            float jerk = fabsf(tiltX - ox) + fabsf(tiltY - oy) + fabsf(tiltZ - oz);
            if (millis() - shookAt > 500) shakes = 0;
            if (jerk > 1.3f) { shookAt = millis(); if (++shakes >= 4 && leapT < 0) { shakes = 0; leapT = 0; soundPlay(S_TAB); } }
        }
    }
    water.lean = constrain(lean + leanTest, -0.6f, 0.6f);
    if (!loader) water.step(dt);                                             // or the loading picture moves it
}
// Shows the start picture until `until` milliseconds after `shown`. Gives back the key that was pressed, 0 = none
static char splash(uint32_t shown, uint32_t until) {
    uint32_t from = millis(), last = from; int out = 0;
    if (!tween) {                                                         // still: just the picture
        paintSplash(1.2f); screenPush();
        while (millis() - shown < until) { Key k = keysRead(); if (k.code != K_NONE) return k.ch ? k.ch : 1; delay(5); }
        return 0;
    }
    while (millis() - shown < until || (tween > 1 && millis() - from < 700)) {
        Key k = keysRead(); if (k.code != K_NONE) return k.ch ? k.ch : 1;
        uint32_t now = millis(); float t = (now - from) / 1000.0f;
        feel((now - last) / 1000.0f); last = now;
        if (out < 3 && t > 0.08f + out * 1.0f) { water.push(out ? 200 : 150, out ? 9 : 16); out++; }     // it splashes when it comes up, then plays
        paintSplash(t); screenPush();
    }
    return 0;
}

void setup() {
    set_arduino_panic_handler(onCrash, nullptr);
    if (esp_reset_reason() == ESP_RST_POWERON) crash.magic = 0;
    Serial.setTxBufferSize(512);
    Serial.begin(115200); Serial.setTxTimeoutMs(200); usbBegin();
    prefs.begin("dolphfine", false, "dolph"); tween = prefs.getUChar("tween", 2) & 3; tiles = prefs.getBool("tiles"); byUse = prefs.getBool("byuse"); dim = prefs.getUChar("dim") % 3; look();
    loaderBegin(); screenBegin();
    paintSplash(0); screenPush(); light();
    uint32_t shown = millis();
    bool keys = keysBegin();
    soundBegin(); soundLoud(soundLevel()); soundPlay(S_START);
    analogSetPinAttenuation(PIN_BATTERY, ADC_11db); battery();
    feels = motionBegin();

    if (isGuest()) {                                                  // a new Dolphfine: it moves in first
        sdBegin();
        static auto go = [] { busy("Dolphfine " + String(VERSION), false, moveIn, goHome); onRetry = goHome; };     // after a failed try the start does it once more
        String have = prefs.getString("ver");
        if (newerThan(have, VERSION)) say("Older Dolphfine", "This is version " + String(VERSION) + ", you have " + have + ". Really go back to the old one?", go); else go();
        return;
    }
    if (prefs.getString("ver") != VERSION) prefs.putString("ver", VERSION);
    char pressed = 0;
    if (prefs.getBool("auto") && somethingLoaded()) {                 // any key stops the auto start
        if (!(pressed = splash(shown, 3000))) startLoadedFirmware();
    }
    libSort = prefs.getUChar("sort", 0) % 3;
    sdOk = sdBegin();
    loadLists();
    readyAt = millis();
    if (!pressed) pressed = splash(shown, tween > 1 ? 3000 : 600);                      // it loads faster, but it is too nice to miss. Any key skips it
    if (pressed >= '1' && pressed <= '9' && pressed - '1' < (int)files.size()) play(String(files[pressed - '1']));      // 1 to 9: start that app right away
    if (!keys) say("Keyboard problem", "The keyboard chip does not answer. Dolphfine is made for the Cardputer ADV.");
}

void loop() {
    static uint32_t last = micros(), awake = millis(), ledAt = 0;
    static bool sleepy = false;                                       // only darker, it never switches off by itself
    uint32_t pressedAt = 0;
    remote();
    static const bool guest = isGuest(); if (guest && mode == LIST) goHome();                          // a guest never opens Apps, it would erase itself
    // PC desk: opens when the PC says hello and nobody uses the launcher, or right after the cable went in
    static bool cable = false; static uint32_t cableAt = 0, goneAt = 0;
    if (HWCDC::isPlugged()) { goneAt = millis(); if (!cable) { cable = true; cableAt = millis(); } } else if (millis() - goneAt > 1000) cable = false;
    if (mode == LIST && !game.on) deskHello(VERSION);
    if (desk.asked) {
        desk.asked = false; const uint32_t idle = millis() - awake;
        if (idle > 60000) desk.byHand = false;
        const bool plugged = cable && millis() - cableAt < 15000 && (int32_t)(awake - cableAt) <= 0 && idle > 2000;     // and no key since then
        if (mode == LIST && !game.on && !job.running && !desk.byHand && (idle > 20000 || plugged) && prefs.getBool("desk", true)) openDesk();
    }
    if (mode == DESK) {
        static bool inside = false, rested = false;
        if (!inside) { inside = true; rested = false; sleepy = false; tank = false; tankTest = -1; }
        deskHello(VERSION);
        static uint32_t at = 0; if (millis() - at > 1000) { at = millis(); battery(); }
        for (Key k = keysRead(); k.code != K_NONE; k = keysRead()) desk.leave |= desk.alone;     // the keyboard goes to deskKey(), these come from the PC
        deskStep(bat, (int)batMv, charging);
        if (!rested && !job.running) { rested = true; wifiRest(); }
        if (desk.leave) { deskClose(); inside = false; mode = LIST; dirty = true; awake = millis(); light(); ledAt = millis(); return; }
        if (desk.fresh) { desk.fresh = false; light(LEVELS[desk.alone ? 0 : desk.bright]); ledAt = millis(); }
        else if (ledFull && millis() - ledAt > 3000) { ledAt = millis(); led(); }
        keysWait(desk.alone ? 20 : 1);
        return;
    }
    keysTyping = mode == INPUT_TEXT;
    static bool capital = false; if (keysCapital() != capital) { capital = !capital; dirty = true; }
    for (Key k = keysRead(); k.code != K_NONE; k = keysRead()) {
        awake = millis();
        if (sleepy) { light(); sleepy = false; dirty = true; continue; }  // first key only wakes the screen
        if (tank) {                                                       // the next one closes the charging picture
            if (!k.again) { tank = false; tankTest = -1; dirty = true; }
            continue;
        }
        if (!pressedAt) pressedAt = k.at;
        int was = tab;
        onKey(k);
        if (!k.again) water.push(screenTabX(), tab != was ? 7 : 3);
    }
    static bool rang = false;
    bool wait = game.on && !background;                                   // while you play, a finished download waits for you
    if (job.finished && wait && !rang) { rang = true; soundPlay(job.ok ? S_DONE : S_ERROR); }
    if (job.finished && !wait) {
        job.finished = false;
        if (background) {
            bool picks = listGetting;
            background = listGetting = false; dirty = true;
            if (picks) { listAt = millis() | 1; listNew |= job.ok; }
            else if (job.ok) libAt[libGetting] = millis() | 1;
            if (picks && !queued && (mode == LIBRARY_LIST || (mode == MENU && menuOver == LIBRARY_LIST))) libRefresh();
            else if (queued) { auto q = queued; queued = nullptr; q(); }
            else if (mode == LIBRARY_LIST || (mode == MENU && menuOver == LIBRARY_LIST)) libStale = job.ok && libGetting == (libSort == 1);
            return;
        }
        awake = millis();
        bool quiet = rang; rang = false;
        if (!job.ok && !sdOk) { loadLists(); dirty = true; }
        if (job.ok) { if (job.total) { if (!quiet) soundPlay(S_DONE); leapT = 0; } onDone(); }
        else if (job.error.length()) { if (!quiet) soundPlay(S_ERROR); auto again = onRetry; onRetry = nullptr; say("That did not work", job.error + (again ? " Enter: try again." : ""), again); }
        else { mode = LIST; dirty = true; }
    }

    uint32_t now = micros(); float dt = min(0.05f, (now - last) / 1e6f); last = now;
    List& l = mode == NETS ? netList : mode == LIBRARY_LIST ? lib : mode == CHOICE ? pickList : lists[tab];
    if (mode == LIST || mode == NETS || mode == CHOICE || mode == LIBRARY_LIST) {
        if (tab == APPS && tiles) {
            int row = lists[APPS].sel / gridCols(); gridRow = constrain(gridRow, max(0, row - 1), row); dirty |= glide(gridTop, gridRow, dt);
        }
        dirty |= glide(l.scroll, l.sel, dt);
        dirty |= glide(tabGlide, tab, dt, TWEEN_GLIDE[tween]);
        if (tab == SETUP) dirty |= glide(setupScroll, constrain(setupSel - 1, 0, SETTINGS - setupRows()), dt);   // next row stays visible
        if (fabsf(bob) > 0.3f || fabsf(bobSpeed) > 2) {               // the dolphin bobs like on a spring
            bobSpeed += (-bob * 90 - bobSpeed * 7) * dt; bob += bobSpeed * dt; dirty = true;
        } else if (bob) { bob = bobSpeed = 0; dirty = true; }
    }
    static uint32_t partAt = 0;
    if (mode == PART) { checkStep(dt); if (millis() - partAt > 33) { partAt = millis(); dirty = true; } }
    if (mode == POWER || mode == PART || mode == PICTURE) awake = millis();                              // stays bright, so Enter always sets a mark
    if (mode == WEB_PAGE) {
        static int seen = 0; static String shown;
        if (webMoved() != seen || webCode() != shown) { seen = webMoved(); shown = webCode(); dirty = true; awake = millis(); }
        String f = webWantsStart();
        if (f.length()) { delay(300); webStop(); mode = LIST; extrasNew = true; loadLists(); play(f); }
    }
    static uint32_t movingAt = 0;
    if (screenMoving() && (mode == LIST || mode == LIBRARY_LIST || mode == CHOICE) && millis() - movingAt > 25) { movingAt = millis(); dirty = true; }
    if (libStale && mode == LIBRARY_LIST) { libStale = false; libKeepPlace([] { libLoad(); }); dirty = true; }     // not under an open menu
    if (mode == LIST) libStale = false;
    if (mode == LIST && listNew && !game.on) { loadLists(); dirty = true; }
    if (mode == LIST && tab == GET) listRefresh();
    autoUpdate(millis() - awake);
    if (game.on && !game.over) {
        Game::Event e = game.step(dt); dirty = true;
        if (e == Game::FISH) soundPlay(S_TAB);
        if (e == Game::CRASH) { soundPlay(S_BACK); if (game.best > prefs.getInt("best")) prefs.putInt("best", game.best); }
    }
    static uint32_t busyAt = 0;
    if (mode == WORKING && millis() - busyAt > 40) { busyAt = millis(); dirty = true; awake = millis(); }
    static uint32_t batAt = 0; static bool told = false;
    if (millis() - batAt > 1000) { batAt = millis(); battery(); }
    if (bat < 0 && !told && !game.on && mode == LIST && millis() > 6000) {
        told = true;                                              // only once ever, the plug in the corner says it too
        if (!prefs.getBool("cable")) { prefs.putBool("cable", true); say("On the cable", "The battery is full, or the power switch is off. It only charges with the switch on."); }
    }
    static uint32_t slowAt = 0; static bool wifiWas = false;
    if (millis() - slowAt > 1000) { slowAt = millis(); if (wifiConnected() != wifiWas) { wifiWas = !wifiWas; dirty = true; } }

    // Everything that moves by itself. It rests when the water is still, and when the screen is dimmed.
    if (!sleepy || tank) feel(dt);
    static uint32_t movedAt = 0, finAt = 0;
    if (!tween) { water = {}; finX = -99; leapT = -1; bob = bobSpeed = 0; }                    // Setup > Motion: still
    bool open = mode != WEB_PAGE && mode != POWER && mode != PART && mode != CHECKUP && mode != READER && mode != PICTURE && !game.on && !tank && !sleepy;
    if (leapT >= 0) {
        float before = leapT; leapT += dt;
        if (before < 0.05f && leapT >= 0.05f) water.push(46, 14);
        if (before < 0.95f && leapT >= 0.95f) water.push(194, 14);
        if (leapT > 1.75f) { leapT = -1; dirty = true; }
    }
    if (finX > -40) { finX += dt * 38; water.push(finX, 9 * dt); if (finX > 270) finX = -99; }
    else if (mode == LIST && open && millis() - awake > 7000 && millis() - finAt > 45000) { finAt = millis(); finX = -20; }
    if (millis() - slideAt < TWEEN_MS[tween] + 40 || (mode == CHECKUP && millis() - checkAt < 450) || millis() - menuAt < 200) dirty = true;
    if (screenCharging != charging) { screenCharging = charging; dirty = true; }
    if (open && (leapT >= 0 || finX > -40 || water.moving()) && millis() - movedAt > (leapT < 0 && finX > -40 ? 50 : 33)) { movedAt = millis(); dirty = true; }

    if (dirty && (!holdPreview || millis() > holdPreview)) {
        holdPreview = 0;
        dirty = false; paint(); painted = millis();
        if (pressedAt) { uint32_t d = micros() - pressedAt; latWorst = max(latWorst, d); latSum += d; latCount++; }
    } else keysWait(dirty || millis() - painted < 100 ? 2 : 8);         // a key wakes it up at once

    // Cool and quiet: Wi-Fi naps when nothing is loading and goes off when nobody needs it.
    // (Don't call setCpuFrequencyMhz() to save power: USB stops answering, tried with 80 and 160 on 2026-12-29.)
    static uint32_t online = 0; static bool full = false;
    if (job.running || mode == WEB_PAGE || !wifiConnected() || tab == GET || mode != LIST) online = millis();
    if (bool want = job.running || mode == WEB_PAGE; wifiConnected() && want != full) { full = want; wifiFull(full); }
    if (!wifiConnected()) full = false;
    if (millis() - online > 90000) { online = millis(); wifiRest(); dirty = true; }

    // Charging picture: right after you plug in, or when nobody pressed a key for 20 seconds
    static bool was = false; static uint32_t drawn = 0;
    uint32_t idle = millis() - awake;
    bool may = charging && mode == LIST && !game.on;
    if (!tank && may && (idle > 20000 || (!was && idle > 2000))) { tank = true; tankAt = millis(); }
    if (tank && !may && tankTest < 0) { tank = false; dirty = true; }
    was = charging;
    if (tank && (tween ? millis() - drawn > 33 : millis() - drawn > 1000)) { drawn = millis(); dirty = true; }
    if (!sleepy && idle > DIM_MS[dim]) { sleepy = true; light(LEVELS[0]); }   // 95 looked like switched off
    if (ledFull && millis() - ledAt > 3000) { ledAt = millis(); led(); }   // in case the LED missed it
}
