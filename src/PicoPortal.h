#pragma once

// Captive-portal Wi-Fi and settings provisioning for arduino-pico CYW43
// boards. PicoPortal collects values; the sketch owns validation, storage,
// connection, and reboot behavior.

#include <Arduino.h>
#include <IPAddress.h>
#include <functional>
#include <vector>

enum class PortalFieldType : uint8_t {
  Text,
  Password,
  Number,   // rendered with a decimal keyboard hint; delivered as text
  Toggle,   // checkbox; submitted value is "1" or "0"
  Select,   // options string, pipe-separated: "opt1|opt2|opt3"
};

struct PortalField {
  String key;            // form name + Submission lookup key (unique, required)
  String label;
  PortalFieldType type = PortalFieldType::Text;
  String placeholder;
  String defaultValue;   // prefill / initial state ("1" checks a Toggle)
  String options;        // Select only: pipe-separated values
  String hint;           // small help text rendered under the input
  bool required = false;
};

struct PicoPortalConfig {
  String apSsid = "PicoPortal";
  String apPassword;                    // empty, or 8-63 characters for WPA2
  String title = "Device Setup";        // page <h1> and <title>
  IPAddress apIp = IPAddress(192, 168, 4, 1);
  uint16_t httpPort = 80;
  uint32_t timeoutMs = 0;               // run(): give up after this long; 0 = never
  bool scanBeforeAp = true;             // STA scan to fill the SSID picker
  bool includeWifiFields = true;        // auto-prepend the ssid/pass section
};

class PicoPortal {
public:
  // Submitted key→value pairs. Keys "ssid" and "pass" are always present when
  // cfg.includeWifiFields is true; all registered field keys are present
  // (Toggles as "1"/"0", everything else as the raw submitted text).
  class Submission {
  public:
    String value(const String &key) const;   // "" if absent
    bool has(const String &key) const;
    const std::vector<std::pair<String, String>> &entries() const { return _entries; }
  private:
    friend class PicoPortal;
    std::vector<std::pair<String, String>> _entries;
  };

  using StatusFn = std::function<void(const char *)>;
  // Return true to accept: portal shows the success page and finishes.
  // Return false to reject: portal re-shows the form with an error banner.
  using SaveFn = std::function<bool(const Submission &)>;

  PicoPortal() = default;
  ~PicoPortal();  // stops the server/DNS and shuts down the AP if still active

  // Not copyable or movable: the instance owns the server/DNS/AP lifecycle and
  // registered HTTP handlers capture `this`.
  PicoPortal(const PicoPortal &) = delete;
  PicoPortal &operator=(const PicoPortal &) = delete;
  PicoPortal(PicoPortal &&) = delete;
  PicoPortal &operator=(PicoPortal &&) = delete;

  // Field keys must be unique, non-empty, and (when cfg.includeWifiFields is
  // true) must not collide with the built-in names "ssid", "pass",
  // "ssid_select", "ssid_manual"; "csrf" is always reserved. Violations are
  // reported via onStatus and make begin()/run() return false.
  void addField(const PortalField &field);
  void onStatus(StatusFn cb) { _onStatus = cb; }
  void onSave(SaveFn cb) { _onSave = cb; }

  // Blocking convenience: begin() + handle() loop until saved or timeout.
  // true → a submission was accepted (caller persists earlier via onSave and
  // typically reboots); false → timeout or begin() failure.
  bool run(const PicoPortalConfig &cfg);

  // Non-blocking API (run() is built on these; also lets a sketch serve the
  // same form later in STA mode — pass startAp=false to skip AP+DNS and just
  // serve HTTP on the current connection).
  //
  // SECURITY: with startAp=false the form is plain, unauthenticated HTTP on
  // whatever network the device has joined. A per-session CSRF token blocks
  // cross-origin browser submissions, but any client that can reach the
  // device can open the page and POST /save. Treat this mode as opt-in for
  // trusted networks, serve it only temporarily, or authenticate/validate
  // inside onSave before accepting.
  bool begin(const PicoPortalConfig &cfg, bool startAp = true);
  void handle();                         // service DNS + HTTP; call every loop
  bool finished() const { return _finished; }
  void end();                            // stop server/DNS and any AP it started

  // SSIDs found by the pre-AP scan (strongest first, deduplicated).
  const std::vector<String> &networks() const { return _networks; }

  // Join-string payload for a QR code, e.g. "WIFI:T:WPA;S:MyAp;P:pw;;"
  // ("T:nopass", no P: segment, when password is empty). Escapes \ ; , " :
  static String wifiQr(const String &ssid, const String &password);

private:
  std::vector<PortalField> _fields;
  std::vector<String> _networks;
  StatusFn _onStatus;
  SaveFn _onSave;
  bool _finished = false;
  bool _lastSaveRejected = false;
  String _lastError;       // message shown in the form's error banner
  PicoPortalConfig _cfg;
  void *_impl = nullptr;   // WebServer/DNSServer live in the .cpp only

  void status(const char *msg);
  bool validateFields();
  void scanNetworks();
  String renderForm() const;
  void handleRoot();
  void handleSave();
  void handleCss();
  void handleProbe();
  void handleNotFound();
};
