// Dolphfine, a launcher by @lightskip. This file decides what happens when you press a key.
#include "files.h"
#include "game.h"
#include "install.h"
#include "job.h"
#include "keys.h"
#include "list_data.h"
#include "net.h"
#include "screen.h"
#include "charge.h"
#include "check.h"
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

constexpr const char* VERSION = "1.4";
constexpr int PIN_LED = 21, PIN_BATTERY = 10;

enum Mode { LIST, MENU, NETS, LIBRARY_LIST, WORKING, MESSAGE, INPUT_TEXT, WEB_PAGE, POWER, CHECKUP, PART };
static Mode mode = LIST;
static bool dirty = true, sdOk = false;
enum Tab { APPS, EXPLORER, GET, SETUP };
static int tab = APPS;
static float tabGlide = 0, bob = 0, bobSpeed = 0;
static int slideDir = 1; static uint32_t slideAt = 0, menuAt = 0, checkAt = 0;
static uint8_t tween = 2; static const uint16_t TWEEN_MS[4] = {0, 140, 260, 520}; static const float TWEEN_GLIDE[4] = {1000, 34, 20, 9};     // off, fast, normal, slow
   // the page that washes in, the little menu that opens
static List lists[4], netList, lib;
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
static bool canCancel = false;
static bool background = false;                          // a job runs without the loading screen
static std::function<void()> queued;                     // waits until that one has stopped

// ---------- light, battery ----------

