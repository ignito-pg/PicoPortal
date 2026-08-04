/*
Host-side unit tests for PicoPortal (g++, no Arduino toolchain).

Build/run: ./run_tests.sh (compiles against the mock headers in mocks/).

The real implementation is included directly so the anonymous-namespace
helpers (htmlEscape, renderField, hostMatchesPortal, ...) are reachable from
this translation unit.
*/

#include "PicoPortal.cpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Tiny assert harness
// ---------------------------------------------------------------------------

static int g_checks = 0;
static int g_failures = 0;
static int g_tests = 0;

#define CHECK(cond)                                                       \
  do {                                                                    \
    g_checks++;                                                           \
    if (!(cond)) {                                                        \
      g_failures++;                                                       \
      std::printf("FAIL %s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond);  \
    }                                                                     \
  } while (0)

#define CHECK_STREQ(a, b)                                                              \
  do {                                                                                 \
    g_checks++;                                                                        \
    String _va = (a);                                                                  \
    String _vb = (b);                                                                  \
    if (_va != _vb) {                                                                  \
      g_failures++;                                                                    \
      std::printf("FAIL %s:%d: CHECK_STREQ(%s, %s)\n      got:      \"%s\"\n      expected: \"%s\"\n", \
                  __FILE__, __LINE__, #a, #b, _va.c_str(), _vb.c_str());               \
    }                                                                                  \
  } while (0)

static void beginTest(const char *name) {
  g_tests++;
  std::printf("--- %s\n", name);
}

static bool contains(const String &haystack, const char *needle) {
  return haystack.stdstr().find(needle) != std::string::npos;
}

// ---------------------------------------------------------------------------
// Shared helpers
// ---------------------------------------------------------------------------

static void resetWorld() {
  WiFi.reset();
  g_fakeMillis = 0;
  rp2040.nextRand = 0x11111111u;
}

static String extractCsrf(const String &body) {
  const char *marker = "name=\"csrf\" value=\"";
  std::string s = body.stdstr();
  std::string::size_type p = s.find(marker);
  if (p == std::string::npos) return String();
  p += std::strlen(marker);
  std::string::size_type q = s.find('"', p);
  if (q == std::string::npos) return String();
  return String(s.substr(p, q - p));
}

static PortalField makeField(const char *key, const char *label, PortalFieldType type = PortalFieldType::Text,
                             bool required = false) {
  PortalField f;
  f.key = key;
  f.label = label;
  f.type = type;
  f.required = required;
  return f;
}

// Fixture: a portal begun with startAp=false, "/" fetched, CSRF token
// extracted, ready for crafted POSTs to /save.
struct SaveFixture {
  PicoPortal portal;
  PicoPortalConfig cfg;
  bool saveCalled = false;
  bool saveResult = true;  // what onSave returns
  std::vector<std::pair<std::string, std::string>> savedEntries;
  WebServer *sv = nullptr;
  String csrf;
  bool beginOk = false;

  explicit SaveFixture(std::vector<PortalField> fields = {}, bool includeWifiFields = true) {
    resetWorld();
    cfg.includeWifiFields = includeWifiFields;
    cfg.scanBeforeAp = false;
    for (const auto &f : fields) portal.addField(f);
    portal.onSave([this](const PicoPortal::Submission &s) {
      saveCalled = true;
      savedEntries.clear();
      for (const auto &kv : s.entries()) {
        savedEntries.push_back({kv.first.c_str(), kv.second.c_str()});
      }
      return saveResult;
    });
    beginOk = portal.begin(cfg, false);
    sv = WebServer::lastInstance;
    if (beginOk && sv) {
      sv->invoke("/", HTTP_GET);
      csrf = extractCsrf(sv->lastResponse().body);
      sv->resetRequest();
    }
  }

  // POSTs /save with the given args (csrf included unless csrfOverride is
  // given; pass "" to omit the token entirely).
  const WebServer::SentResponse &postSave(std::vector<std::pair<const char *, const char *>> args,
                                          const char *csrfOverride = nullptr) {
    sv->resetRequest();
    String token = csrfOverride ? String(csrfOverride) : csrf;
    if (token.length() > 0) sv->testArgs.push_back({String("csrf"), token});
    for (const auto &a : args) sv->testArgs.push_back({String(a.first), String(a.second)});
    sv->invoke("/save", HTTP_POST);
    return sv->lastResponse();
  }

  std::string savedValue(const char *key) const {
    for (const auto &kv : savedEntries) {
      if (kv.first == key) return kv.second;
    }
    return "<absent>";
  }
};

// ---------------------------------------------------------------------------
// 1. htmlEscape
// ---------------------------------------------------------------------------

static void test_htmlEscape() {
  beginTest("htmlEscape");
  CHECK_STREQ(htmlEscape(String("a&b<c>d\"e'f")), "a&amp;b&lt;c&gt;d&quot;e&#39;f");
  CHECK_STREQ(htmlEscape(String("&&")), "&amp;&amp;");
  CHECK_STREQ(htmlEscape(String("plain text 123 ,.:!")), "plain text 123 ,.:!");
  CHECK_STREQ(htmlEscape(String("")), "");
}

// ---------------------------------------------------------------------------
// 2. wifiQr
// ---------------------------------------------------------------------------

static void test_wifiQr() {
  beginTest("wifiQr");

  // Plain WPA form.
  CHECK_STREQ(PicoPortal::wifiQr("MyNet", "secret123"), "WIFI:T:WPA;S:MyNet;P:secret123;;");

  // Empty password -> nopass form, no P: segment.
  CHECK_STREQ(PicoPortal::wifiQr("OpenNet", ""), "WIFI:T:nopass;S:OpenNet;;");

  // All five special chars escaped in the SSID: \ ; , " :
  CHECK_STREQ(PicoPortal::wifiQr("a\\b;c,d\"e:f", "password"),
              "WIFI:T:WPA;S:a\\\\b\\;c\\,d\\\"e\\:f;P:password;;");

  // ...and in the password.
  CHECK_STREQ(PicoPortal::wifiQr("Net", "p\\a;s,s\"w:d"),
              "WIFI:T:WPA;S:Net;P:p\\\\a\\;s\\,s\\\"w\\:d;;");

  // nopass form still escapes the SSID.
  CHECK_STREQ(PicoPortal::wifiQr("semi;colon", ""), "WIFI:T:nopass;S:semi\\;colon;;");
}

// ---------------------------------------------------------------------------
// 3. Field-key validation via begin()
// ---------------------------------------------------------------------------

static bool beginWithFields(std::vector<PortalField> fields, bool includeWifiFields, bool *serverStarted = nullptr) {
  resetWorld();
  PicoPortal portal;
  for (const auto &f : fields) portal.addField(f);
  PicoPortalConfig cfg;
  cfg.includeWifiFields = includeWifiFields;
  cfg.scanBeforeAp = false;
  bool ok = portal.begin(cfg, false);
  if (serverStarted) {
    *serverStarted = ok && WebServer::lastInstance && WebServer::lastInstance->started;
  }
  portal.end();
  return ok;
}

static void test_fieldKeyValidation() {
  beginTest("field-key validation via begin()");

  // Empty key rejected.
  CHECK(!beginWithFields({makeField("", "Empty")}, true));

  // Duplicate keys rejected.
  CHECK(!beginWithFields({makeField("dup", "One"), makeField("dup", "Two")}, true));

  // "csrf" is reserved even with includeWifiFields = false.
  CHECK(!beginWithFields({makeField("csrf", "Sneaky")}, true));
  CHECK(!beginWithFields({makeField("csrf", "Sneaky")}, false));

  // WiFi names reserved only when includeWifiFields is true.
  CHECK(!beginWithFields({makeField("ssid", "S")}, true));
  CHECK(!beginWithFields({makeField("pass", "P")}, true));
  CHECK(!beginWithFields({makeField("ssid_select", "S")}, true));
  CHECK(!beginWithFields({makeField("ssid_manual", "S")}, true));

  // A field named "ssid" IS allowed when includeWifiFields = false.
  CHECK(beginWithFields({makeField("ssid", "S")}, false));

  // Valid keys succeed and the mock server is started.
  bool started = false;
  CHECK(beginWithFields({makeField("lat", "Latitude"), makeField("lon", "Longitude")}, true, &started));
  CHECK(started);
}

// ---------------------------------------------------------------------------
// 4. AP configuration and network scan
// ---------------------------------------------------------------------------

static void test_apConfiguration() {
  beginTest("AP configuration validation and cleanup");

  auto beginWithConfig = [](const PicoPortalConfig &cfg, String *lastStatus = nullptr) {
    resetWorld();
    PicoPortal portal;
    portal.onStatus([lastStatus](const char *message) {
      if (lastStatus) *lastStatus = message;
    });
    bool result = portal.begin(cfg, true);
    portal.end();
    return result;
  };

  PicoPortalConfig cfg;
  cfg.scanBeforeAp = false;

  String status;
  cfg.apSsid = "";
  CHECK(!beginWithConfig(cfg, &status));
  CHECK(contains(status, "SSID must be 1-32 bytes"));

  cfg.apSsid = "PicoPortal";
  cfg.apPassword = "short";
  CHECK(!beginWithConfig(cfg, &status));
  CHECK(contains(status, "password must be empty or 8-63 characters"));

  cfg.apPassword = "password";
  resetWorld();
  WiFi.softAPConfigResult = false;
  PicoPortal portal;
  CHECK(!portal.begin(cfg, true));
  CHECK(WiFi.lastMode == WIFI_OFF);

  resetWorld();
  WiFi.softAPResult = false;
  CHECK(!portal.begin(cfg, true));
  CHECK(WiFi.lastMode == WIFI_OFF);

  cfg.apPassword = "12345678";
  CHECK(beginWithConfig(cfg));
}

static void test_networkScan() {
  beginTest("network scan ordering, deduplication, and escaping");

  resetWorld();
  WiFi.scanResults = {{"Weak", -80}, {"<Home&>", -60}, {"Weak", -40}, {"", -20}};

  PicoPortal portal;
  PicoPortalConfig cfg;
  CHECK(portal.begin(cfg, true));
  CHECK(portal.networks().size() == 2);
  CHECK_STREQ(portal.networks()[0], "Weak");
  CHECK_STREQ(portal.networks()[1], "<Home&>");

  WebServer *sv = WebServer::lastInstance;
  sv->invoke("/", HTTP_GET);
  CHECK(contains(sv->lastResponse().body, "&lt;Home&amp;&gt;"));
  CHECK(!contains(sv->lastResponse().body, "<Home&>"));
  portal.end();
}

// ---------------------------------------------------------------------------
// 5. Save handling
// ---------------------------------------------------------------------------

static void test_csrf() {
  beginTest("save: CSRF token enforcement");

  SaveFixture fix;
  CHECK(fix.beginOk);
  CHECK(fix.csrf.length() == 16);  // "%08lx%08lx" of two hwrand32() values

  // Wrong token -> 403, onSave not called.
  const auto &r1 = fix.postSave({{"ssid_manual", "HomeNet"}, {"pass", "password1"}}, "deadbeefdeadbeef");
  CHECK(r1.code == 403);
  CHECK(!fix.saveCalled);

  // Missing token -> 403, onSave not called.
  const auto &r2 = fix.postSave({{"ssid_manual", "HomeNet"}, {"pass", "password1"}}, "");
  CHECK(r2.code == 403);
  CHECK(!fix.saveCalled);

  // Correct token (extracted from the rendered form) -> accepted.
  const auto &r3 = fix.postSave({{"ssid_manual", "HomeNet"}, {"pass", "password1"}});
  CHECK(r3.code == 200);
  CHECK(fix.saveCalled);
  CHECK(contains(r3.body, "Setup complete"));
}

static void test_toggleNormalization() {
  beginTest("save: Toggle normalization");

  // Absent -> "0".
  {
    SaveFixture fix({makeField("tgl", "Enable Thing", PortalFieldType::Toggle)});
    fix.postSave({{"ssid_manual", "Net"}, {"pass", ""}});
    CHECK(fix.saveCalled);
    CHECK(fix.savedValue("tgl") == "0");
  }
  // Non-"1" value -> "0".
  {
    SaveFixture fix({makeField("tgl", "Enable Thing", PortalFieldType::Toggle)});
    fix.postSave({{"ssid_manual", "Net"}, {"pass", ""}, {"tgl", "yes"}});
    CHECK(fix.saveCalled);
    CHECK(fix.savedValue("tgl") == "0");
  }
  // "1" -> "1".
  {
    SaveFixture fix({makeField("tgl", "Enable Thing", PortalFieldType::Toggle)});
    fix.postSave({{"ssid_manual", "Net"}, {"pass", ""}, {"tgl", "1"}});
    CHECK(fix.saveCalled);
    CHECK(fix.savedValue("tgl") == "1");
  }
}

static void test_requiredField() {
  beginTest("save: required-field validation");

  SaveFixture fix({makeField("name", "Device Name", PortalFieldType::Text, /*required=*/true)});
  const auto &r = fix.postSave({{"ssid_manual", "Net"}, {"pass", ""}, {"name", ""}});
  CHECK(r.code == 200);  // form re-rendered, not accepted
  CHECK(!fix.saveCalled);
  // Error banner names the specific field label (HTML-escaped quotes).
  CHECK(contains(r.body, "Please fill in &quot;Device Name&quot;."));
  CHECK(contains(r.body, "role=\"alert\""));

  // Rejected forms must not echo submitted passwords.
  SaveFixture secretFix({makeField("name", "Device Name", PortalFieldType::Text, /*required=*/true)});
  const auto &secretResponse =
      secretFix.postSave({{"ssid_manual", "Net"}, {"pass", "topsecret"}, {"name", ""}});
  CHECK(!contains(secretResponse.body, "topsecret"));
}

static void test_wifiLimits() {
  beginTest("save: SSID/password length limits");

  std::string ssid33(33, 'a');
  std::string pass64(64, 'p');

  // SSID > 32 chars rejected.
  {
    SaveFixture fix;
    const auto &r = fix.postSave({{"ssid_manual", ssid33.c_str()}, {"pass", "password1"}});
    CHECK(r.code == 200);
    CHECK(!fix.saveCalled);
    CHECK(contains(r.body, "cannot be longer than 32 bytes"));
  }
  // Password > 63 chars rejected.
  {
    SaveFixture fix;
    const auto &r = fix.postSave({{"ssid_manual", "Net"}, {"pass", pass64.c_str()}});
    CHECK(r.code == 200);
    CHECK(!fix.saveCalled);
    CHECK(contains(r.body, "cannot be longer than 63 characters"));
  }
  // Password 1-7 chars rejected.
  {
    SaveFixture fix;
    const auto &r = fix.postSave({{"ssid_manual", "Net"}, {"pass", "short"}});
    CHECK(r.code == 200);
    CHECK(!fix.saveCalled);
    CHECK(contains(r.body, "at least 8 characters"));
  }
  // Blank password accepted (open network).
  {
    SaveFixture fix;
    const auto &r = fix.postSave({{"ssid_manual", "Net"}, {"pass", ""}});
    CHECK(r.code == 200);
    CHECK(fix.saveCalled);
    CHECK(fix.savedValue("pass") == "");
    CHECK(contains(r.body, "Setup complete"));
  }
  // Exactly 32-char SSID and 63-char password accepted.
  {
    SaveFixture fix;
    std::string ssid32(32, 'a');
    std::string pass63(63, 'p');
    const auto &r = fix.postSave({{"ssid_manual", ssid32.c_str()}, {"pass", pass63.c_str()}});
    CHECK(r.code == 200);
    CHECK(fix.saveCalled);
  }
}

static void test_oversizedCustomField() {
  beginTest("save: oversized custom field value");

  SaveFixture fix({makeField("notes", "Extra Notes")});
  std::string big(513, 'x');
  const auto &r = fix.postSave({{"ssid_manual", "Net"}, {"pass", ""}, {"notes", big.c_str()}});
  CHECK(r.code == 200);
  CHECK(!fix.saveCalled);
  CHECK(contains(r.body, "&quot;Extra Notes&quot; is too long (512 characters maximum)."));
}

static void test_validSubmissionAndEscapedBanner() {
  beginTest("save: valid submission keys + escaped error banner");

  // Valid submission delivers all expected keys.
  {
    SaveFixture fix({makeField("lat", "Latitude"), makeField("tgl", "Toggle", PortalFieldType::Toggle)});
    const auto &r = fix.postSave(
        {{"ssid_manual", "HomeNet"}, {"pass", "hunter22"}, {"lat", "51.5"}, {"tgl", "1"}});
    CHECK(r.code == 200);
    CHECK(fix.saveCalled);
    CHECK(fix.savedValue("ssid") == "HomeNet");
    CHECK(fix.savedValue("pass") == "hunter22");
    CHECK(fix.savedValue("lat") == "51.5");
    CHECK(fix.savedValue("tgl") == "1");
    CHECK(fix.savedEntries.size() == 4);
  }

  // The dropdown wins over stale manual text when a real network is chosen.
  {
    SaveFixture fix;
    fix.postSave({{"ssid_select", "PickedNet"}, {"ssid_manual", "StaleTyped"}, {"pass", ""}});
    CHECK(fix.saveCalled);
    CHECK(fix.savedValue("ssid") == "PickedNet");
  }

  // A rejected save whose error embeds a label with HTML metacharacters is
  // escaped in the re-rendered form (no raw markup leaks into the banner).
  {
    SaveFixture fix({makeField("evil", "<b>Name & Co</b>", PortalFieldType::Text, /*required=*/true)});
    const auto &r = fix.postSave({{"ssid_manual", "Net"}, {"pass", ""}, {"evil", ""}});
    CHECK(r.code == 200);
    CHECK(!fix.saveCalled);
    CHECK(contains(r.body, "Please fill in &quot;&lt;b&gt;Name &amp; Co&lt;/b&gt;&quot;."));
    CHECK(!contains(r.body, "<b>Name & Co</b>"));
  }
}

// ---------------------------------------------------------------------------
// 6. Timeout wraparound in run()
// ---------------------------------------------------------------------------

static void test_timeoutWraparound() {
  beginTest("run(): timeout across millis() wraparound");

  resetWorld();
  PicoPortal portal;
  PicoPortalConfig cfg;
  cfg.scanBeforeAp = false;
  cfg.timeoutMs = 200;

  // Start 50 ms before the uint32 clock wraps; the timeout window straddles
  // the wraparound point.
  g_fakeMillis = UINT32_MAX - 50;
  uint32_t before = g_fakeMillis;

  bool result = portal.run(cfg);  // no submission ever arrives; delay() ticks the clock

  CHECK(!result);  // timed out, did not hang and did not "succeed"
  uint32_t elapsed = g_fakeMillis - before;  // wraparound-safe by the same arithmetic
  CHECK(elapsed >= 200);   // ran the full window (an early false timeout would be ~0)
  CHECK(elapsed < 1000);   // ...but did not run away past it
  CHECK(g_fakeMillis < before);  // the clock really did wrap during the run
}

// ---------------------------------------------------------------------------
// 7. STA-mode 404 vs captive redirect
// ---------------------------------------------------------------------------

static void test_staMode404() {
  beginTest("STA mode (startAp=false): probes and unknown paths get 404");

  resetWorld();
  PicoPortal portal;
  PicoPortalConfig cfg;
  cfg.scanBeforeAp = false;
  CHECK(portal.begin(cfg, false));
  WebServer *sv = WebServer::lastInstance;
  CHECK(sv != nullptr);

  // OS probe path -> plain 404, no redirect.
  sv->resetRequest();
  sv->testHostHeader = "connectivitycheck.gstatic.com";
  sv->invoke("/generate_204", HTTP_GET);
  CHECK(sv->lastResponse().code == 404);
  CHECK_STREQ(sv->lastResponse().body, "Not found");
  CHECK(sv->headerValue("Location") == "");

  // Unknown path -> onNotFound -> plain 404.
  sv->resetRequest();
  sv->invoke("/no/such/path", HTTP_GET);
  CHECK(sv->lastResponse().code == 404);
  CHECK_STREQ(sv->lastResponse().body, "Not found");

  portal.end();
}

static void test_apCaptiveRedirect() {
  beginTest("AP mode: foreign Host header gets 302 to the portal");

  resetWorld();
  PicoPortal portal;
  PicoPortalConfig cfg;
  cfg.scanBeforeAp = false;
  CHECK(portal.begin(cfg, true));  // mocks: softAP + DNS succeed
  WebServer *sv = WebServer::lastInstance;
  CHECK(sv != nullptr);
  CHECK(WiFi.apActive);

  // Probe with a non-portal Host -> 302 redirect to the AP IP.
  sv->resetRequest();
  sv->testHostHeader = "connectivitycheck.gstatic.com";
  sv->invoke("/generate_204", HTTP_GET);
  CHECK(sv->lastResponse().code == 302);
  CHECK_STREQ(sv->headerValue("Location"), "http://192.168.4.1/");

  // Unknown path with a non-portal Host -> same redirect via onNotFound.
  sv->resetRequest();
  sv->testHostHeader = "example.com";
  sv->invoke("/no/such/path", HTTP_GET);
  CHECK(sv->lastResponse().code == 302);
  CHECK_STREQ(sv->headerValue("Location"), "http://192.168.4.1/");

  // Host matching the AP IP (with a port suffix) -> the form, not a redirect.
  sv->resetRequest();
  sv->testHostHeader = "192.168.4.1:80";
  sv->invoke("/generate_204", HTTP_GET);
  CHECK(sv->lastResponse().code == 200);
  CHECK(contains(sv->lastResponse().body, "<form method=\"POST\" action=\"/save\">"));

  portal.end();
  CHECK(!WiFi.apActive);  // end() tore the AP down
}

// ---------------------------------------------------------------------------

int main() {
  test_htmlEscape();
  test_wifiQr();
  test_fieldKeyValidation();
  test_apConfiguration();
  test_networkScan();
  test_csrf();
  test_toggleNormalization();
  test_requiredField();
  test_wifiLimits();
  test_oversizedCustomField();
  test_validSubmissionAndEscapedBanner();
  test_timeoutWraparound();
  test_staMode404();
  test_apCaptiveRedirect();

  std::printf("\n%d test(s), %d check(s), %d failure(s)\n", g_tests, g_checks, g_failures);
  if (g_failures > 0) {
    std::printf("RESULT: FAIL\n");
    return 1;
  }
  std::printf("RESULT: PASS\n");
  return 0;
}
