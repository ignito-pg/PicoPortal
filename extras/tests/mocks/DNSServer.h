#pragma once

/* Minimal host-side DNSServer stub for PicoPortal unit tests. */

#include <stdint.h>

#include "Arduino.h"
#include "IPAddress.h"

class DNSServer {
public:
  bool start(uint16_t port, const String &domainName, IPAddress resolvedIP) {
    (void)port;
    (void)domainName;
    (void)resolvedIP;
    started = startResult;
    return startResult;
  }
  void stop() { started = false; }
  void processNextRequest() { processedCount++; }

  bool startResult = true;
  bool started = false;
  int processedCount = 0;
};
