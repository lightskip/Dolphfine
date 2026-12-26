// The keyboard. The key chip (TCA8418) pulls a wire low the moment a key moves,
// so we react right away instead of asking "anything pressed?" every 200 ms.
#pragma once
#include <Arduino.h>

enum KeyCode : uint8_t { K_NONE, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_ENTER, K_ESC, K_DEL, K_TAB, K_CHAR };

struct Key {
    KeyCode code = K_NONE;
    char ch = 0;          // the letter, also filled for the arrow keys (; , . /)
    uint32_t at = 0;      // micros() when the key went down, used to measure the delay
};

bool keysBegin();
Key keysRead();           // K_NONE when nothing happened
void keysInject(Key k);   // used by tools/remote.py to press keys from the PC
bool keysHeld();          // any arrow or delete key currently held?
