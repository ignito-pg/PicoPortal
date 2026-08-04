# PicoPortal

A captive-portal Wi-Fi and settings provisioning library for Raspberry Pi
Pico W, Pico 2 W, and other CYW43-based boards running
[arduino-pico](https://github.com/earlephilhower/arduino-pico).

The device boots an access point, the phone or laptop's captive-portal
sign-in sheet pops up automatically, and the user fills out a
schema-driven form: pick a Wi-Fi network (or type one in), set a password,
and fill in whatever other fields the sketch registered (numbers, toggles,
selects, text). The submitted values are handed to the sketch in a single
callback — PicoPortal does not persist anything and does not reboot the
device. The sketch owns storage (flash, LittleFS, EEPROM emulation,
whatever) and decides when to reboot.

It depends only on libraries bundled with the arduino-pico core (`WiFi`,
`WebServer`, `DNSServer`) — no filesystem, no JSON library, no async-TCP
dependency. MIT licensed.

## Supported boards

Any arduino-pico board with a CYW43 radio:

- Raspberry Pi Pico W
- Raspberry Pi Pico 2 W
- Pimoroni Plasma 2350 W and similar CYW43-equipped boards

Boards without a CYW43 radio (plain Pico / Pico 2) can't run this — there's
no Wi-Fi to provision.

## Quickstart

```cpp
#include <PicoPortal.h>

PicoPortal portal;

void setup() {
  Serial.begin(115200);

  portal.addField({.key = "interval", .label = "Update interval (s)",
                    .type = PortalFieldType::Number, .defaultValue = "30"});
  portal.addField({.key = "beep", .label = "Beep on save",
                    .type = PortalFieldType::Toggle, .defaultValue = "1"});

  portal.onStatus([](const char *m) { Serial.println(m); });
  portal.onSave([](const PicoPortal::Submission &s) {
    for (const auto &e : s.entries()) {
      const char *value = e.first == "pass" ? "(redacted)" : e.second.c_str();
      Serial.printf("%s = %s\n", e.first.c_str(), value);
    }
    return true;  // true -> success page, run() returns
  });

  PicoPortalConfig cfg;
  cfg.apSsid = "MyDevice-Setup";
  cfg.apPassword = "";  // empty -> open AP; set 8+ chars for WPA2

  if (portal.run(cfg)) rp2040.reboot();
}

void loop() {}
```

See `examples/BasicPortal/BasicPortal.ino` for the full runnable version.

Build the example with `arduino-cli`:

```sh
arduino-cli compile --library . -b rp2040:rp2040:rpipicow examples/BasicPortal
```

(swap the FQBN for your board, e.g. `rp2040:rp2040:rpipico2w`).

`examples/ConnectionTest` collects credentials, attempts a Wi-Fi connection,
and prints the result to Serial at 115200 baud. It keeps credentials in RAM
only.

## API summary

**`PortalField`** — one form field:

```cpp
struct PortalField {
  String key;            // form name + Submission lookup key (unique, non-empty)
  String label;
  PortalFieldType type;  // Text, Password, Number, Toggle, Select
  String placeholder;
  String defaultValue;   // prefill / initial state ("1" checks a Toggle)
  String options;        // Select only: pipe-separated, "opt1|opt2|opt3"
  String hint;           // small help text under the input
  bool required;
};
```

Keys are validated when the portal starts: `begin()`/`run()` return `false`
(with an `onStatus` message saying why) if any key is empty or duplicated,
or collides with a reserved name — `csrf` always, plus `ssid`, `pass`,
`ssid_select`, and `ssid_manual` when `includeWifiFields` is true.

**`PicoPortalConfig`** — how the portal runs:

| field | default | meaning |
|---|---|---|
| `apSsid` | `"PicoPortal"` | AP network name |
| `apPassword` | empty | empty → open AP; otherwise WPA2 (8–63 characters) |
| `title` | `"Device Setup"` | page `<h1>`/`<title>` |
| `apIp` | `192.168.4.1` | AP gateway/DNS-catch-all address |
| `httpPort` | `80` | |
| `timeoutMs` | `0` | `run()` gives up after this long; `0` = never |
| `scanBeforeAp` | `true` | STA-scan for the SSID picker before the AP starts |
| `includeWifiFields` | `true` | auto-prepend the ssid/pass section |

**`PicoPortal::Submission`** — what `onSave` receives: `value(key)`,
`has(key)`, and `entries()` for the full ordered list. Keys `"ssid"` and
`"pass"` are present whenever `includeWifiFields` is true; every registered
field key is present too (`Toggle` as `"1"`/`"0"`, everything else as the
raw submitted text).

**Blocking vs. non-blocking**: `run(cfg)` is `begin(cfg) + handle()` looped
until saved or timed out — the common case for a one-shot setup flow.
For a steady-state settings page (e.g. re-opening the form later while
already on the home Wi-Fi), call `begin(cfg, /*startAp=*/false)` to skip
the AP/DNS bring-up and serve the same form over the existing STA
connection, then call `handle()` from `loop()`. In this mode the
captive-portal redirects are disabled — unknown paths return a plain 404.

> **Security note:** with `startAp=false` the form is plain, unauthenticated
> HTTP on whatever network the device has joined. A per-session CSRF token
> (embedded in the form, required on every POST) blocks cross-origin browser
> submissions, but *any* client that can reach the device can open the page
> and submit it. Treat this mode as opt-in for trusted networks, serve it
> only temporarily, or do your own authentication/validation inside `onSave`
> before accepting values.

**`PicoPortal::wifiQr(ssid, password)`** — returns a
`WIFI:T:WPA;S:..;P:..;;` join-string payload (`T:nopass` and no `P:`
segment when the password is empty) for rendering a scan-to-join QR code.
Escaping and QR rendering are the sketch's job; this just builds the
string.

## Captive-portal notes

- DNS catch-all resolves every hostname to the AP IP, and the HTTP server
  answers the OS probe paths so the sign-in sheet pops automatically:
  Android `/generate_204` & `/gen_204`, iOS/macOS `/hotspot-detect.html`,
  Windows `/ncsi.txt` & `/connecttest.txt` & `/redirect`, plus a
  not-found fallback — all redirected to the portal page.
- The SSID picker is populated before the AP starts (`scanBeforeAp`), so it
  does not rescan while the portal is open. A manual SSID field is included.
- WPA2 requires an 8–63 character password; `begin()` validates this and
  rejects invalid AP configuration rather than opening an unsecured network.

## Verification

Run `extras/tests/run_tests.sh` for host-side tests. Both examples compile for
Pico W, Pico 2 W, and Pimoroni Plasma 2350 W. The portal and a successful
2.4 GHz Wi-Fi connection have been verified on a Plasma 2350 W.

## Credits

- Styling is [dev.css](https://devcss.devins.page) by intergrav, vendored
  in `extras/page/dev.css` (MIT license, full text in
  `extras/page/dev.css.LICENSE`).
- The captive-portal flow was inspired by the pattern used in the
  `WifiProvisioner`-style setup screen from an earlier ESP32 project
  (OpenFlightBoard's device-setup work), reworked here for arduino-pico's
  CYW43 stack and a schema-driven, persistence-free API.

## Related projects

Not to be confused with
[CodyTolene/Pico-Portal](https://github.com/CodyTolene/Pico-Portal), a
CircuitPython captive-portal library for the Pico. This project is a
C++/Arduino library for the arduino-pico core; the two are unrelated
besides the similar name and target hardware family.
