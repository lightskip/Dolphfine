// ORCUS, the other Dolphfine: the sea from straight above. Apps are floes, an orca holds the one you picked.
// (The orca is the biggest dolphin there is. Its Latin name Orcinus comes from Orcus, the Roman god of the dead.)
// screen.cpp sends every picture here while this look is on.
#pragma once
#include "../paint.h"
extern bool orcus;                       // this look is on
constexpr int ORCUS = 3;                 // its place in LOOK

void orcusHint(const String& hint, const String& right, bool small);
void orcusTile(int x, int y, int size, const String& name, Pic pic, bool hot = false);
void orcusList(const List& l, int tab, float glide, float bob, const String& hint, int battery);     // Apps, Get and every other list
void orcusGrid(const List& l, float top, float glide, const String& hint, int battery);
void orcusExplorer(const List& l, const std::vector<FileItem>& items, const String& path, const String& ready, float glide, const String& hint, int battery);
void orcusSetup(const SetupView& s, int sel, float scroll, float glide, const String& hint, const String& right, int battery);
void orcusMenu(const std::vector<const char*>& names, int sel, float t);
void orcusProgress(const String& title, const String& step, float part, const String& detail);        // only the floe, loader.cpp does the sea
void orcusSplash(float t);
void orcusDive(float t, const String& name);
void orcusCharging(int battery, float t);
void orcusPaper(const String& title, int room = 206);    // one big floe to write on
void orcusLeap(float t);
int orcusEdge(int y);                    // a broken edge, 0 to 7

// what it borrows from screen.cpp
void sliding(const String& s, int x, int y, int w, const lgfx::IFont* f, uint16_t col);          // the small line below the name
int slideBy(const String& s, int over, int which = 0);  // text that is `over` pixels too long: how far it has moved by now
void icon(const FileItem& f, int x, int y, bool ready, bool on);
void settingValue(const SetupView& s, int i, int y, int right, int room, uint16_t fg, uint16_t bg);
int wrapped(const String& s, int x, int y, int w, int lineH, const lgfx::IFont* f, bool draw = true, int col = -1);
String plainText(const String& s);
uint16_t stored(uint16_t v);
