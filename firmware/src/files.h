// Everything the explorer does with files and folders on the SD card.
#pragma once
#include <Arduino.h>
#include <vector>

struct FileItem { String name; uint32_t size = 0; uint16_t date = 0; bool folder = false; };

bool filesList(const String& dir, std::vector<FileItem>& out);   // folders first, then A to Z
bool filesDelete(const String& path);                            // also whole folders
bool filesCopy(const String& from, const String& to);            // job, shows progress
constexpr const char *PINS = "/Dolphfine/on-top.txt", *RECENT = "/Dolphfine/recent.txt";   // apps you keep on top, apps you started last (newest first)
std::vector<String> linesRead(const char* file);                 // a small list on the card, one path per line
void linesWrite(const char* file, const std::vector<String>& v);
bool filesSpace(uint64_t& free, uint64_t& total);                // job: can take some seconds on a big card
String filesFree(const String& path);                            // "a.bin" -> "a (2).bin" if a.bin exists
String filesJoin(const String& dir, const String& name);
String filesSize(uint32_t bytes);