// The LED gets its power from the same pin that dims the screen (G38). While the screen is dimmed that power
// flickers and the LED reads wrong colours. So: full power for a blink (0.4 ms), send the colour, dim again.
static uint8_t level = 0;
static void led() {
    uint32_t v = mode == PART && check.part == C_LIGHT ? checkLight() : LIGHT[prefs.getUChar("color", 1) % LIGHTS].rgb;               // 1 = light blue
    auto soft = [](uint8_t x) { return (uint8_t)(x * x / 255 * 2 / 5); };      // the eye sees dark tones too bright
    screenLight(255); delayMicroseconds(60);
    rgbLedWrite(PIN_LED, soft(v >> 16), soft(v >> 8), soft(v));
    delayMicroseconds(300);                                                    // the LED takes the colour over after this pause
    screenLight(level);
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
    job.done = job.total = 0; job.error = ""; job.step = ""; job.cancel = job.finished = job.ok = false; job.running = true;
    xTaskCreatePinnedToCore([](void*) {
        bool ok = w();
        job.spare = uxTaskGetStackHighWaterMark(nullptr);
        job.ok = ok; job.running = false; job.finished = true;
        vTaskDelete(nullptr);
    }, "job", 8192, nullptr, 1, nullptr, 0);
}
static void busy(const String& t, bool cancelable, std::function<bool()> work, std::function<void()> done) {
    if (background) {                                     // only one job at a time: stop the quiet one first
        job.cancel = true; title = t; canCancel = false; mode = WORKING; dirty = true;
        queued = [=] { busy(t, cancelable, work, done); };
        return;
    }
    title = t; canCancel = cancelable; onDone = done; mode = WORKING; dirty = true;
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

static void addLine(String s) {
    s.trim(); if (!s.length() || s[0] == '#') return;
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
    String n = name; n.toLowerCase(); size_t best = 0; String about;
    if (n.startsWith("dolphfine")) { if (n.indexOf("chess") > 0) return "Alone, with a friend, or puzzles"; if (n.indexOf("sonar") > 0) return "Measures distance with sound"; }
    for (auto& k : catalog) {
        String w = k.name; w.toLowerCase();
        for (int pass = 0; pass < 2; pass++) {                 // the whole name, or its first word if that is long enough to mean something
            if (pass) { int e = 0; while (e < (int)w.length() && isalpha(w[e])) e++; w.remove(e); if (w.length() < 4) break; }
            if (w.length() > best && n.indexOf(w) >= 0) { best = w.length(); about = k.about; }
        }
    }
    return about;
}
static void loadLists() {
    // Get
    static size_t picks = 0;
    if (listNew) {                                     // the newest list from the card, or the one packed into Dolphfine
        listNew = false; catalog.clear();
        if (sdOk) if (File f = SD.open(LIST_FILE)) while (f.available() && catalog.size() < 60) addLine(f.readStringUntil('\n'));
        if (catalog.empty()) for (const char *a = PICKS, *b; (b = strchr(a, '\n')); a = b + 1) { String l; l.concat(a, b - a); addLine(l); }
        picks = catalog.size();
    }
    catalog.resize(picks);
    if (sdOk) if (File f = SD.open(String(DIR) + "/my-list.txt")) while (f.available()) addLine(f.readStringUntil('\n'));
    // The SD card
    files.clear();
    std::vector<FileItem> found;
    if (sdOk) for (const char* dir : {DIR, "/"}) {
        filesList(dir, found);
        for (auto& f : found) if (!f.folder && isBin(f.name)) files.push_back(filesJoin(dir, f.name));
    }
    found = {};
    openFolder(folder, lists[EXPLORER].sel < (int)items.size() ? items[lists[EXPLORER].sel].name : String());
    // Apps: the loaded one first, then A to Z
    List& a = lists[APPS]; String was = a.sel < (int)a.rows.size() ? a.rows[a.sel].title : String(), ready = loadedPath();
    std::sort(files.begin(), files.end(), [&](const String& x, const String& y) {
        return (x == ready) != (y == ready) ? x == ready : strcasecmp(appName(x).c_str(), appName(y).c_str()) < 0; });
    a.rows.clear();
    for (auto& f : files) {
        String name = appName(f), about = aboutApp(name);
        if (!about.length()) { File x = SD.open(f); about = (x ? filesSize(x.size()) : String("File")) + " on your SD card"; }
        a.rows.push_back({name, about, f == ready, picFor(name + " " + about)});
        if (a.rows.back().title == was) a.sel = a.rows.size() - 1;
    }
    a.empty = sdOk ? "No apps yet.\nPress Enter and\nget your first one." : "No SD card.\nPut one in and\npress Enter.";
    keepSel(a);

    List& g = lists[GET]; String on = g.count() ? g.get(g.sel).title : String();
    offers.clear();
    for (size_t i = 0; i < catalog.size(); i++) {
        String t = targetOf(catalog[i]);
        if (std::none_of(files.begin(), files.end(), [&](const String& f) { return f.equalsIgnoreCase(t); })) offers.push_back(i);
    }
    g.many = offers.size() + 2;
    g.make = [](int i) {
        if (!i) return Row{"Search", "400+ online. Or just start typing"};
        if (i > (int)offers.size()) return Row{"Add from GitHub", "Type any project: owner/repo"};
        return Row{offer(i - 1).name, offer(i - 1).about};
    };
    for (int i = 0; i < g.many; i++) if (g.get(i).title == on) g.sel = i;     // the list can change while you look at it
    keepSel(g);
}
static int setupSel = 0;
static float setupScroll = 0;
static SetupView setupView() {
    return {wifiConnected() ? wifiName() : wifiKnown() ? "saved" : "not set up", prefs.getUChar("bright", 3) & 3,
            prefs.getUChar("color", 1) % LIGHTS, prefs.getBool("sound", true), prefs.getBool("auto"), (int)prefs.getInt("best"), tween};
}

// ---------- search ----------
// The online list is one block of text from the SD card. We only remember where each line starts.
// A hit is a line of that text, or PICK + number for one of Dolphfine's own picks.

constexpr uint16_t PICK = 0x8000;
static String libText, libFind;
static std::vector<uint16_t> libLines, libHits;
static int libSort = 0;                                // 0 popular, 1 newest, 2 A to Z
static const char* const SORTS[3] = {"popular", "newest", "A to Z"};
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
    static char b[1024]; int n; bool id = true;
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
        if (h & PICK) return Row{offer(h & ~PICK).name, offer(h & ~PICK).about, isFav(h)};
        return Row{libPart(h, 0), (haveFile(libTarget(h)) ? "You have it.  By " : "by ") + libPart(h, 1), isFav(h)};
    };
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

static bool needCard(std::function<void()> then) {     // no card yet: look for one, then go on
    if (sdOk) return true;
    busy("SD card", false, [] { job.step = "Looking for it"; return sdBegin() || job.fail("No SD card found. Push it in until it clicks, then try again."); },
         [then] { sdOk = listNew = true; loadLists(); mode = LIST; dirty = true; if (then) then(); });
    return false;
}
static void play(const String& f) {
    auto dive = [f] {                                              // the water comes up, then it starts
        String name = appName(f); Pic pic = picFor(name + " " + aboutApp(name)); soundPlay(S_START);
        for (uint32_t from = millis(); millis() - from < 1100;) { paintDive((millis() - from) / 1000.0f, name, pic); screenPush(); }
        startLoadedFirmware();
    };
    if (isLoaded(f)) dive();
    auto go = [f, dive] { busy(saveName(f), false, [f] { return installFirmware(f); }, dive); };
    if (prefs.getBool("knows")) return go();
    say("Good to know", "To come back to Dolphfine, switch the Cardputer off and on again.", [go] { prefs.putBool("knows", true); go(); });
}

