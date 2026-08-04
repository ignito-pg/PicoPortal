// BasicPortal: minimal PicoPortal usage.
//
// Boots an access point named "PicoPortal-Setup", asks for Wi-Fi credentials
// plus two custom fields, then reboots on a successful save. This example
// does not persist the submitted values anywhere; a real sketch would write
// them to flash (LittleFS, EEPROM emulation, etc.) inside onSave() before
// returning true.
//
// Board: Raspberry Pi Pico W / Pico 2 W (or any arduino-pico CYW43 board).

#include <PicoPortal.h>

PicoPortal portal;

void setup() {
  Serial.begin(115200);

  portal.addField({.key = "interval",
                    .label = "Update interval (s)",
                    .type = PortalFieldType::Number,
                    .defaultValue = "30",
                    .hint = "How often the device refreshes its data."});

  portal.addField({.key = "beep",
                    .label = "Beep on save",
                    .type = PortalFieldType::Toggle,
                    .defaultValue = "1"});

  portal.onStatus([](const char *msg) { Serial.println(msg); });

  portal.onSave([](const PicoPortal::Submission &s) {
    Serial.println("Submitted values:");
    for (const auto &entry : s.entries()) {
      // Don't log credentials.
      const char *val = (entry.first == "pass") ? "(redacted)" : entry.second.c_str();
      Serial.printf("  %s = %s\n", entry.first.c_str(), val);
    }
    return true;  // accept and finish
  });

  PicoPortalConfig cfg;
  cfg.apSsid = "PicoPortal-Setup";
  cfg.apPassword = "";  // open AP; set an 8+ char password to require WPA2

  if (portal.run(cfg)) {
    Serial.println("Setup complete, rebooting...");
    rp2040.reboot();
  }
}

void loop() {
  // run() blocks until saved (or timeout, if cfg.timeoutMs is set), so
  // nothing to do here.
}
