#pragma once
// telemetry_server.cpp - included by the application sketch translation unit.

#include "telemetry_server.h"

#include <stdio.h>
#include <string.h>

#include "../../common/config.h"

namespace {

const char* safe(const char* text) { return text != nullptr ? text : ""; }

void jsonEscape(const char* input, char* output, size_t outputLen) {
  if (output == nullptr || outputLen == 0) return;
  size_t out = 0;
  for (const char* p = input; p != nullptr && *p != '\0' && out + 1 < outputLen; p++) {
    const unsigned char c = (unsigned char)*p;
    if (c == '"' || c == '\\') {
      if (out + 2 >= outputLen) break;
      output[out++] = '\\';
      output[out++] = (char)c;
    } else if (c < 0x20) {
      output[out++] = ' ';
    } else {
      output[out++] = (char)c;
    }
  }
  output[out] = '\0';
}

const char kIndexHtml[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang="en">
<head><meta charset="utf-8"><title>Posture Sense</title></head>
<body style="font-family:system-ui,sans-serif;max-width:42rem;margin:2rem auto;padding:0 1rem">
<h1>Posture Sense</h1>
<p>The device API is running. The Flutter app uses these endpoints:</p>
<ul>
  <li><a href="/api/health">/api/health</a> - connection and device identity</li>
  <li><a href="/api/reading">/api/reading</a> - live posture reading + classification</li>
  <li><code>POST /api/calibrate</code> - capture the neutral posture</li>
  <li><code>POST /api/calibration/erase</code> - delete the stored baseline</li>
  <li><code>POST /api/haptics/test</code> - fire the motor once</li>
</ul>
<p>Local network only. No internet connection is used.</p>
</body>
</html>
)rawliteral";

}  // namespace

bool TelemetryServer::begin(const char* ssid, const char* password, const char* hostname,
                            const NetworkActions& actions) {
  _actions = actions;
  _enabled = false;

#if APP_ENABLE_WIFI
  if (ssid == nullptr || ssid[0] == '\0') {
    Serial.println(F("[NET] Wi-Fi disabled: no SSID configured."));
    Serial.println(F("[NET] Create common/network_secrets.h or pass -DWIFI_SSID."));
    return false;
  }
  if (hostname == nullptr || hostname[0] == '\0') hostname = WIFI_HOSTNAME;
  strncpy(_hostname, hostname, sizeof(_hostname) - 1);
  _hostname[sizeof(_hostname) - 1] = '\0';

  WiFi.mode(WIFI_STA);
  WiFi.setHostname(_hostname);
  WiFi.setSleep(false);  // keep the API responsive while the device is worn
  WiFi.begin(ssid, password);

  _enabled = true;
  _lastRetryMs = millis();
  Serial.printf("[NET] Joining Wi-Fi \"%s\"; API will start when connected.\n", ssid);
  return true;
#else
  (void)ssid;
  (void)password;
  (void)hostname;
  (void)actions;
  Serial.println(F("[NET] Wi-Fi support compiled out (APP_ENABLE_WIFI=0)."));
  return false;
#endif
}

void TelemetryServer::update(uint32_t nowMs) {
  if (!_enabled) return;

  if (WiFi.status() == WL_CONNECTED) {
    _ip = WiFi.localIP().toString();
    _rssi = WiFi.RSSI();
    if (!_servicesStarted) startServices();
    _server.handleClient();
    if (nowMs - _lastBeaconMs >= WIFI_BEACON_INTERVAL_MS) {
      _lastBeaconMs = nowMs;
      sendBeacon();
    }
    return;
  }

  // Keep trying in the background; sensing and haptics stay functional when
  // the router is unavailable.
  if (nowMs - _lastRetryMs >= WIFI_RETRY_INTERVAL_MS) {
    _lastRetryMs = nowMs;
    Serial.printf("[NET] Wi-Fi reconnect attempt (status %d).\n", (int)WiFi.status());
    WiFi.reconnect();
  }
}

