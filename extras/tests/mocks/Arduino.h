#pragma once

/*
Minimal host-side Arduino mock for PicoPortal unit tests.

Provides just what src/PicoPortal.cpp + src/PicoPortal.h use:
  - a faithful-enough String class (concat, compare, indexOf, substring, ...)
  - millis()/delay() backed by a settable fake clock (g_fakeMillis)
  - PROGMEM / PGM_P no-ops
  - a mock `rp2040` object with a deterministic hwrand32()
*/

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <utility>

#define PROGMEM
typedef const char *PGM_P;

// ---------------------------------------------------------------------------
// String
// ---------------------------------------------------------------------------

class String {
public:
  String() {}
  String(const char *s) : _s(s ? s : "") {}
  String(const std::string &s) : _s(s) {}
  String(char c) : _s(1, c) {}
  String(int v) : _s(std::to_string(v)) {}
  String(unsigned int v) : _s(std::to_string(v)) {}
  String(long v) : _s(std::to_string(v)) {}
  String(unsigned long v) : _s(std::to_string(v)) {}

  unsigned int length() const { return (unsigned int)_s.size(); }
  const char *c_str() const { return _s.c_str(); }
  void reserve(unsigned int n) { _s.reserve(n); }

  char operator[](unsigned int i) const { return i < _s.size() ? _s[i] : '\0'; }

  int indexOf(char c, unsigned int from = 0) const {
    if (from >= _s.size()) return -1;
    std::string::size_type p = _s.find(c, from);
    return (p == std::string::npos) ? -1 : (int)p;
  }

  // Arduino semantics: [from, to), indices clamped, swapped if reversed.
  String substring(unsigned int from, unsigned int to) const {
    if (from > to) {
      unsigned int t = from;
      from = to;
      to = t;
    }
    if (from >= _s.size()) return String();
    if (to > _s.size()) to = (unsigned int)_s.size();
    return String(_s.substr(from, to - from));
  }
  String substring(unsigned int from) const { return substring(from, (unsigned int)_s.size()); }

  String &operator+=(const String &o) {
    _s += o._s;
    return *this;
  }
  String &operator+=(const char *o) {
    _s += (o ? o : "");
    return *this;
  }
  String &operator+=(char c) {
    _s += c;
    return *this;
  }

  bool operator==(const String &o) const { return _s == o._s; }
  bool operator==(const char *o) const { return _s == (o ? o : ""); }
  bool operator!=(const String &o) const { return !(*this == o); }
  bool operator!=(const char *o) const { return !(*this == o); }

  friend String operator+(String a, const String &b) {
    a += b;
    return a;
  }
  friend String operator+(String a, const char *b) {
    a += b;
    return a;
  }
  friend String operator+(String a, char b) {
    a += b;
    return a;
  }
  friend String operator+(const char *a, const String &b) {
    String r(a);
    r += b;
    return r;
  }

  // Test convenience (not part of the Arduino API).
  const std::string &stdstr() const { return _s; }

private:
  std::string _s;
};

// ---------------------------------------------------------------------------
// Fake clock
// ---------------------------------------------------------------------------

inline uint32_t g_fakeMillis = 0;

inline uint32_t millis() { return g_fakeMillis; }
inline void delay(uint32_t ms) { g_fakeMillis += ms; }

// ---------------------------------------------------------------------------
// rp2040.hwrand32() mock: deterministic incrementing values
// ---------------------------------------------------------------------------

struct MockRP2040 {
  uint32_t nextRand = 0x11111111u;
  uint32_t hwrand32() { return nextRand++; }
};

inline MockRP2040 rp2040;
