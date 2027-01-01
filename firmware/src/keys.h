// The keyboard. The key chip (TCA8418) pulls a wire low the moment a key moves,
// so we react right away instead of asking "anything pressed?" every 200 ms.
#pragma once
#include <Arduino.h>

enum KeyCode : uint8_t { K_NONE, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_ENTER, K_ESC, K_DEL, K_TAB, K_CHAR };

struct Key {
    KeyCode code = K_NONE;
    char ch = 0;          // the letter, also filled for the arrow keys (; , . /)
    uint32_t at = 0;      // micros() when the key went down, used to measure the delay
    bool again = false;   // the key is held down and repeats
};

bool keysBegin();
Key keysRead();           // K_NONE when nothing happened
void keysInject(Key k);   // used by tools/remote.py to press keys from the PC
extern uint64_t keysDown, keysSeen;   // every key as one bit, row * 14 + column. For the check-up
// While you type: tap Aa once and only the next letter is a capital, so one hand is enough.
extern bool keysTyping;
bool keysCapital();       // will the next letter be a capital?
void keysWait(uint32_t ms);   // rests until a key moves, at most this long
extern void (*keysRaw)(int key, bool down);   // PC desk: gets every key going down and up (row * 14 + column, 56 = button on top). Then nobody else does
bool keysHeld();          // did the last key come from holding it down? The first press does not count
