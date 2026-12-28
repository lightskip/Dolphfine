// Wi-Fi and GitHub. Everything in here runs on the second CPU core.
#include "net.h"
#include "job.h"
#include <ArduinoJson.h>
#include <Preferences.h>
#include <SD.h>
#include <WiFi.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <mbedtls/sha256.h>

extern Preferences prefs;

// ---------- Wi-Fi ----------
// Saved as text: name \n password \n name \n password \n ... newest first, max 5.

static std::vector<std::pair<String, String>> savedNets() {
    std::vector<std::pair<String, String>> v;
    String s = prefs.getString("wifi"); int a = 0;
    while (a < (int)s.length()) {
        int b = s.indexOf('\n', a), c = b < 0 ? -1 : s.indexOf('\n', b + 1);
        if (c < 0) break;
        v.push_back({s.substring(a, b), s.substring(b + 1, c)}); a = c + 1;
    }
    return v;
}
static void saveNet(const String& ssid, const String& pw) {
    String s = ssid + "\n" + pw + "\n"; int n = 1;
    for (auto& w : savedNets()) if (w.first != ssid && n++ < 5) s += w.first + "\n" + w.second + "\n";
    prefs.putString("wifi", s);
}
bool wifiKnown() { return prefs.getString("wifi").length(); }
bool wifiConnected() { return WiFi.status() == WL_CONNECTED; }
String wifiName() { return WiFi.SSID(); }
void wifiForget() { prefs.remove("wifi"); WiFi.disconnect(true); }

static bool waitConnected(uint32_t ms) {
    for (uint32_t t = millis(); millis() - t < ms && !job.cancel; delay(50)) if (wifiConnected()) return true;
    return wifiConnected();
}
static SemaphoreHandle_t lock() { static SemaphoreHandle_t m = xSemaphoreCreateMutex(); return m; }

static bool connectSaved() {
    xSemaphoreTake(lock(), portMAX_DELAY);            // warm-up and a download may both want this
    bool ok = wifiConnected();
    auto nets = savedNets();
    if (!ok && !nets.empty()) {
        WiFi.persistent(false); WiFi.mode(WIFI_STA); WiFi.setSleep(false);
        WiFi.begin(nets[0].first.c_str(), nets[0].second.c_str());
        ok = waitConnected(8000);
        if (!ok && !job.cancel) {                     // not here: look which of the others is around
            WiFi.disconnect();
            int n = WiFi.scanNetworks();
            for (int i = 0; i < n && !ok; i++) for (auto& w : nets) if (w.first == WiFi.SSID(i)) {
                WiFi.begin(w.first.c_str(), w.second.c_str());
                if ((ok = waitConnected(8000))) saveNet(w.first, w.second);
                break;
            }
            WiFi.scanDelete();
        }
    }
    xSemaphoreGive(lock());
    return ok;
}
bool wifiOnline() {
    job.step = "Connecting";
    return connectSaved() || job.fail(job.cancel ? "" : "No Wi-Fi here. Set it up under Setup.");
}
void wifiWarmUp() {
    static volatile bool busy = false;
    if (busy || wifiConnected() || !wifiKnown()) return;
    busy = true;
    xTaskCreatePinnedToCore([](void*) { connectSaved(); busy = false; vTaskDelete(nullptr); }, "warm", 6144, nullptr, 1, nullptr, 0);
}
int wifiAir(uint8_t best[14]) {
    job.step = "Listening";
    xSemaphoreTake(lock(), portMAX_DELAY);
    WiFi.persistent(false); WiFi.mode(WIFI_STA);
    int n = WiFi.scanNetworks(); memset(best, 0, 14);
    for (int i = 0; i < n; i++) { int ch = WiFi.channel(i); if (ch > 0 && ch < 14) best[ch] = max<int>(best[ch], constrain((WiFi.RSSI(i) + 95) * 100 / 60, 5, 100)); }
    WiFi.scanDelete();
    xSemaphoreGive(lock());
    return n;
}
bool wifiScan(std::vector<Net>& out) {
    job.step = "Looking for Wi-Fi";
    xSemaphoreTake(lock(), portMAX_DELAY);
    WiFi.persistent(false); WiFi.mode(WIFI_STA);
    int n = WiFi.scanNetworks();
    out.clear();
    for (int i = 0; i < n; i++) {
        String s = WiFi.SSID(i); bool dup = !s.length();
        for (auto& o : out) dup |= o.ssid == s;
        if (!dup) out.push_back({s, (int)WiFi.RSSI(i), WiFi.encryptionType(i) == WIFI_AUTH_OPEN});
    }
    WiFi.scanDelete();
    xSemaphoreGive(lock());
    return out.size() || job.fail("No Wi-Fi found. The Cardputer only sees 2.4 GHz networks.");
}
bool wifiJoin(const String& ssid, const String& pw) {
    job.step = "Connecting";
    xSemaphoreTake(lock(), portMAX_DELAY);
    WiFi.persistent(false); WiFi.mode(WIFI_STA); WiFi.disconnect(); WiFi.setSleep(false);
    WiFi.begin(ssid.c_str(), pw.length() ? pw.c_str() : nullptr);
    bool ok = waitConnected(15000);
    if (ok) saveNet(ssid, pw); else WiFi.disconnect();
    xSemaphoreGive(lock());
    return ok || job.fail("Could not connect. Is the password right?");
}

