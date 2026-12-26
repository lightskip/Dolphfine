// A small web page in your own Wi-Fi to manage the SD card from a phone or PC.
#pragma once
#include <Arduino.h>

bool webStart();
void webStop();
String webAddress();        // "192.168.1.20"
String webCode();           // four digits, only shown on the Cardputer's screen
int webMoved();             // files sent or received so far
String webWantsStart();     // a firmware the page asked to start, or empty
