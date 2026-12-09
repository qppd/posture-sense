<h1>Posture Sense</h1>

<p>A wearable posture corrector built on an ESP32 DevKit (ESP32‑WROOM‑32). The device measures upper‑back inclination with an MPU6050, compares it with a per‑user neutral baseline, and provides a haptic reminder when the wearer remains slouched beyond a configurable threshold. A 7‑segment display can show battery voltage, and a power button provides short‑press status, long‑press logical power control and double‑long‑press calibration.</p>

<h2>Meta‑data</h2>
<table>
<tr><th>Domain</th><td>Wearable embedded firmware</td></tr>
<tr><th>Language</th><td>C++11 (Arduino)</td></tr>
<tr><th>Platform</th><td>ESP32 DevKit (ESP32‑WROOM‑32)</td></tr>
<tr><th>Framework</th><td>Arduino for ESP32</td></tr>
<tr><th>Build tool</th><td>arduino‑cli 1.6+</td></tr>
<tr><th>Core</th><td>esp32:esp32 3.0.5</td></tr>
<tr><th>Dependencies</th><td>ESP32 core (Wire, SPI, Preferences, WiFi, WebServer, ESPmDNS, WiFiUdp, esp_system); Flutter app uses shared_preferences and material_ui</td></tr>
<tr><th>Tests</th><td>Seven hardware‑in‑the‑loop bench sketches plus compile checks</td></tr>
<tr><th>Persistence</th><td>ESP32 NVS via Preferences, namespace "posture"</td></tr>
<tr><th>License</th><td>No license file is included; a license must be added before distribution</td></tr>
</table>

<h2>About</h2>
<p>This project provides the firmware and companion Flutter application for a low‑cost, battery‑operated posture‑monitoring device intended for personal use. The firmware is organized into modular components that can be tested individually and integrated for full‑system validation.</p>

<h2>Project status</h2>
<ul>
<li>Firmware source – implemented</li>
<li>Compile validation – see <code>TESTING.md</code>; all sketches compile successfully</li>
<li>Physical hardware validation – not performed (requires board, sensor, motor, battery)</li>
<li>License – not specified (add a license before distribution)</li>
</ul>

<h2>Features</h2>
<ul>
<li>Register‑level MPU6050 driver (no third‑party IMU library)</li>
<li>Per‑user neutral‑posture calibration persisted in NVS</li>
<li>Slouch detection with hysteresis, persistence timer, cooldown and dominant‑axis check</li>
<li>Non‑blocking vibration patterns driven through an N‑channel MOSFET</li>
<li>Battery monitoring via 100 kΩ/100 kΩ divider on ADC1, configurable discharge curve and low/critical warnings</li>
<li>Debounced power button: short‑press status, long‑press logical power control, double‑long‑press calibration without serial or the app</li>
<li>Optional 7‑segment TM1637 display (production default is <code>DISPLAY_NONE</code>)</li>
<li>Serial diagnostics and interactive commands at 115200 baud</li>
<li>Wi‑Fi JSON API for the Flutter companion app (live readings, classification, calibration, haptic test)</li>
<li>Local‑network discovery over UDP; no internet or cloud service required</li>
<li>Flutter app with live dashboard, classification history, calibration wizard and connection settings</li>
</ul>

<h2>Hardware summary</h2>
<table>
<tr><th>Component</th><th>Connection</th></tr>
<tr><td>ESP32 DevKit (ESP32‑WROOM‑32)</td><td>5 V into <code>VIN</code> from the LM2577 boost converter</td></tr>
<tr><td>MPU6050</td><td>3.3 V, I²C (SDA GPIO21, SCL GPIO22)</td></tr>
<tr><td>Vibration motor</td><td>low‑side N‑MOSFET, gate GPIO25, flyback diode required</td></tr>
<tr><td>Battery sense</td><td>100 kΩ/100 kΩ divider from cell + to GPIO34, 100 nF at the tap</td></tr>
<tr><td>Power button</td><td>GPIO27 to GND, internal pull‑up</td></tr>
<tr><td>Status LED</td><td>GPIO2 (on‑board LED on most DevKit boards)</td></tr>
<tr><td>7‑segment display</td><td>Optional TM1637 on GPIO18/19 (production default <code>DISPLAY_NONE</code>)</td></tr>
</table>

<h2>Repository layout</h2>
<pre><code>posture-sense/
├── app/                     Flutter companion app
├── README.md                project overview (this file)
├── ARCHITECTURE.md          module responsibilities and data flow
├── INSTALLATION.md          toolchain, build and upload procedures
├── DEVELOPMENT.md           conventions and extension notes
├── TESTING.md               bench‑test sequence and commands
├── CHANGELOG.md             notable changes
├── PROJECT_AUDIT.md         initial audit findings (removed)
├── CLEANUP_PLAN.md          cleanup execution plan (removed)
├── FILE_INVENTORY.md        this inventory
├── FINAL_CLEANUP_REPORT.md  cleanup results
└── src/esp/
    ├── README.md            hardware, wiring and firmware details
    ├── common/              shared configuration and helpers
    ├── main/                production firmware
    └── tests/               independent subsystem tests (01–07)
</code></pre>

<h2>Quick start</h2>
<ol>
<li>Prerequisites: `arduino-cli` 1.6 or newer and the `esp32` Arduino core (validated with 3.0.5). Install the core once:</li>
<pre><code>arduino-cli core install esp32:esp32
</code></pre>
<li>Compile every sketch and display variant:</li>
<pre><code>bash src/esp/tools/build_all.sh
</code></pre>
<li>Upload the production firmware (replace <code>COM5</code> with your port):</li>
<pre><code>arduino-cli upload -p COM5 --fqbn esp32:esp32:esp32 .build/posture_corrector
</code></pre>
</ol>