// ---------- HTTPS ----------

struct Http {
    esp_http_client_handle_t h = nullptr;
    int status = 0; int64_t length = 0;
    bool big = true;                                 // GitHub sends us to very long addresses, the library does not
    bool get(const String& url, uint32_t from = 0) {  // from: go on with a broken download at this byte
        close();
        esp_http_client_config_t c = {};
        c.url = url.c_str(); c.crt_bundle_attach = esp_crt_bundle_attach;   // checks it really is GitHub
        c.timeout_ms = 12000; c.buffer_size = 2048; c.buffer_size_tx = big ? 2048 : 512; c.user_agent = "Dolphfine";
        if (!(h = esp_http_client_init(&c))) return false;
        if (from) esp_http_client_set_header(h, "Range", ("bytes=" + String(from) + "-").c_str());
        for (int hop = 0; hop < 6; hop++) {
            if (esp_http_client_open(h, 0)) return false;
            length = esp_http_client_fetch_headers(h);
            status = esp_http_client_get_status_code(h);
            if (status / 100 != 3) return status == (from ? 206 : 200);
            if (esp_http_client_set_redirection(h)) return false;
            esp_http_client_close(h);
        }
        return false;
    }
    bool again(const String& url) {                   // same server: keep the connection, saves a second each time
        if (!h) return get(url);
        char rest[64]; while (read(rest, sizeof rest) > 0) {}
        if (esp_http_client_set_url(h, url.c_str()) || esp_http_client_open(h, 0)) return get(url);
        length = esp_http_client_fetch_headers(h); status = esp_http_client_get_status_code(h);
        return status == 200 || get(url);
    }
    int read(void* p, int n) { return esp_http_client_read(h, (char*)p, n); }
    void close() { if (h) { esp_http_client_close(h); esp_http_client_cleanup(h); h = nullptr; } }
    ~Http() { close(); }
};
// Lets the JSON reader pull bytes straight from the connection.
struct JsonFeed {
    Http& http; char b[512]; int n = 0, i = 0;
    int read() { if (i >= n) { n = http.read(b, sizeof b); i = 0; if (n <= 0) return -1; } return (uint8_t)b[i++]; }
    size_t readBytes(char* out, size_t len) { size_t k = 0; for (int c; k < len && (c = read()) >= 0;) out[k++] = c; return k; }
};

static bool matches(const char* p, const char* s) {     // * = anything, big/small letters don't matter
    if (!*p) return !*s;
    if (*p == '*') return matches(p + 1, s) || (*s && matches(p, s + 1));
    return tolower(*p) == tolower(*s) && matches(p + 1, s + 1);
}
// For repos the user typed in: guess which file is the right one.
static int score(String n) {
    n.toLowerCase();
    if (!n.endsWith(".bin")) return -1;
    int s = 1;
    for (const char* good : {"cardputer", "adv", "full", "merged", "burner"}) if (n.indexOf(good) >= 0) s += 3;
    for (const char* bad : {"bootloader", "partition", "littlefs", "spiffs", "ota", "zero", "stick", "core", "tab5", "debug"}) if (n.indexOf(bad) >= 0) s -= 4;
    return max(s, 0);
}

