#pragma once
#include <Arduino.h>
#include <vector>

struct Net { String ssid; int rssi; bool open; };
void wifiFull(bool on);                               // full speed, or naps between two messages (cooler)
void wifiRest();                                      // off again, if nobody needs it
void wifiWarmUp();                                    // connect in the background, never blocks
bool wifiKnown();                                     // any network saved?
bool wifiConnected();
String wifiName();
int wifiAir(uint8_t best[14]);                        // job: networks around, and the strongest one on every channel, 0..100
bool wifiScan(std::vector<Net>& out);                 // job
bool wifiJoin(const String& ssid, const String& pw);  // job, saves it when it worked
bool wifiJoinSaved(const String& ssid);               // job
bool wifiIsSaved(const String& ssid);
void wifiForget(const String& ssid);
// job: newest release of owner/repo -> SD card
bool download(const String& repo, const String& pattern, const String& target);

// Every version there is, newest first. For going back when the newest one has a problem.
struct Version { String name, info, url, sha; };
bool downloadApp(const Version& v, const String& name);
bool versionsGithub(const String& repo, const String& pattern, std::vector<Version>& out, int most);   // job
bool versionsLibrary(const String& id, std::vector<Version>& out);                           // job
bool versionNewest(const String& repo, const String& pattern, Version& out);                 // job, no test versions
bool downloadFile(const Version& v, const String& target);                                   // job
bool newerThan(const String& a, const String& b);     // "1.10" is newer than "1.9"

// Dolphfine's own picks. The newest list is on GitHub, the last one we got stays on the card.
constexpr const char* LIST_FILE = "/Dolphfine/list.txt";
bool listUpdate();                                    // job: newest list -> LIST_FILE

// The big online library (LauncherHub, the same list M5Burner shows).
inline const char* libraryFile(bool newest) { return newest ? "/Dolphfine/library-new.txt" : "/Dolphfine/library.txt"; }
bool wifiOnline();                                             // job: connect with a saved network
bool libraryUpdate(bool newest);                                          // job: whole list -> libraryFile, one per line: id \t name \t author
bool libraryDownload(const String& id, const String& target);  // job
