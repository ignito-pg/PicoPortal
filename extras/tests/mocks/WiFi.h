#pragma once

/*
Minimal host-side WiFi mock for PicoPortal unit tests.

Stubs only the calls PicoPortal makes: mode / scanNetworks / SSID / RSSI /
scanDelete / softAPConfig / softAP / softAPdisconnect. Test knobs are plain
public members; reset() restores defaults.
*/

#include <stdint.h>

#include <vector>

#include "Arduino.h"
#include "IPAddress.h"

#define WIFI_OFF 0
#define WIFI_STA 1
#define WIFI_AP 2

class MockWiFi {
public:
  struct ScanEntry {
    String ssid;
    int32_t rssi;
  };

  // ---- API used by PicoPortal ----
  void mode(int m) {
    lastMode = m;
    modeCalls.push_back(m);
  }

  int scanNetworks() { return scanResultOverride != -2 ? scanResultOverride : (int)scanResults.size(); }
  String SSID(int i) { return scanResults[(size_t)i].ssid; }
  int32_t RSSI(int i) { return scanResults[(size_t)i].rssi; }
  void scanDelete() { scanDeleted = true; }

  bool softAPConfig(IPAddress ip, IPAddress gateway, IPAddress subnet) {
    apIp = ip;
    (void)gateway;
    (void)subnet;
    return softAPConfigResult;
  }

  bool softAP(const char *ssid, const char *password = nullptr) {
    apSsid = String(ssid);
    apPassword = String(password ? password : "");
    apActive = softAPResult;
    return softAPResult;
  }

  bool softAPdisconnect(bool wifioff) {
    (void)wifioff;
    apActive = false;
    return true;
  }

  // ---- test knobs / recorded state ----
  std::vector<ScanEntry> scanResults;
  int scanResultOverride = -2;  // -2 = use scanResults.size()
  bool softAPResult = true;
  bool softAPConfigResult = true;

  int lastMode = -1;
  std::vector<int> modeCalls;
  bool scanDeleted = false;
  bool apActive = false;
  String apSsid;
  String apPassword;
  IPAddress apIp;

  void reset() { *this = MockWiFi(); }
};

inline MockWiFi WiFi;
