// Presses keys the way the key chip reports them, see run.py.
#include "../../src/keys.h"
#include <Wire.h>
#include <cstdio>
#include <deque>
#include <string>
uint32_t now = 1000; FakeWire Wire; static std::deque<uint8_t> events;
int digitalRead(int pin) { return pin == 11 ? events.empty() : 1; }
int FakeWire::read() { if (reg == 3) return events.size() & 15; if (reg == 4 && !events.empty()) { int e = events.front(); events.pop_front(); return e; } return 0; }
static const char* MAP[4] = {"`1234567890-=\b", "\tqwertyuiop[]\\", "\1\2asdfghjkl;'\n", "\1\1\1zxcvbnm,./ "};
static void event(char ch, bool down) {
    for (int r = 0; r < 4; r++) for (int c = 0; c < 14; c++) if (MAP[r][c] == ch) { events.push_back((c / 2 * 10 + 1 + r + (c & 1) * 4) | (down ? 128 : 0)); return; }
}
static std::string got() { std::string s; for (Key k = keysRead(); k.code != K_NONE; k = keysRead()) s += k.ch; return s; }
static std::string tap(const char* keys) { std::string s; for (; *keys; keys++) { event(*keys, true); event(*keys, false); s += got(); now += 50; } return s; }
static int bad = 0;
static void check(const char* what, const std::string& is, const std::string& want) { bool ok = is == want; bad += !ok; printf("%s  %s: \"%s\"%s\n", ok ? "ok " : "BAD", what, is.c_str(), ok ? "" : (" instead of \"" + want + "\"").c_str()); }
int main() {
    const char AA = 2; std::string aa(1, AA);
    keysTyping = true;
    check("normal letters", tap("abc"), "abc");
    check("tap Aa, one capital", tap((aa + "abc").c_str()), "Abc");
    check("tap Aa twice, no capital", tap((aa + aa + "ab").c_str()), "ab");
    check("tap Aa, a sign", tap((aa + "1a").c_str()), "!a");
    event(AA, true); std::string s = got(); s += tap("ab"); event(AA, false); s += got(); s += tap("c"); check("hold Aa", s, "ABc");
    event(AA, true); event('a', true); event(AA, false); event('a', false); s = got(); s += tap("b"); check("let go of Aa first", s, "Ab");
    event('a', true); event(AA, true); event('a', false); s = got(); event('b', true); event('b', false); event(AA, false); s += got(); s += tap("c"); check("fast typing, keys overlap", s, "aBc");
    tap(aa.c_str()); check("the sign on the screen comes", keysCapital() ? "yes" : "no", "yes"); tap("a"); check("and goes", keysCapital() ? "yes" : "no", "no");
    tap(aa.c_str()); keysTyping = false; check("outside of typing it does nothing", tap((";" + aa + ".a").c_str()), ";.a");
    keysTyping = true; check("and is forgotten later", tap("a"), "a");
    keysTyping = false; event(AA, true); s = got(); s += tap("a"); event(AA, false); got(); check("holding it still works in lists", s, "A");
    event('.', true); got(); check("first press is not held", keysHeld() ? "held" : "no", "no");
    now += 1000; Key k = keysRead(); check("later it repeats", k.again && keysHeld() ? "held" : "no", "held");
    event('.', false); got(); check("let go", keysHeld() ? "held" : "no", "no");
    return bad;
}