static bool explain(Http& w) {
    if (w.status == 404) return job.fail("No such project or no release on GitHub.");
    if (w.status == 403 || w.status == 429) return job.fail("GitHub says: too many tries. Wait an hour.");
    return job.fail("No answer from the internet. Try again.");
}

static bool findNewest(const String& repo, const String& pattern, String& url, String& sha) {
    JsonDocument filter, doc;
    for (JsonObject o : {filter.to<JsonObject>()}) {
        o["tag_name"] = true;
        for (const char* k : {"name", "browser_download_url", "digest"}) o["assets"][0][k] = true;
    }
    Http w;
    String api = "https://api.github.com/repos/" + repo + "/releases";
    bool list = false;
    if (!w.get(api + "/latest")) {
        if (w.status != 404 || !w.get(api + "?per_page=1")) return explain(w);   // only test versions exist
        list = true;
        JsonDocument inner = filter; filter.clear(); filter[0] = inner;
    }
    JsonFeed feed{w};
    if (deserializeJson(doc, feed, DeserializationOption::Filter(filter))) return job.fail("Could not read GitHub's answer. Try again.");
    JsonObject rel = list ? doc[0].as<JsonObject>() : doc.as<JsonObject>();

    if (pattern.startsWith("https://")) {
        String v = rel["tag_name"] | ""; if (v.startsWith("v")) v.remove(0, 1);
        url = pattern; url.replace("{v}", v);
        return true;
    }
    int best = -1;
    for (JsonObject a : rel["assets"].as<JsonArray>()) {
        const char* n = a["name"] | "";
        int s = pattern.length() ? (matches(pattern.c_str(), n) ? 1 : -1) : score(n);
        if (s > best) { best = s; url = a["browser_download_url"] | ""; sha = a["digest"] | ""; }
    }
    return best >= 0 || job.fail("The newest release has no file for the Cardputer.");
}

static bool fetch(const String& url, const String& sha, const String& target) {
    Http w;
    if (!w.get(url)) return explain(w);
    job.done = 0; job.total = w.length > 0 ? w.length : 0;
    job.step = "Downloading";
    String part = target + ".part";
    File f = SD.open(part, FILE_WRITE);
    if (!f) return job.fail("Could not write to the SD card.");
    int N = 16384; uint8_t* b;                                       // big blocks are faster, small ones work too
    while (!(b = (uint8_t*)heap_caps_malloc(N, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA)) && N > 2048) N /= 2;
    if (b && N > 4096 && ESP.getFreeHeap() < 32000) { free(b); b = (uint8_t*)heap_caps_malloc(N = 4096, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA); }   // leave room for the rest
    if (!b) { f.close(); SD.remove(part); return job.fail("Out of memory. Switch off and on."); }
    mbedtls_sha256_context c; mbedtls_sha256_init(&c); mbedtls_sha256_starts(&c, 0);
    bool ok = true; int tries = 0;
    while (ok) {
        int n = 0, r = 0;
        while (n < N && (r = w.read(b + n, N - n)) > 0) n += r;     // full blocks are much faster on SD
        if (n) {
            mbedtls_sha256_update(&c, b, n);
            if (f.write(b, n) != (size_t)n) ok = job.fail("SD card is full or broken.");
            job.done = job.done + n;
        }
        if (job.cancel) ok = job.fail("");
        if (n == N) { tries = 0; continue; }
        if (!ok || (job.total ? job.done >= job.total : r >= 0)) break;    // the end
        bool back = false;                                                 // it broke: connect again and go on from here
        while (job.total && !back && !job.cancel && ++tries <= 6) {
            job.step = "Connecting again"; w.close(); delay(tries * 700);
            back = wifiOnline() && w.get(url, job.done);
        }
        job.step = "Downloading"; job.error = "";
        if (!back) ok = job.fail(job.cancel ? "" : "The connection broke. Try again.");
    }
    free(b); f.close();
    uint8_t d[32]; mbedtls_sha256_finish(&c, d); mbedtls_sha256_free(&c);
    if (ok && job.total && job.done != job.total) ok = job.fail("The connection broke. Try again.");
    if (ok && sha.startsWith("sha256:")) {                           // GitHub's fingerprint of the file
        String hex; for (uint8_t x : d) { char t[3]; snprintf(t, 3, "%02x", x); hex += t; }
        if (!sha.endsWith(hex)) ok = job.fail("The download is damaged. Try again.");
    }
    if (!ok) { SD.remove(part); return false; }
    SD.remove(target);
    return SD.rename(part, target) || job.fail("Could not write to the SD card.");
}