void TelemetryServer::startServices() {
  _server.on("/", HTTP_GET, [this]() { handleRoot(); });
  _server.on("/api/health", HTTP_GET, [this]() { handleHealth(); });
  _server.on("/api/reading", HTTP_GET, [this]() { handleReading(); });
  _server.on("/api/calibrate", HTTP_POST, [this]() { handleCalibrate(); });
  _server.on("/api/calibration/erase", HTTP_POST, [this]() { handleEraseCalibration(); });
  _server.on("/api/haptics/test", HTTP_POST, [this]() { handleHapticsTest(); });
  _server.on("/api/health", HTTP_OPTIONS, [this]() { handleOptions(); });
  _server.on("/api/reading", HTTP_OPTIONS, [this]() { handleOptions(); });
  _server.onNotFound([this]() {
    sendJson(404, "{\"ok\":false,\"error\":\"not_found\"}");
  });
  _server.begin();

  _mdnsStarted = MDNS.begin(_hostname);
  if (_mdnsStarted) {
    MDNS.addService("http", "tcp", WIFI_HTTP_PORT);
  }
  _udp.begin(WIFI_DISCOVERY_PORT);

  _servicesStarted = true;
  Serial.printf("[NET] API ready: http://%s/ (http://%s.local/)\n",
                _ip.c_str(), _hostname);
  Serial.printf("[NET] Discovery beacon on UDP %u every %u ms.\n",
                (unsigned)WIFI_DISCOVERY_PORT, (unsigned)WIFI_BEACON_INTERVAL_MS);
}

void TelemetryServer::handleRoot() {
  _server.sendHeader("Cache-Control", "no-store");
  _server.send_P(200, "text/html", kIndexHtml);
}

TelemetrySnapshot TelemetryServer::snapshot() {
  TelemetrySnapshot value{};
  if (_actions.snapshot != nullptr) value = _actions.snapshot();
  return value;
}

void TelemetryServer::handleHealth() {
  const TelemetrySnapshot state = snapshot();
  char body[448];
  snprintf(body, sizeof(body),
           "{\"ok\":true,\"device\":\"%s\",\"version\":\"%s\","
           "\"hostname\":\"%s\",\"ip\":\"%s\",\"rssi\":%ld,"
           "\"uptimeMs\":%lu,\"calibrated\":%s,\"port\":%u}",
           FW_PROJECT_NAME, FW_VERSION, _hostname, _ip.c_str(), (long)_rssi,
           (unsigned long)state.uptimeMs, state.calibrated ? "true" : "false",
           (unsigned)WIFI_HTTP_PORT);
  sendJson(200, body);
}

void TelemetryServer::handleReading() {
  const TelemetrySnapshot state = snapshot();
  char detail[160];
  jsonEscape(safe(state.postureDetail), detail, sizeof(detail));

  char body[1280];
  snprintf(body, sizeof(body),
           "{\"ok\":true,\"sequence\":%lu,\"uptimeMs\":%lu,"
           "\"powered\":%s,\"deviceState\":\"%s\","
           "\"imu\":{\"connected\":%s,\"errors\":%lu},"
           "\"calibrated\":%s,"
           "\"pitch\":%.2f,\"roll\":%.2f,"
           "\"deviationPitch\":%.2f,\"deviationRoll\":%.2f,\"deviation\":%.2f,"
           "\"posture\":{\"state\":\"%s\",\"label\":\"%s\",\"severity\":%u,"
           "\"detail\":\"%s\"},"
           "\"timing\":{\"badDurationMs\":%lu,\"inCooldown\":%s,\"alerts\":%lu},"
           "\"battery\":{\"volts\":%.2f,\"percent\":%u,\"status\":\"%s\","
           "\"low\":%s,\"critical\":%s,\"hapticsEnabled\":%s},"
           "\"baseline\":{\"valid\":%s,\"pitch\":%.2f,\"roll\":%.2f},"
           "\"network\":{\"ip\":\"%s\",\"rssi\":%ld,\"hostname\":\"%s\"}}",
           (unsigned long)state.sequence, (unsigned long)state.uptimeMs,
           state.powered ? "true" : "false", safe(state.deviceState),
           state.imuConnected ? "true" : "false", (unsigned long)state.imuErrors,
           state.calibrated ? "true" : "false",
           state.pitch, state.roll, state.deviationPitch, state.deviationRoll,
           state.deviation,
           safe(state.postureState), safe(state.postureLabel), (unsigned)state.severity,
           detail,
           (unsigned long)state.badDurationMs, state.inCooldown ? "true" : "false",
           (unsigned long)state.alerts,
           state.batteryVolts, (unsigned)state.batteryPercent, safe(state.batteryStatus),
           state.batteryLow ? "true" : "false",
           state.batteryCritical ? "true" : "false",
           state.hapticsEnabled ? "true" : "false",
           state.calibrated ? "true" : "false", state.baselinePitch, state.baselineRoll,
           _ip.c_str(), (long)_rssi, _hostname);
  sendJson(200, body);
}

