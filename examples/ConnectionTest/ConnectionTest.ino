// ConnectionTest: verify credentials collected by PicoPortal can join Wi-Fi.
//
// The credentials are held only in RAM. After a reset, the setup portal starts
// again so another connection can be tested.

#include <PicoPortal.h>
#include <WiFi.h>

PicoPortal portal;

String submittedSsid;
String submittedPassword;

void setup() {
  Serial.begin(115200);

  // Give the USB serial port time to reconnect after flashing or a reset.
  delay(2000);

  portal.onStatus([](const char *msg) { Serial.println(msg); });

  portal.onSave([](const PicoPortal::Submission &submission) {
    submittedSsid = submission.value("ssid");
    submittedPassword = submission.value("pass");
    return true;
  });

  PicoPortalConfig config;
  config.apSsid = "PicoPortal-Setup";
  config.apPassword = "";
  config.title = "Wi-Fi Connection Test";

  if (!portal.run(config)) {
    Serial.println("TEST ERROR: portal failed to run");
    return;
  }

  Serial.printf("CONNECTING: %s\n", submittedSsid.c_str());

  WiFi.mode(WIFI_STA);
  if (submittedPassword.length() == 0) {
    WiFi.beginNoBlock(submittedSsid.c_str());
  } else {
    WiFi.beginNoBlock(submittedSsid.c_str(), submittedPassword.c_str());
  }

  const uint32_t timeoutMs = 30000;
  const uint32_t startedAt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startedAt < timeoutMs) {
    delay(500);
    Serial.print('.');
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("CONNECTED: %s\n", WiFi.SSID().c_str());
    Serial.printf("IP: %s\n", WiFi.localIP().toString().c_str());
    Serial.printf("RSSI: %d dBm\n", WiFi.RSSI());
  } else {
    Serial.printf("CONNECTION FAILED: status %d\n", WiFi.status());
  }
}

void loop() {}
