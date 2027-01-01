// The display and everything that gets painted on it.
#pragma once
#include <Arduino.h>
#include <functional>
#include <vector>
#include "files.h"
#include "game.h"

// Little pictures for the coloured tiles. LETTER = no idea what it is, show its first letter
enum Pic : uint8_t { LETTER, WAVES, CHAT, NOTE, PAD, CHESS, REMOTE, GLOBE, HORNS, CHIP, PENCIL, PET, STAR, SUN, BULB, SPEAKER, PLAY, PAGE, CHECK, HELP, KEYB, MIC, BEAM, LEVEL, CARD, BATT, TOWER, PIN, WIND, LENS, PLUS, MOON, LETTERS, CLOCK, FRESH };
Pic picFor(const String& words);   // guesses from the name and what we know about it
struct Row { String title, info; bool star = false; Pic pic = LETTER; bool pin = false; };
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
    bool tiles = false;           // a coloured picture in front of the names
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

constexpr int LOOKS = 4;
void screenLook(int look, bool big);   // 0 light blue, 1 night, 2 high contrast, 3 ORCUS. big = big text
extern bool bigText;

void paintSplash(float t);          // t = seconds since the dolphin started to come up
extern float finX, leapT;          // a fin behind the tabs, a dolphin jumping across everything
void paintSlide(float u, int dir); // after the other paint functions: the new tab washes in from the right (1) or left (-1). u = 0..1
void paintDive(float t, const String& name, Pic pic);   // an app starts: the water rises over whatever was there
extern bool screenNews;            // a dot on Setup: there is a new Dolphfine
extern bool screenCharging;        // a little lightning in the battery
void paintLeap();                  // after the other paint functions
int screenTabX();                  // where the open tab is
void paintList(const List& l, int tab, float tabGlide, float bob, const String& hint, int battery);
void paintApps(const List& l, float tabGlide, float bob, const String& hint, int battery);         // star = loaded, starts at once
int gridCols();                    // Apps as tiles: how many next to each other
void paintGrid(const List& l, float top, float tabGlide, float bob, const String& hint, int battery);   // top = first row you see
bool paintPicture(const String& path, const String& hint);                                         // a jpg, png or bmp from the SD card
void paintExplorer(const List& l, const std::vector<FileItem>& items, const String& path, const String& ready, float tabGlide, float bob, const String& hint, int battery);
void paintMenu(const std::vector<const char*>& names, int sel, float t);     // little window on top, like a right click
enum Setting : uint8_t { SET_DESK, SET_WIFI, SET_BRIGHT, SET_LOOK, SET_TEXT, SET_MOTION, SET_SOUND, SET_LIGHT, SET_DIM, SET_AUTO, SET_WEB, SET_GAME, SET_CHECK, SET_AUTOUP, SET_UPDATE, SET_HELP, SETTINGS };
extern const char* const SETTING[SETTINGS];
struct SetupView { String wifi; int bright, look; bool big; int tween, sound, color, dim; bool autoStart; int best; bool autoUpdate; String update; bool desk; };     // tween: 0 still, 1 fast, 2 normal, 3 slow. sound: 0 off, 1 quiet, 2 loud
int setupRows();                   // how many fit on the screen
void paintSetup(const SetupView& s, int sel, float scroll, float glide, float bob, int battery);
void paintProgress(const String& title, const String& step, float part, const String& detail, const String& hint, bool solid = false);   // part 0..1, below 0 = nobody knows. solid = the chip gets erased, see loader.h
void paintGame(const Game& g, const String& name, int percent, bool ready);   // percent -1 = no download, ready = it is finished
void paintCharging(int battery, float t);   // t = seconds since it opened
constexpr int MV_LOG = 600;                  // charging test: millivolts plus these flags
constexpr uint16_t MV_VALUE = 0x1FFF, MV_MARK = 0x2000, MV_PC = 0x4000, MV_CHARGING = 0x8000;
void paintPower(const uint16_t* log, uint32_t count, int mv, int battery, bool charging, bool pc, const String& hint);
void paintMessage(const String& title, const String& text, const String& hint);
void paintInput(const String& label, const String& text, const String& hint, bool capital = false);   // capital: the next letter will be one
int paintReader(const String& name, const String& text, uint32_t start, uint32_t size);   // one page of a text file. Says how many bytes fitted
