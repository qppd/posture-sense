# Posture Sense app

Flutter companion app for the Posture Sense ESP32 wearable. It talks to the
device over the local Wi-Fi network only — no cloud service and no internet
connection are required.

## What the app does

- Finds the device with a UDP beacon on port `4210` or connects to a manually
  entered IP address.
- Shows live pitch, roll, forward/side deviation, battery, Wi-Fi signal and
  posture state.
- Classifies every reading into a stable label (`upright`, `leaning_forward`,
  `slouching_forward`, `sensor_fault`, `uncalibrated`, `powered_off`, …).
- Captures the neutral posture from live sensor readings and stores it on the
  device.
- Erases the stored baseline and fires a test vibration.
- Keeps a short in-memory history and a deviation sparkline for the session.

## Requirements

| Tool | Version used for validation |
|---|---|
| Flutter | 3.50.2 (stable) |
| Dart | 3.14.2 |
| Android SDK | 36 |
| Target phone | Android 7+ or iOS 13+ |

The phone and the ESP32 must be on the **same router/SSID**. Guest networks
that enable AP/client isolation will block discovery and HTTP even when both
devices show as connected.

## 1. Configure the firmware

The ESP32 needs the router credentials. Copy the example header and fill it in:

```bash
cp src/esp/common/network_secrets.example.h src/esp/common/network_secrets.h
```

```cpp
#define WIFI_SSID       "YOUR_ROUTER_SSID"
#define WIFI_PASSWORD   "YOUR_ROUTER_PASSWORD"
```

`network_secrets.h` is ignored by Git. Alternatively pass
`-DWIFI_SSID=...` / `-DWIFI_PASSWORD=...` to the build. Flash the production
firmware; the serial monitor prints the assigned IP and the API URL. Send `w`
over serial to print the network status again.

## 2. Run the app

```bash
cd app
flutter pub get
flutter run
```

Build an Android APK:

```bash
flutter build apk --debug
# or: flutter build apk --release
```

The app is intentionally dependency-light: `dart:io` handles HTTP and UDP, and
`shared_preferences` only remembers the last device address. Material UI comes
from the `material_ui` package used by the current Flutter template.

## 3. Connect

1. Open the **Connect** tab.
2. Tap **Scan for device**. The app listens for the ESP32 beacon for 6 seconds.
3. Select the found device, then tap **Save and connect**.
4. If discovery is blocked, enter the IP printed by the device manually.

The default HTTP port is `80`.

## Device API

| Method | Path | Purpose |
|---|---|---|
| `GET` | `/api/health` | Device identity, IP, RSSI, uptime |
| `GET` | `/api/reading` | Live reading and classification |
| `POST` | `/api/calibrate` | Capture and persist the neutral posture |
| `POST` | `/api/calibration/erase` | Delete the stored baseline |
| `POST` | `/api/haptics/test` | Fire one vibration pattern |

`GET /api/reading` returns JSON such as:

```json
{
  "ok": true,
  "sequence": 42,
  "deviceState": "RUNNING",
  "calibrated": true,
  "pitch": 5.5,
  "roll": -2.25,
  "deviation": 1.58,
  "posture": {
    "state": "GOOD",
    "label": "upright",
    "severity": 0,
    "detail": "Within the calibrated neutral zone."
  },
  "battery": { "volts": 3.92, "percent": 78, "status": "OK" },
  "network": { "ip": "192.168.1.42", "rssi": -51 }
}
```

Calibration blocks for roughly 4.5 seconds (3-second settle + 120 samples at
10 ms), so the app uses a 30-second HTTP timeout.

## Project layout

```
app/
├── lib/
│   ├── main.dart                     app shell and theme
│   └── src/
│       ├── models/posture_reading.dart
│       ├── services/posture_api.dart
│       ├── services/device_discovery.dart
│       ├── state/app_state.dart
│       ├── state/app_scope.dart
│       ├── screens/home_screen.dart
│       ├── screens/dashboard_page.dart
│       ├── screens/calibration_page.dart
│       ├── screens/settings_page.dart
│       └── widgets/app_widgets.dart
└── test/posture_reading_test.dart
```

## Validation status

| Check | Result |
|---|---|
| `flutter analyze` | No issues |
| `flutter test` | 4 tests passed |
| Android debug APK | Built successfully: `app/build/app/outputs/flutter-apk/app-debug.apk`, 163,185,250 bytes (debug, all ABIs) |
| Physical phone + ESP32 | **Not performed** — no hardware available |

A successful build does not prove that discovery works on a particular router.
Verify on the real phone and network, especially on guest Wi-Fi or networks
with client isolation.

## Troubleshooting

| Symptom | Fix |
|---|---|
| Nothing found while scanning | Both devices must be on the same SSID; disable AP/client isolation; check the ESP32 serial log for the IP. |
| `Cannot reach ...` | Wrong IP, device still booting, or the phone switched to mobile data. |
| HTTP blocked on Android | The manifest enables cleartext HTTP; a release build must keep `android:usesCleartextTraffic="true"`. |
| Calibration times out | Keep the phone near the router; the firmware blocks its loop for ~4.5 s during capture. |
| `uncalibrated` classification | Run **Calibrate** while wearing the device in the reference posture. |
