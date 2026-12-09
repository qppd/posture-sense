#ifndef TELEMETRY_SERVER_H
#define TELEMETRY_SERVER_H

#include <Arduino.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiUdp.h>

#include "../../common/network_config.h"

/**
 * Latest state of the device, in the shape the companion app needs.
 * All string fields point at static storage and remain valid for the request.
 */
struct TelemetrySnapshot {
  uint32_t sequence;
  uint32_t uptimeMs;
  bool powered;
  bool imuConnected;
  bool calibrated;
  const char* deviceState;

  const char* postureState;
  const char* postureLabel;
  const char* postureDetail;
  uint8_t severity;

  float pitch;
  float roll;
  float deviationPitch;
  float deviationRoll;
  float deviation;
  uint32_t badDurationMs;
  bool inCooldown;
  uint32_t alerts;

  float batteryVolts;
  uint8_t batteryPercent;
  const char* batteryStatus;
  bool batteryLow;
  bool batteryCritical;
  bool hapticsEnabled;

  float baselinePitch;
  float baselineRoll;
  uint32_t imuErrors;
};

/** Actions the HTTP layer may trigger in the application. */
struct NetworkActions {
  TelemetrySnapshot (*snapshot)();
  bool (*calibrate)(char* message, size_t messageLen);
  bool (*eraseCalibration)(char* message, size_t messageLen);
  void (*testHaptics)();
};

/**
 * Wi-Fi station + HTTP API + UDP discovery beacon.
 *
 * The phone and the ESP32 join the same router; no internet connection is
 * used. The device publishes JSON on /api/reading and announces itself on UDP
 * port WIFI_DISCOVERY_PORT so the app can find it without typing an IP.
 */
class TelemetryServer {
 public:
  bool begin(const char* ssid, const char* password, const char* hostname,
             const NetworkActions& actions);
  void update(uint32_t nowMs);

  bool enabled() const { return _enabled; }
  bool connected() const { return WiFi.status() == WL_CONNECTED; }
  const char* ip() const { return _ip.c_str(); }
  int32_t rssi() const { return _rssi; }

 private:
  void startServices();
  void handleRoot();
  void handleHealth();
  void handleReading();
  void handleCalibrate();
  void handleEraseCalibration();
  void handleHapticsTest();
  void handleOptions();
  void sendJson(int code, const char* body);
  void sendBeacon();
  TelemetrySnapshot snapshot();

  WebServer _server{WIFI_HTTP_PORT};
  WiFiUDP _udp;
  NetworkActions _actions{};
  bool _enabled = false;
  bool _servicesStarted = false;
  bool _mdnsStarted = false;
  char _hostname[32] = {0};
  String _ip;
  int32_t _rssi = -127;
  uint32_t _lastRetryMs = 0;
  uint32_t _lastBeaconMs = 0;
};

#endif  // TELEMETRY_SERVER_H