void TelemetryServer::handleCalibrate() {
  char message[128] = {0};
  const bool ok = _actions.calibrate != nullptr &&
                  _actions.calibrate(message, sizeof(message));
  char escaped[192];
  jsonEscape(message[0] != '\0' ? message : (ok ? "Calibrated." : "Calibration failed."),
             escaped, sizeof(escaped));

  char body[256];
  snprintf(body, sizeof(body), "{\"ok\":%s,\"message\":\"%s\"}",
           ok ? "true" : "false", escaped);
  sendJson(ok ? 200 : 409, body);
}

void TelemetryServer::handleEraseCalibration() {
  char message[128] = {0};
  const bool ok = _actions.eraseCalibration != nullptr &&
                  _actions.eraseCalibration(message, sizeof(message));
  char escaped[192];
  jsonEscape(message[0] != '\0' ? message : "Calibration erased.",
             escaped, sizeof(escaped));

  char body[256];
  snprintf(body, sizeof(body), "{\"ok\":%s,\"message\":\"%s\"}",
           ok ? "true" : "false", escaped);
  sendJson(ok ? 200 : 500, body);
}

void TelemetryServer::handleHapticsTest() {
  if (_actions.testHaptics == nullptr) {
    sendJson(503, "{\"ok\":false,\"error\":\"haptics_unavailable\"}");
    return;
  }
  _actions.testHaptics();
  sendJson(200, "{\"ok\":true,\"message\":\"Haptic test fired.\"}");
}

void TelemetryServer::handleOptions() {
  _server.sendHeader("Access-Control-Allow-Origin", "*");
  _server.sendHeader("Access-Control-Allow-Methods", "GET,POST,OPTIONS");
  _server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  _server.send(200, "text/plain", "");
}

void TelemetryServer::sendJson(int code, const char* body) {
  _server.sendHeader("Access-Control-Allow-Origin", "*");
  _server.sendHeader("Cache-Control", "no-store");
  _server.send(code, "application/json", body);
}

void TelemetryServer::sendBeacon() {
  if (WiFi.status() != WL_CONNECTED) return;
  char beacon[256];
  const int length = snprintf(beacon, sizeof(beacon),
                              "{\"device\":\"%s\",\"hostname\":\"%s\","
                              "\"ip\":\"%s\",\"port\":%u,\"api\":\"/api/reading\"}",
                              FW_PROJECT_NAME, _hostname, _ip.c_str(),
                              (unsigned)WIFI_HTTP_PORT);
  if (length <= 0) return;
  _udp.beginPacket(IPAddress(255, 255, 255, 255), WIFI_DISCOVERY_PORT);
  _udp.write(reinterpret_cast<const uint8_t*>(beacon), (size_t)length);
  _udp.endPacket();
}
