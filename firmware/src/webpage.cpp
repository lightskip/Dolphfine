#include "webpage.h"
#include "files.h"
#include "install.h"
#include "job.h"
#include "page_data.h"
#include <ArduinoJson.h>
#include <SD.h>
#include <WiFi.h>
#include <atomic>
#include <esp_http_server.h>
#include <esp_random.h>
#include <sys/time.h>

static httpd_handle_t server = nullptr;
static char code[5] = "";
static volatile int moved = 0, wrong = 0;
static String wanted;
static std::atomic<bool> wantedReady{false}, stopping{false};

static void newCode() { snprintf(code, sizeof code, "%04u", (unsigned)(esp_random() % 10000)); wrong = 0; }

static esp_err_t answer(httpd_req_t* r, const char* status, const char* text = "") {
    httpd_resp_set_status(r, status); httpd_resp_set_type(r, "text/plain");
    return httpd_resp_sendstr(r, text);
}
static String param(httpd_req_t* r, const char* name) {            // from the address, %20 and friends decoded
    static char q[512], v[400];
    if (httpd_req_get_url_query_str(r, q, sizeof q) || httpd_query_key_value(q, name, v, sizeof v)) return String();
    String o;
    for (char* p = v; *p; p++) {
        if (*p == '%' && isxdigit(p[1]) && isxdigit(p[2])) { char h[3] = {p[1], p[2], 0}; o += (char)strtol(h, nullptr, 16); p += 2; }
        else o += *p == '+' ? ' ' : *p;
    }
    return o;
}
// Only someone who can see the screen knows the code. Five wrong tries and there is a new one.
static bool allowed(httpd_req_t* r) {
    char h[8] = "";
    String c = httpd_req_get_hdr_value_str(r, "X-Code", h, sizeof h) == ESP_OK ? String(h) : param(r, "code");
    if (c == code) { wrong = 0; return true; }
    if (c.length()) { delay(300); wrong = wrong + 1; if (wrong >= 5) newCode(); }
    answer(r, "403 Forbidden", "Wrong code"); return false;
}
static bool goodPath(const String& p) {
    if (p[0] != '/' || p.length() > 220 || p.indexOf("..") >= 0 || p.indexOf("//") >= 0) return false;
    for (char ch : p) if ((uint8_t)ch < 32 || strchr("\\:*?\"<>|", ch)) return false;
    return p.length() == 1 || !p.endsWith("/");
}
static bool locked(const String& p) { return p == "/" || p.equalsIgnoreCase(DIR) || p.equalsIgnoreCase(SAVES); }