bool download(const String& repo, const String& pattern, const String& target) {
    if (!wifiOnline()) return false;
    job.step = "Asking GitHub";
    String url, sha;
    if (!findNewest(repo, pattern, url, sha)) return false;
    if (job.cancel) return job.fail("");
    return fetch(url, sha, target);
}

bool listUpdate() {
    const String fresh = String(LIST_FILE) + ".new";
    if (!wifiOnline() || !fetch("https://raw.githubusercontent.com/lightskip/Dolphfine/main/list.txt", "", fresh)) return false;
    File f = SD.open(fresh);
    bool good = f && f.size() < 16000 && f.readStringUntil('\n').startsWith("# Dolphfine list 1");
    f.close();
    if (good) SD.remove(LIST_FILE);
    if (good && SD.rename(fresh, LIST_FILE)) return true;
    SD.remove(fresh); return job.fail("The list came back broken.");
}

// ---------- online library ----------

static const String HUB = "https://api.launcherhub.net/firmwares?";

static String clean(const char* s) {                 // our letters can only show plain ASCII
    String o; for (; *s; s++) if (*s >= ' ' && *s < 127) o += *s;
    o.trim(); return o;
}
static bool skipPast(JsonFeed& f, const char* what) {
    int n = 0, ch;
    while (what[n]) { if ((ch = f.read()) < 0) return false; n = ch == what[n] ? n + 1 : ch == what[0] ? 1 : 0; }
    return true;
}
bool libraryUpdate(bool newest) {
    const char* target = libraryFile(newest);
    if (!wifiOnline()) return false;
    job.step = "Loading the list"; job.done = 0; job.total = 0;
    String part = String(target) + ".part";
    File f = SD.open(part, FILE_WRITE);
    if (!f) return job.fail("Could not write to the SD card.");
    // One entry at a time, straight from the network to the card: a whole page would eat too much memory.
    JsonDocument filter; for (const char* k : {"fid", "name", "author"}) filter[k] = true;
    auto broken = [&] { f.close(); SD.remove(part); return job.fail("The list came back broken. Try again."); };
    int got = 0, total = 1;
    Http w; w.big = false;
    for (int page = 1; got < total && page < 30; page++) {
        if (job.cancel) { f.close(); SD.remove(part); return job.fail(""); }
        if (!w.again(HUB + "category=cardputer-adv&order_by=" + (newest ? "date" : "downloads") + "&page=" + page)) { f.close(); SD.remove(part); return explain(w); }
        JsonFeed feed{w};
        if (!skipPast(feed, "\"total\":")) return broken();
        total = 0; int ch;
        while ((ch = feed.read()) >= '0' && ch <= '9') total = total * 10 + ch - '0';
        if (!skipPast(feed, "\"items\":[")) return broken();
        int before = got;
        do {
            JsonDocument i;
            auto e = deserializeJson(i, feed, DeserializationOption::Filter(filter));
            if (e) { if (got == before) break; return broken(); }       // an empty page ends the list
            String n = clean(i["name"] | "");
            if (n.length()) f.print(String(i["fid"] | "") + "\t" + n + "\t" + clean(i["author"] | "") + "\n");
            got++;
        } while (feed.read() == ',');
        if (got == before) break;
    }
    f.close();
    if (!got) return job.fail("The library is empty right now. Try later.");
    SD.remove(target);
    return SD.rename(part, target) || job.fail("Could not write to the SD card.");
}
bool libraryDownload(const String& id, const String& target) {
    if (!wifiOnline()) return false;
    job.step = "Asking the library";
    String url;
    {
        JsonDocument filter, doc; filter["versions"][0]["file"] = true;
        Http w;
        if (!w.get(HUB + "fid=" + id)) return explain(w);
        JsonFeed feed{w};
        if (deserializeJson(doc, feed, DeserializationOption::Filter(filter))) return job.fail("Could not read the answer. Try again.");
        url = doc["versions"][0]["file"] | "";       // newest is first
    }
    if (!url.startsWith("https://")) return job.fail("This one has no file to download.");
    return fetch(url, "", target);
}