static void chooseWifi(std::function<void()> then);
static void showFile(const String& path);
static const Fw* sourceOf(const String& f) {                     // where a downloaded file came from, if we know
    for (auto& k : catalog) if (f.equalsIgnoreCase(targetOf(k))) return &k;
    return nullptr;
}
static void get(Fw f) {
    if (!needCard([f] { get(f); })) return;
    if (!wifiKnown()) return chooseWifi([f] { get(f); });
    busy(f.name, true, [f] { return download(f.repo, f.file, targetOf(f)); }, [f] { showFile(targetOf(f)); });
}
static void addRepo(String r) {
    r.trim(); r.replace("https://", ""); r.replace("github.com/", "");
    while (r.endsWith("/")) r.remove(r.length() - 1);
    int a = r.indexOf('/');
    if (a < 1 || a == (int)r.length() - 1 || r.indexOf('/', a + 1) > 0) return say("Not quite", "Type it like this:\nowner/repo\nfor example d4rkmen/plai");
    String name = r.substring(a + 1); if (name.length() > 20) name.remove(20);
    if (!needCard([r] { addRepo(r); })) return;
    bool known = std::any_of(catalog.begin(), catalog.end(), [&](const Fw& k) { return k.repo.equalsIgnoreCase(r); });
    if (!known) if (File f = SD.open(String(DIR) + "/my-list.txt", FILE_APPEND)) f.println(name + " | " + r + " | | " + r);
    loadLists();
    for (auto& k : catalog) if (k.repo.equalsIgnoreCase(r)) return get(Fw(k));
}

static std::function<void()> afterWifi;
static void chooseWifi(std::function<void()> then) {
    afterWifi = then;
    busy("Wi-Fi", true, [] { return wifiScan(nets); }, [] {
        netList.head = "Pick your Wi-Fi"; netList.rows.clear(); netList.sel = 0; netList.scroll = 0;
        for (auto& n : nets) netList.rows.push_back({n.ssid, String(n.rssi > -60 ? "Strong" : n.rssi > -75 ? "Okay" : "Weak") + (n.open ? ", no password" : "")});
        mode = NETS; dirty = true;
    });
}
static void join(const String& ssid, const String& pw) {
    busy(ssid, true, [=] { return wifiJoin(ssid, pw); }, [] {
        mode = LIST; dirty = true;
        if (afterWifi) { auto f = afterWifi; afterWifi = nullptr; f(); }
    });
}
static uint32_t libAt[2] = {0, 0};                     // when we last got each list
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
// ---------- the game ----------

