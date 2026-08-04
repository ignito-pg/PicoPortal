# PicoPortal 0.1 design

## Scope

- Start a setup AP and scan for nearby networks before it opens.
- Redirect common Android, Apple, and Windows connectivity probes.
- Render Wi-Fi and application-defined settings without external assets.
- Return submitted values through `onSave`.
- Support blocking AP setup and non-blocking HTTP service in STA mode.

The library does not persist settings, connect to the selected network, or
reboot. HTTPS, enterprise Wi-Fi, OTA, uploads, and multi-page interfaces are
out of scope.

## Dependencies

PicoPortal uses `WiFi`, `WebServer`, and `DNSServer` from arduino-pico. It has
no registry dependencies, filesystem requirement, or JSON parser.

## Request flow

1. Validate field and AP configuration.
2. Scan and deduplicate SSIDs, keeping the strongest 20.
3. Start the AP, wildcard DNS, and HTTP server.
4. Render the form with a per-session CSRF token.
5. Validate the POST and call `onSave`.
6. Show success or restore the form with an escaped error.

`run()` stops the AP after an accepted save. `begin(cfg, false)` serves the
form on an existing network and must be paired with regular `handle()` calls.

## Security limits

- AP passwords must be empty or 8–63 characters; invalid values fail closed.
- Submitted passwords are never restored into a rejected form.
- SSIDs and custom values are length-limited and HTML-escaped.
- STA mode is unauthenticated HTTP. Use it only on a trusted network or add
  application-level authentication in `onSave`.

## Verification

- Host tests cover rendering, validation, CSRF, redirects, timeout wraparound,
  AP failure cleanup, and QR payloads.
- Both examples compile for Pico W, Pico 2 W, and Plasma 2350 W.
- AP setup, form submission, and joining a 2.4 GHz network were tested on a
  Plasma 2350 W.

## Release

Create the public repository, tag `0.1.0`, then submit it to the Arduino
Library Manager.
