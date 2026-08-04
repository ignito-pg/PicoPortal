#pragma once

/*
Minimal host-side WebServer mock for PicoPortal unit tests.

Records on()/onNotFound() handlers so tests can invoke them, exposes settable
request args and Host header, and captures every send()/send_P()/sendHeader()
call for inspection.

PicoPortal news its WebServer up inside a private impl struct, so the mock
publishes the most recently constructed instance via WebServer::lastInstance.
*/

#include <stddef.h>
#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

#include "Arduino.h"

enum HTTPMethod {
  HTTP_ANY,
  HTTP_GET,
  HTTP_HEAD,
  HTTP_POST,
  HTTP_PUT,
  HTTP_PATCH,
  HTTP_DELETE,
  HTTP_OPTIONS,
};

class WebServer {
public:
  using THandlerFunction = std::function<void()>;

  struct Handler {
    String uri;
    HTTPMethod method;
    THandlerFunction fn;
  };
  struct SentResponse {
    int code;
    String contentType;
    String body;      // for send_P: raw bytes (may contain NULs)
    size_t bodyLen;   // explicit length (send_P bodies are binary)
  };
  struct NameValue {
    String name;
    String value;
  };

  explicit WebServer(uint16_t port) : port(port) { lastInstance = this; }
  ~WebServer() {
    if (lastInstance == this) lastInstance = nullptr;
  }

  // ---- API used by PicoPortal ----
  void on(const String &uri, HTTPMethod method, THandlerFunction fn) { handlers.push_back({uri, method, fn}); }
  void on(const String &uri, THandlerFunction fn) { on(uri, HTTP_ANY, fn); }
  void onNotFound(THandlerFunction fn) { notFoundHandler = fn; }

  void begin() { started = true; }
  void close() { started = false; }
  void handleClient() {}

  String arg(const String &name) const {
    for (const auto &kv : testArgs) {
      if (kv.name == name) return kv.value;
    }
    return String();
  }

  String hostHeader() const { return testHostHeader; }

  void send(int code, const char *contentType, const String &body) {
    responses.push_back({code, String(contentType), body, (size_t)body.length()});
  }
  void send(int code, const char *contentType, const char *body) { send(code, contentType, String(body)); }
  void send_P(int code, const char *contentType, PGM_P content, size_t len) {
    responses.push_back({code, String(contentType), String(std::string(content, len)), len});
  }

  void sendHeader(const String &name, const String &value, bool first = false) {
    (void)first;
    sentHeaders.push_back({name, value});
  }

  // ---- test helpers ----

  // Dispatches like the real server: exact path + method match (HTTP_ANY
  // matches everything), otherwise the onNotFound handler.
  bool invoke(const char *path, HTTPMethod method) {
    for (const auto &h : handlers) {
      if (h.uri == path && (h.method == HTTP_ANY || h.method == method)) {
        h.fn();
        return true;
      }
    }
    if (notFoundHandler) {
      notFoundHandler();
      return true;
    }
    return false;
  }

  void resetRequest() {
    testArgs.clear();
    testHostHeader = String();
    responses.clear();
    sentHeaders.clear();
  }

  bool hasResponse() const { return !responses.empty(); }
  const SentResponse &lastResponse() const { return responses.back(); }

  String headerValue(const char *name) const {
    for (const auto &h : sentHeaders) {
      if (h.name == name) return h.value;
    }
    return String();
  }

  // ---- recorded state (public on purpose; this is a test mock) ----
  uint16_t port;
  bool started = false;
  std::vector<Handler> handlers;
  THandlerFunction notFoundHandler;
  std::vector<NameValue> testArgs;
  String testHostHeader;
  std::vector<SentResponse> responses;
  std::vector<NameValue> sentHeaders;

  inline static WebServer *lastInstance = nullptr;
};