static Game game;                                      // game.on: it covers whatever is behind it, Setup or a download
static bool canPlay() { return canCancel && job.running && job.total; }        // offer it while something downloads or copies
static void playGame() { game.best = prefs.getInt("best"); game.start(esp_random()); }
static void gameKey(const Key& k) {
    if (k.code == K_ESC || k.code == K_DEL) game.on = false;
    else if (!game.over) game.jump();
    else if (k.code == K_ENTER) playGame();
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
static void setup_(int i) {
    dirty = true;
    switch (i) {
        case 0: chooseWifi(nullptr); break;
        case 1: prefs.putUChar("bright", (prefs.getUChar("bright", 3) + 1) & 3); light(); break;
        case 2: prefs.putUChar("color", (prefs.getUChar("color", 1) + 1) % LIGHTS); led(); break;
        case 3: { bool v = !prefs.getBool("sound", true); prefs.putBool("sound", v); soundOn(v); break; }
        case 4: prefs.putBool("auto", !prefs.getBool("auto")); break;
        case 5: tween = (tween + 1) % 4; prefs.putUChar("tween", tween); slideDir = 1; slideAt = millis(); break;      // and shows it right away
        case 6: if (!needCard([] { setup_(6); })) break;
                if (!wifiKnown()) { chooseWifi([] { setup_(6); }); break; }
                busy("Web page", true, [] { return wifiOnline() && (webStart() || job.fail("Out of memory. Switch off and on.")); }, [] { mode = WEB_PAGE; dirty = true; });
                break;
        case 7: playGame(); break;
        case 8: checkAt = millis(); mode = CHECKUP; break;
        case 9: say("Help", String("Arrows: move.  Enter: do it.\nTyping finds a name.\nBack here: off and on.\nVersion ") + VERSION + " by @lightskip"); break;
    }
}

// ---------- explorer ----------

struct MenuItem { const char* name; std::function<void()> go; };
static std::vector<MenuItem> menu;
static int menuSel = 0;
static String clip; static bool clipCut = false;       // what Copy or Cut remembered

static bool locked(const String& p) { return p == DIR || p == SAVES; }     // Dolphfine needs these two
static void refresh(const String& select = "") { loadLists(); if (select.length()) openFolder(folder, select); mode = LIST; dirty = true; }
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
static void openAppMenu() {
    menu.clear(); menuSel = 0;
    String p = files[lists[APPS].sel];
    menu.push_back({"Start", [p] { play(p); }});
    if (auto k = sourceOf(p)) { Fw fw = *k; menu.push_back({"Get newest", [fw] { get(fw); }}); }
    menu.push_back({"Show file", [p] { int a = p.lastIndexOf('/'); openFolder(a > 0 ? p.substring(0, a) : "/", p.substring(a + 1)); tab = EXPLORER; }});
    menu.push_back({"Delete", [p] { removeItem(p); }});
    menuAt = millis(); mode = MENU;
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
    menuAt = millis(); mode = MENU;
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
    if (t < APPS || t > SETUP) return;
    slideDir = t > tab ? 1 : -1; slideAt = millis();
    tab = t; bobSpeed += 30; dirty = true;
    if (tab == GET) wifiWarmUp();                       // so a download can start without waiting
}

static void handleKey(const Key& k) {
    dirty = true;
    if (game.on) return gameKey(k);
    switch (mode) {
    case LIST: {
        List& l = lists[tab];
        switch (k.code) {
            case K_UP: if (tab == SETUP) setupSel = (setupSel + SETTINGS - 1) % SETTINGS; else move(l, -1); break;
            case K_DOWN: if (tab == SETUP) setupSel = (setupSel + 1) % SETTINGS; else move(l, 1); break;
            case K_LEFT: setTab(tab - 1); break;
            case K_RIGHT: setTab(tab + 1); break;
            case K_TAB: if (tab == EXPLORER && needCard(nullptr)) openMenu(); else if (tab == APPS && l.count()) openAppMenu(); break;
            case K_ESC: if (tab == EXPLORER && folder != "/") folderUp(); else setTab(APPS); break;
            case K_DEL: if (l.count()) { if (tab == EXPLORER) removeItem(filesJoin(folder, items[l.sel].name), items[l.sel].folder); else if (tab == APPS) removeItem(files[l.sel]); } break;
            case K_CHAR: if (tab == APPS || tab == EXPLORER) jump(l, k.ch);
                         else if (tab == GET) { libFind = String((char)tolower(k.ch)); openLibrary(false); }
                         break;
            case K_ENTER:
                if (tab == APPS) {
                    if (!needCard(nullptr)) break;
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
        else if (k.code != K_CHAR) mode = LIST;
        break;
    case NETS:
        if (k.code == K_UP) move(netList, -1);
        else if (k.code == K_DOWN) move(netList, 1);
        else if (k.code == K_ESC || k.code == K_LEFT || k.code == K_DEL) mode = LIST;
        else if (k.code == K_CHAR) jump(netList, k.ch);
        else if (k.code == K_ENTER) {
            Net n = nets[netList.sel];
            if (n.open) join(n.ssid, ""); else ask("Password for " + n.ssid, [n](const String& pw) { join(n.ssid, pw); });
        }
        break;
    case LIBRARY_LIST:
        if (k.code == K_UP) move(lib, -1);
        else if (k.code == K_DOWN) move(lib, 1);
        else if (k.code == K_ENTER) getFromLibrary();
        else if (k.code == K_RIGHT) { if (lib.count()) libKeepPlace([] { toggleFav(libHits[lib.sel]); libSearch(); }); }
        else if (k.code == K_TAB) { libSort = (libSort + 1) % 3; prefs.putUChar("sort", libSort); openLibrary(false); }
        else if (k.code == K_CHAR && libFind.length() < 24) { libFind += (char)tolower(k.ch); libSearch(); }
        else if (k.code == K_DEL && libFind.length()) { libFind.remove(libFind.length() - 1); libSearch(); }
        else if (k.code == K_ESC && libFind.length()) { libFind = ""; libSearch(); }
        else if (k.code != K_CHAR) leaveSearch();
        break;
    case WORKING:
        if (canCancel && k.code == K_ESC) job.cancel = true;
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
    case WEB_PAGE:
        if (k.code == K_ESC || k.code == K_ENTER) { webStop(); mode = LIST; loadLists(); }
        break;
    case INPUT_TEXT:
        if (k.code == K_ENTER) { mode = LIST; onInput(inputText); }
        else if (k.code == K_ESC && k.ch == '`') mode = LIST;
        else if (k.code == K_DEL) { if (inputText.length()) inputText.remove(inputText.length() - 1); }
        else if (k.code != K_TAB && k.ch >= ' ' && inputText.length() < 64) inputText += k.ch;
        break;
    }
}

// Picks the sound from what the key changed, so every screen sounds the same way.
static void onKey(const Key& k) {
    Mode m = mode; int t = tab, s = setupSel, a = lists[tab].sel, b = lib.sel, n = netList.sel, u = menuSel;
    handleKey(k);
    if (tab != t && mode == m) soundPlay(S_TAB);
    else if (k.code == K_ENTER || mode == MENU && m == LIST) soundPlay(m == LIST && t == SETUP && mode == LIST ? S_TOGGLE : S_ENTER);
    else if (m != mode || k.code == K_ESC) soundPlay(S_BACK);
    else if (setupSel != s || lists[tab].sel != a || lib.sel != b || netList.sel != n || menuSel != u || m == INPUT_TEXT) soundPlay(S_MOVE);
}

// ---------- painting ----------

static bool glide(float& v, float to, float dt, float speed = 22) {
    float d = to - v; if (d == 0) return false;
    v = fabsf(d) < 0.012f ? to : v + d * min(1.0f, dt * speed);
    return true;
}
static bool tank = false; static uint32_t tankAt = 0;   // the charging picture is on
static int tankTest = -1;                              // remote control: pretend this percentage
static uint32_t paintUs = 0, pushUs = 0;              // slowest times, for testing
static void paint() {
    uint32_t t0 = micros();
    if (game.on) paintGame(game, title, mode != WORKING ? -1 : job.total ? (int)(100.0f * job.done / job.total) : 0, mode == WORKING && job.finished);
    else if (tank) paintCharging(tankTest >= 0 ? tankTest : bat, (millis() - tankAt) / 1000.0f);
    else
    switch (mode) {
    case LIST: {
        if (tab == SETUP) { paintSetup(setupView(), setupSel, setupScroll, tabGlide, bob, bat); break; }
        if (tab == APPS) { paintApps(lists[APPS], tabGlide, bob, !sdOk ? "Enter: look again   > tabs" : files.empty() ? "Enter: go to Get" : "Enter: start  Tab: more  > tabs", bat); break; }
        if (tab == EXPLORER) {
            bool f = lists[EXPLORER].count() && items[lists[EXPLORER].sel].folder;
            paintExplorer(lists[EXPLORER], items, folder, readyFile, tabGlide, bob, !sdOk ? "Enter: look again   < > tabs" : f ? "Enter: open  Tab: options  esc: up" : "Enter: options   esc: up", bat);
            break;
        }
        String hint = lists[GET].sel == 0 ? "Type to search   < > tabs" : "Enter: download   < > tabs";
        paintList(lists[tab], tab, tabGlide, bob, hint, bat); break;
    }
    case MENU: {
        if (tab == APPS) paintApps(lists[APPS], tabGlide, bob, "", bat);
        else paintExplorer(lists[EXPLORER], items, folder, readyFile, tabGlide, bob, "", bat);
        std::vector<const char*> names; for (auto& m : menu) names.push_back(m.name);
        paintMenu(names, menuSel, (millis() - menuAt) / 1000.0f); break;
    }
    case NETS: paintList(netList, 0, 0, bob, "Enter: connect   esc: back", bat); break;
    case LIBRARY_LIST: paintList(lib, 0, 0, bob, hitHave() ? String("You have it. Enter: show it") : background ? String("Getting the newest list..") : String("Enter: get  >: star  Tab: ") + SORTS[libSort], bat); break;
    case WORKING:
        paintProgress(title, job.cancel ? "Stopping" : (const char*)job.step, job.done, job.total, canPlay() ? "Enter: play   esc: stop" : canCancel ? "esc: stop" : "Keep it switched on");
        break;
    case MESSAGE: paintMessage(title, message, onYes ? "Enter: yes   esc: no" : "Enter: ok"); break;
    case POWER: paintPower(mvLog, mvCount, (int)batMv, bat, charging, HWCDC::isPlugged(), "Enter: cable moved   esc: back"); break;
    case CHECKUP: paintCheckup(checkSel, (millis() - checkAt) / 1000.0f); break;
    case PART: paintPart(); break;
    case WEB_PAGE: { int n = webMoved(); paintWeb(webAddress(), webCode(), n ? String(n) + (n == 1 ? " file moved" : " files moved") : String("Same Wi-Fi needed"), "esc: close the page"); break; }
    case INPUT_TEXT: paintInput(title, inputText, "Enter: done   esc: back"); break;
    }
    if (!game.on && !tank) { if (mode == LIST && slideAt && tween) paintSlide((millis() - slideAt) / (float)TWEEN_MS[tween], slideDir); paintLeap(); }
    uint32_t t1 = micros(); screenPush();
    paintUs = max(paintUs, t1 - t0); pushUs = max(pushUs, (uint32_t)micros() - t1);
}

// ---------- remote control from the PC (tools/remote.py), for testing ----------

static uint32_t holdPreview = 0;
static float leanTest = 0, tiltX = 0, tiltY = 0, tiltZ = 0;
static void tellCrash();
static uint32_t latWorst = 0, latSum = 0, latCount = 0;
static void remote() {
    while (Serial.available() > 0) {
        char ch = Serial.read(); Key k;
        switch (ch) {
            case 'U': k.code = K_UP; k.ch = ';'; break;
            case 'D': k.code = K_DOWN; k.ch = '.'; break;
            case 'L': k.code = K_LEFT; k.ch = ','; break;
            case 'R': k.code = K_RIGHT; k.ch = '/'; break;
            case 'E': k.code = K_ENTER; k.ch = '\n'; break;
            case 'B': k.code = K_ESC; k.ch = '`'; break;
            case 'N': k.code = K_TAB; k.ch = '\t'; break;
            case 'X': k.code = K_DEL; k.ch = '\b'; break;
            case 'T': delay(2); k.code = K_CHAR; k.ch = Serial.read(); break;
            case 'S': Serial.write("PIC!"); { uint8_t* p = (uint8_t*)screenPixels(); for (size_t i = 0; i < 64800; ) i += Serial.write(p + i, min<size_t>(1024, 64800 - i)); } Serial.flush(); continue;
            case 'C': delay(2); tankTest = (Serial.read() - '0') * 11; tank = true; tankAt = millis(); continue;               // preview: C0..C9 charging picture
            case 'G': busy("Practice", true, [] { job.step = "Testing"; for (job.total = 600; job.done < 600 && !job.cancel; job.done = job.done + 1) delay(100); return job.done == 600 || job.fail(""); }, [] { mode = LIST; dirty = true; }); continue;   // a pretend download of a minute
            case 'V': for (uint32_t i = mvCount > MV_LOG ? mvCount - MV_LOG : 0; i < mvCount; i++) { uint16_t v = mvLog[i % MV_LOG]; Serial.printf("%u %u %d %d %d\n", i * 2, v & MV_VALUE, !!(v & MV_CHARGING), !!(v & MV_PC), !!(v & MV_MARK)); } Serial.println("end"); continue;   // second, mV, charging, pc, mark
            case 'J': leapT = 0; continue;                                                                                      // jump, dolphin
            case 'Q': { delay(2); leanTest = (Serial.read() - '5') * 0.12f; continue; }                                         // Q0..Q9: pretend it is tilted, Q5 = flat
            case 'Z': WiFi.disconnect(); continue;                                                                             // pretend the Wi-Fi breaks
            case 'P': paintSplash(1); screenPush(); holdPreview = millis() + 2500; dirty = true; continue;                      // preview: start screen
            case 'W': paintProgress("Bruce", "Downloading", 2830000, 4564256, "esc: stop"); screenPush(); holdPreview = millis() + 2500; dirty = true; continue;
            case 'I':
                Serial.printf("\nmode=%d tab=%d sd=%d wifi=%d heap=%u lowest=%u battery=%d%% %dmV pc=%d charging=%d ear=%d light=%u tilt=%.2f/%.2f/%.2f paint=%u push=%u block=%u keys=%u avg=%.1fms worst=%.1fms spare=%u step=%s done=%u/%u err=%s\n", mode, tab, sdOk,
                    wifiConnected(), ESP.getFreeHeap(), ESP.getMinFreeHeap(), bat, (int)batMv, HWCDC::isPlugged(), charging, (int)check.hz, level, tiltX, tiltY, tiltZ, paintUs, pushUs, ESP.getMaxAllocHeap(), latCount, latCount ? latSum / 1000.0 / latCount : 0, latWorst / 1000.0, job.spare, job.step, job.done, job.total, job.error.c_str());
                tellCrash();
                latWorst = latSum = latCount = paintUs = pushUs = 0; continue;
            default: continue;
        }
        keysInject(k);
    }
}

// ---------- start and main loop ----------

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
    water.step(dt, constrain(lean + leanTest, -0.6f, 0.6f));
}
// Shows the start picture until `until` milliseconds after `shown`. true = a key was pressed
static bool splash(uint32_t shown, uint32_t until) {
    uint32_t from = millis(), last = from; int out = 0;
    while (millis() - shown < until || millis() - from < 700) {
        if (keysRead().code != K_NONE) return true;
        uint32_t now = millis(); float t = (now - from) / 1000.0f;
        feel((now - last) / 1000.0f); last = now;
        if (out < 3 && t > 0.08f + out * 1.0f) { water.push(out ? 200 : 150, out ? 9 : 16); out++; }     // it splashes when it comes up, then plays
        paintSplash(t); screenPush();
    }
    return false;
}

void setup() {
    set_arduino_panic_handler(onCrash, nullptr);
    if (esp_reset_reason() == ESP_RST_POWERON) crash.magic = 0;
    Serial.setRxBufferSize(1024); Serial.setTxBufferSize(512);
    Serial.begin(115200); Serial.setTxTimeoutMs(200);
    prefs.begin("dolphfine", false, "dolph"); tween = prefs.getUChar("tween", 2) & 3;
    screenBegin();
    paintSplash(0); screenPush(); light();
    uint32_t shown = millis();
    bool keys = keysBegin();
    soundBegin(); soundOn(prefs.getBool("sound", true)); soundPlay(S_START);
    analogSetPinAttenuation(PIN_BATTERY, ADC_11db); battery();
    feels = motionBegin();

    if (prefs.getBool("auto") && somethingLoaded()) {                 // any key stops the auto start
        if (!splash(shown, 3000)) startLoadedFirmware();
    }
    libSort = prefs.getUChar("sort", 0) % 3;
    sdOk = sdBegin();
    loadLists();
    splash(shown, 3000);                                              // it loads faster, but it is too nice to miss. Any key skips it
    if (!keys) say("Keyboard problem", "The keyboard chip does not answer. Dolphfine is made for the Cardputer ADV.");
}

void loop() {
    static uint32_t last = micros(), awake = millis(), ledAt = 0;
    static bool sleepy = false;                                       // only darker, it never switches off by itself
    uint32_t pressedAt = 0;
    remote();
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
            if (picks && !queued && mode == LIBRARY_LIST) libRefresh();
            else if (queued) { auto q = queued; queued = nullptr; q(); }
            else if (mode == LIBRARY_LIST) { if (job.ok && libGetting == (libSort == 1)) libKeepPlace([] { libLoad(); }); }
            return;
        }
        awake = millis();
        bool quiet = rang; rang = false;
        if (job.ok) { if (job.total) { if (!quiet) soundPlay(S_DONE); leapT = 0; } onDone(); }
        else if (job.error.length()) { if (!quiet) soundPlay(S_ERROR); say("That did not work", job.error); }
        else { mode = LIST; dirty = true; }
    }

    uint32_t now = micros(); float dt = min(0.05f, (now - last) / 1e6f); last = now;
    List& l = mode == NETS ? netList : mode == LIBRARY_LIST ? lib : lists[tab];
    if (mode == LIST || mode == NETS || mode == LIBRARY_LIST) {
        dirty |= glide(l.scroll, l.sel, dt);
        dirty |= glide(tabGlide, tab, dt, TWEEN_GLIDE[tween]);
        if (tab == SETUP) dirty |= glide(setupScroll, constrain(setupSel - 1, 0, SETTINGS - 3), dt);   // next row stays visible
        if (fabsf(bob) > 0.3f || fabsf(bobSpeed) > 2) {               // the dolphin bobs like on a spring
            bobSpeed += (-bob * 90 - bobSpeed * 7) * dt; bob += bobSpeed * dt; dirty = true;
        } else if (bob) { bob = bobSpeed = 0; dirty = true; }
    }
    static uint32_t partAt = 0;
    if (mode == PART) { checkStep(dt); if (millis() - partAt > 33) { partAt = millis(); dirty = true; } }
    if (mode == POWER || mode == PART) awake = millis();                              // stays bright, so Enter always sets a mark
    if (mode == WEB_PAGE) {
        static int seen = 0; static String shown;
        if (webMoved() != seen || webCode() != shown) { seen = webMoved(); shown = webCode(); dirty = true; awake = millis(); }
        String f = webWantsStart();
        if (f.length()) { delay(300); webStop(); mode = LIST; loadLists(); play(f); }
    }
    static uint32_t movingAt = 0;
    if (screenMoving() && (mode == LIST || mode == LIBRARY_LIST) && millis() - movingAt > 25) { movingAt = millis(); dirty = true; }
    if (mode == LIST && listNew && !game.on) { loadLists(); dirty = true; }
    if (mode == LIST && tab == GET) listRefresh();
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
        told = true; say("On the cable", "The battery is full, or the power switch is off. It only charges with the switch on.");
    }
    static uint32_t slowAt = 0; static bool wifiWas = false;
    if (millis() - slowAt > 1000) { slowAt = millis(); if (wifiConnected() != wifiWas) { wifiWas = !wifiWas; dirty = true; } }

    // Everything that moves by itself. It rests when the water is still, and when the screen is dimmed.
    if (!sleepy || tank) feel(dt);
    static uint32_t movedAt = 0, finAt = 0;
    bool open = mode != WEB_PAGE && mode != POWER && mode != PART && mode != CHECKUP && !game.on && !tank && !sleepy;
    if (leapT >= 0) {
        float before = leapT; leapT += dt;
        if (before < 0.05f && leapT >= 0.05f) water.push(46, 14);
        if (before < 0.95f && leapT >= 0.95f) water.push(194, 14);
        if (leapT > 1.75f) { leapT = -1; dirty = true; }
    }
    if (finX > -40) { finX += dt * 38; water.push(finX, 9 * dt); if (finX > 270) finX = -99; }
    else if (mode == LIST && open && millis() - awake > 7000 && millis() - finAt > 25000) { finAt = millis(); finX = -20; }
    if (millis() - slideAt < TWEEN_MS[tween] + 40 || (mode == CHECKUP && millis() - checkAt < 450) || millis() - menuAt < 200) dirty = true;
    if (screenCharging != charging) { screenCharging = charging; dirty = true; }
    if (open && (leapT >= 0 || finX > -40 || water.moving()) && millis() - movedAt > 33) { movedAt = millis(); dirty = true; }

    if (dirty && (!holdPreview || millis() > holdPreview)) {
        holdPreview = 0;
        dirty = false; paint();
        if (pressedAt) { uint32_t d = micros() - pressedAt; latWorst = max(latWorst, d); latSum += d; latCount++; }
    } else delay(1);

    // Charging picture: right after you plug in, or when nobody pressed a key for 20 seconds
    static bool was = false; static uint32_t drawn = 0;
    uint32_t idle = millis() - awake;
    bool may = charging && mode == LIST && !game.on;
    if (!tank && may && (idle > 20000 || (!was && idle > 2000))) { tank = true; tankAt = millis(); }
    if (tank && !may && tankTest < 0) { tank = false; dirty = true; }
    was = charging;
    if (tank && millis() - drawn > 33) { drawn = millis(); dirty = true; }
    if (!sleepy && idle > 60000) { sleepy = true; light(LEVELS[0]); }   // 95 looked like switched off
    if (!sleepy && millis() - ledAt > 3000) { ledAt = millis(); led(); }   // on a dark screen this blink shows as a flash
}
