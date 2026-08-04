#pragma once

/* Minimal host-side IPAddress mock for PicoPortal unit tests. */

#include <stdint.h>
#include <stdio.h>

#include "Arduino.h"

class IPAddress {
public:
  IPAddress() : IPAddress(0, 0, 0, 0) {}
  IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
    _octets[0] = a;
    _octets[1] = b;
    _octets[2] = c;
    _octets[3] = d;
  }

  String toString() const {
    char buf[16];
    snprintf(buf, sizeof(buf), "%u.%u.%u.%u", _octets[0], _octets[1], _octets[2], _octets[3]);
    return String(buf);
  }

  uint8_t operator[](int i) const { return _octets[i]; }

private:
  uint8_t _octets[4];
};