<h2>Companion app</h2>
<p>The app communicates with the device over the local Wi‑Fi network only – no cloud service and no internet connection are required.</p>
<ul>
<li>Configure the firmware with router credentials in <code>src/esp/common/network_secrets.h</code> (copied from the example file). The file is ignored by Git.</li>
<li>Run the app:</li>
<pre><code>cd app
flutter pub get
flutter run
</code></pre>
<li>Build an Android APK:</li>
<pre><code>flutter build apk --debug   # or --release
</code></pre>
<li>Device API (HTTP on port 80):</li>
<ul>
<li><code>GET /api/health</code> – device identity, IP, RSSI, uptime</li>
<li><code>GET /api/reading</code> – live reading and classification</li>
<li><code>POST /api/calibrate</code> – capture and persist the neutral posture</li>
<li><code>POST /api/calibration/erase</code> – delete the stored baseline</li>
<li><code>POST /api/haptics/test</code> – fire one vibration pattern</li>
</ul>
<li>Typical reading response:</li>
<pre><code>{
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
</code></pre>
</ul>

<h2>Configuration</h2>
<p>All tunables are headers under <code>src/esp/common/</code> and <code>src/esp/main/</code>:</p>
<ul>
<li><code>common/config.h</code> – serial rate, loop intervals, posture thresholds, haptics, button timing, debug flags</li>
<li><code>common/pin_config.h</code> – GPIO map and compile‑time conflict checks</li>
<li><code>common/power_config.h</code> – divider math, ADC sampling, discharge curve, battery thresholds</li>
<li><code>main/config.h</code> – display selection and application policy</li>
</ul>

<h2>Serial commands</h2>
<p>The production firmware exposes these commands at 115200 baud:</p>
<table>
<tr><th>Key</th><th>Action</th></tr>
<tr><td><code>h</code></td><td>help</td></tr>
<tr><td><code>s</code></td><td>status snapshot</td></tr>
<tr><td><code>c</code></td><td>capture neutral posture (3 s countdown; hold still)</td></tr>
<tr><td><code>g</code></td><td>gyro zero‑bias calibration</td></tr>
<tr><td><code>i</code></td><td>IMU self test</td></tr>
<tr><td><code>b</code></td><td>battery detail</td></tr>
<tr><td><code>m</code></td><td>haptic test</td></tr>
<tr><td><code>d</code></td><td>7‑segment display test</td></tr>
<tr><td><code>x</code></td><td>erase stored calibration</td></tr>
<tr><td><code>l</code></td><td>print the GPIO assignment</td></tr>
<tr><td><code>w</code></td><td>Wi‑Fi / app API status</td></tr>
</table>

<h2>Posture detection</h2>
<p>The detector compares live pitch/roll with a calibrated baseline:</p>
<pre><code>
accel → pitch/roll → deviation from baseline
      → magnitude + dominant axis
      → enter threshold (12 deg) → persistence (2.5 s)
      → alert + cooldown (8 s) → rearm below exit threshold (8 deg)
</code></pre>
<p>The baseline is per wearer and must be recaptured after refitting. A single IMU on the upper back measures its own inclination, not spinal curvature; forward head posture and lumbar slouching that do not tilt the upper back are outside the sensor’s observable range. Full limitation details are in <code>src/esp/README.md</code>.</p>

<h2>Testing</h2>
<p>Run the bench tests in order; each isolates a subsystem:</p>
<ol>
<li><code>01_esp32_basic</code> – board, serial, GPIO, task loop</li>
<li><code>02_mpu6050</code> – IMU bus, angles, bias, neutral capture</li>
<li><code>03_vibration_motor</code> – MOSFET driver, PWM, patterns</li>
<li><code>04_battery_voltage</code> – divider, ADC, gauge</li>
<li><code>05_seven_segment</code> – display type and drive</li>
<li><code>06_power_button</code> – debounce, press types, power logic</li>
<li><code>07_integrated_hardware</code> – all four subsystems together</li>
<li><code>main/posture_corrector</code> – full application, NVS baseline</li>
</ol>
<p>Each test has its own README with wiring, expected output and pass/fail criteria. Compile commands, the validation matrix and hardware limitations are in <code>TESTING.md</code>.</p>

<h2>Documentation</h2>
<ul>
<li><code>ARCHITECTURE.md</code> – modules, state machine and data flow</li>
<li><code>INSTALLATION.md</code> – toolchain, building, uploading</li>
<li><code>DEVELOPMENT.md</code> – source layout and extension rules</li>
<li><code>TESTING.md</code> – build/test commands and validation status</li>
<li><code>CHANGELOG.md</code> – notable changes</li>
<li><code>app/README.md</code> – companion app setup, API and troubleshooting</li>
<li><code>src/esp/README.md</code> – hardware, wiring and safety</li>
</ul>

<h2>Safety</h2>
<ul>
<li>Never connect a Li‑ion cell directly to a GPIO or an ADC pin.</li>
<li>Set the LM2577 output to 5.0 V before connecting the DevKit.</li>
<li>Drive the motor only through a logic‑level MOSFET with a flyback diode and a gate pull‑down.</li>
<li>Keep the ADC tap below 3.1 V at a full charge.</li>
<li>Do not use GPIO6–11 (SPI flash), GPIO1/3 (UART0) or GPIO34–39 as outputs.</li>
<li>Charge the device on a non‑flammable surface and do not leave a charging Li‑ion cell unattended.</li>
</ul>

<h2>License</h2>
<p>No license file is included. Add an explicit license before distributing the project or derived hardware/firmware.</p>