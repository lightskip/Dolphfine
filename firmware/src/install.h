#pragma once
#include <Arduino.h>

constexpr const char* DIR = "/Dolphfine";
constexpr const char* SAVES = "/Dolphfine/saves";

bool sdBegin();
String saveName(const String& path);             // "/Dolphfine/Chess.bin" -> "Chess"
bool isLoaded(const String& path);               // already inside the Cardputer?
bool installFirmware(const String& path);        // job: SD card -> internal memory
[[noreturn]] void startLoadedFirmware();         // jump into it
bool somethingLoaded();
String loadedPath();                             // file of the firmware that is inside right now
void firmwareMoved(const String& from, const String& to);   // its saved settings follow the new name
String radioName();                      // the LoRa chip on the cap, empty = no cap