static esp_err_t page(httpd_req_t* r) {
    httpd_resp_set_type(r, "text/html; charset=utf-8"); httpd_resp_set_hdr(r, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    return httpd_resp_send(r, (const char*)PAGE, sizeof PAGE);
}
static esp_err_t list(httpd_req_t* r) {
    if (!allowed(r)) return ESP_OK;
    // The Cardputer has no clock of its own: the phone or PC tells it, so files get the right date.
    timeval now = {(time_t)strtoul(param(r, "now").c_str(), nullptr, 10), 0};
    if (time(nullptr) < 1700000000 && now.tv_sec > 1700000000) settimeofday(&now, nullptr);
    std::vector<FileItem> v; String dir = param(r, "dir");
    if (!goodPath(dir) || !filesList(dir, v)) return answer(r, "404 Not Found", "This folder is gone");
    httpd_resp_set_type(r, "application/json");
    String s = "[";
    for (size_t i = 0; i < v.size(); i++) {
        JsonDocument d; d["n"] = v[i].name; d["s"] = v[i].size; if (v[i].date) d["d"] = v[i].date; if (v[i].folder) d["f"] = 1;
        String one; serializeJson(d, one); if (i) s += ","; s += one;
        if (s.length() > 1000) { if (httpd_resp_send_chunk(r, s.c_str(), s.length())) return ESP_FAIL; s = ""; }
    }
    s += "]"; httpd_resp_send_chunk(r, s.c_str(), s.length());
    return httpd_resp_send_chunk(r, nullptr, 0);
}
static esp_err_t download(httpd_req_t* r) {
    if (!allowed(r)) return ESP_OK;
    String p = param(r, "path"); File f;
    if (!goodPath(p) || !(f = SD.open(p)) || f.isDirectory()) return answer(r, "404 Not Found", "This file is gone");
    constexpr int N = 8192; char* b = (char*)malloc(N); if (!b) return answer(r, "500 Internal Server Error", "Out of memory");
    String name = "attachment; filename=\"" + p.substring(p.lastIndexOf('/') + 1) + "\"";
    httpd_resp_set_type(r, "application/octet-stream"); httpd_resp_set_hdr(r, "Content-Disposition", name.c_str());
    esp_err_t e = ESP_OK; int n;
    while (e == ESP_OK && !stopping && (n = f.read((uint8_t*)b, N)) > 0) e = httpd_resp_send_chunk(r, b, n);
    free(b); if (e || stopping) return ESP_FAIL;
    moved = moved + 1; return httpd_resp_send_chunk(r, nullptr, 0);
}
static esp_err_t upload(httpd_req_t* r) {
    if (!allowed(r)) return ESP_FAIL;                              // ESP_FAIL also drops the rest of the upload
    String p = param(r, "path");
    if (!goodPath(p) || locked(p)) { answer(r, "400 Bad Request", "This name does not work"); return ESP_FAIL; }
    String part = filesFree(p + ".part"); File f = SD.open(part, FILE_WRITE);
    constexpr size_t N = 16384; char* b = (char*)malloc(N);
    size_t left = r->content_len; bool ok = f && b; int quiet = 0;
    while (ok && left && !stopping) {
        size_t n = 0, want = min(left, N);                         // full blocks are much faster on SD
        while (n < want && !stopping) {
            int k = httpd_req_recv(r, b + n, want - n);
            if (k > 0) { n += k; quiet = 0; } else if (k != HTTPD_SOCK_ERR_TIMEOUT || ++quiet > 3) break;
        }
        ok = n == want && f.write((uint8_t*)b, n) == n; left -= n;
    }
    free(b); f.close(); ok = ok && !left;
    if (ok && SD.exists(p)) {                                      // the old file only goes once the new one is in place
        String old = filesFree(p + ".old");
        ok = SD.rename(p, old);
        if (ok && SD.rename(part, p)) filesDelete(old); else if (ok) { SD.rename(old, p); ok = false; }
    } else ok = ok && SD.rename(part, p);
    if (!ok) { SD.remove(part); answer(r, "500 Internal Server Error", "The upload broke off, or the SD card is full"); return ESP_FAIL; }
    moved = moved + 1; return answer(r, "200 OK");
}
static esp_err_t action(httpd_req_t* r) {
    if (!allowed(r)) return ESP_OK;
    String what = param(r, "what"), p = param(r, "path"), to = param(r, "to"); bool ok = false;
    if (!goodPath(p) || locked(p)) return answer(r, "400 Bad Request", "Dolphfine needs this one");
    if (what == "delete") ok = filesDelete(p);
    else if (what == "folder") ok = !SD.exists(p) && SD.mkdir(p);
    else if (what == "rename") {
        if (!goodPath(to) || (SD.exists(to) && !to.equalsIgnoreCase(p))) return answer(r, "409 Conflict", "That name is taken or not possible");
        ok = SD.rename(p, to); if (ok && p.endsWith(".bin")) firmwareMoved(p, to);
    } else if (what == "start" && !wantedReady && SD.exists(p)) { answer(r, "200 OK"); wanted = p; wantedReady = true; return ESP_OK; }
    return ok ? answer(r, "200 OK") : answer(r, "500 Internal Server Error", "The SD card said no");
}

bool webStart() {
    newCode(); moved = 0; wantedReady = false; stopping = false; job.cancel = false;
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.stack_size = 8192; c.lru_purge_enable = true; c.core_id = 0; c.recv_wait_timeout = 8; c.send_wait_timeout = 8;
    if (httpd_start(&server, &c)) { server = nullptr; return false; }
    const httpd_uri_t all[] = {{"/", HTTP_GET, page, nullptr}, {"/list", HTTP_GET, list, nullptr}, {"/file", HTTP_GET, download, nullptr},
                               {"/file", HTTP_PUT, upload, nullptr}, {"/do", HTTP_POST, action, nullptr}};
    for (auto& u : all) httpd_register_uri_handler(server, &u);
    return true;
}
void webStop() { stopping = true; if (server) httpd_stop(server); server = nullptr; }
String webAddress() { return WiFi.localIP().toString(); }
String webCode() { return code; }
int webMoved() { return moved; }
String webWantsStart() { return wantedReady ? wanted : String(); }
