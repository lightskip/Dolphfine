// The display and everything that gets painted on it.
#pragma once
#include <Arduino.h>
#include <functional>
#include <vector>
#include "files.h"
#include "game.h"

struct Row { String title, info; bool star = false; };
struct List {
    String head;                  // empty = show the tabs
    bool search = false;          // show a search box instead, with `head` as the typed text
    std::vector<Row> rows;
    int many = -1;                // long lists: number of rows, made on the fly by `make`
    std::function<Row(int)> make;
    int count() const { return many >= 0 ? many : rows.size(); }
    Row get(int i) const { return many >= 0 ? make(i) : rows[i]; }
    int sel = 0;
    float scroll = 0;             // glides towards sel
    String empty;                 // text when there are no rows
};

void screenBegin();
void screenLight(uint8_t level);  // 0..255
void screenPush();                // send the finished picture to the display
uint16_t* screenPixels();
bool screenMoving();              // a long name is scrolling, so keep painting
void paintWeb(const String& address, const String& code, const String& status, const String& hint);

struct Light { const char* name; uint32_t rgb; };
constexpr int LIGHTS = 9;
extern const Light LIGHT[LIGHTS];  // colours for the light on the back, 0 = off

void paintSplash();
void paintList(const List& l, int tab, float tabGlide, float bob, const String& hint, int battery);
void paintApps(const List& l, float tabGlide, float bob, const String& hint, int battery);         // star = loaded, starts at once
void paintExplorer(const List& l, const std::vector<FileItem>& items, const String& path, const String& ready, float tabGlide, float bob, const String& hint, int battery);
void paintMenu(const std::vector<const char*>& names, int sel);     // little window on top, like a right click
struct SetupView { String wifi; int bright, color; bool sound, autoStart; int best; };
constexpr int SETTINGS = 8;
void paintSetup(const SetupView& s, int sel, float scroll, float glide, float bob, int battery);
void paintProgress(const String& title, const String& step, uint32_t done, uint32_t total, const String& hint);
void paintGame(const Game& g, const String& name, int percent, bool ready);   // percent -1 = no download, ready = it is finished
void paintCharging(int battery, float t);   // t = seconds since it opened
void paintMessage(const String& title, const String& text, const String& hint);
void paintInput(const String& label, const String& text, const String& hint);
