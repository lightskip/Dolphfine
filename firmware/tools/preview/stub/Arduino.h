// The few Arduino things screen.cpp uses, for the PC.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <string>
#include <type_traits>
using std::min; using std::max;
template <class T, class A, class B> T constrain(T v, A a, B b) { return v < a ? (T)a : v > b ? (T)b : v; }
extern uint32_t fakeMillis;
inline uint32_t millis() { return fakeMillis; }
inline uint32_t micros() { return fakeMillis * 1000; }
inline void delayMicroseconds(int) {}
struct String {
    std::string s;
    String() {} String(const char* c) : s(c ? c : "") {} String(char c) : s(1, c) {}
    template <class T, class = std::enable_if_t<std::is_integral<T>::value>> String(T v) : s(std::to_string(v)) {}
    String(float v, int d = 2) { char b[40]; snprintf(b, 40, "%.*f", d, v); s = b; }
    size_t length() const { return s.size(); } const char* c_str() const { return s.c_str(); }
    void remove(int i, int n = 1 << 20) { s.erase(i, n); }
    int indexOf(char c, int from = 0) const { auto p = s.find(c, from); return p == std::string::npos ? -1 : (int)p; }
    String substring(int a, int b = 1 << 20) const { return a >= (int)s.size() ? String() : String(s.substr(a, b - a).c_str()); }
    void replace(const char* a, const char* b) { for (size_t p = 0; (p = s.find(a, p)) != std::string::npos; p += strlen(b)) s.replace(p, strlen(a), b); }
    void toLowerCase() { for (auto& ch : s) ch = tolower(ch); }
    int lastIndexOf(char c) const { auto p = s.rfind(c); return p == std::string::npos ? -1 : (int)p; }
    int indexOf(const char* w) const { auto p = s.find(w); return p == std::string::npos ? -1 : (int)p; }
    bool equalsIgnoreCase(const String& o) const { return !strcasecmp(s.c_str(), o.s.c_str()); }
    char operator[](size_t i) const { return s[i]; }
    bool operator==(const String& o) const { return s == o.s; } bool operator!=(const String& o) const { return s != o.s; }
    String& operator+=(const String& o) { s += o.s; return *this; }
    const char* begin() const { return s.data(); } const char* end() const { return s.data() + s.size(); }
};
inline String operator+(const String& a, const String& b) { String r = a; r += b; return r; }
