# S.T.A.L.K.E.R. (Standalone Trajectory Analysis & Localized Kinetic Embedding Radar)

An ultra-compact, high-frequency human detection radar built using an **ESP32-S3** microcontroller and an **Ai-Thinker RD-03D 24GHz mmWave radar module**. The unit functions entirely as a standalone access point, parsing raw target data blocks over UART and streaming real-time spatial positioning metrics to an embedded retro-futuristic heads-up display over WebSockets.

![S.T.A.L.K.E.R. Enclosure](radar_unit.jpg)

## Features
* **Multi-Target Ingestion**: Extracts and validates precise X/Y spatial positioning coordinates and relative velocity arrays for up to 3 distinct moving targets.
* **Embedded CRT Radar Scope**: Serves an integrated responsive HTML5 Canvas dashboard styled with geometric radar sweeps, data grids, and alpha-faded historic target tracking paths.
* **Dynamic Proximity Audio Synth**: Uses the Web Audio API to modulate a live synth threat-indicator frequency tone ($110\text{ Hz}$ to $580\text{ Hz}$) that automatically scales up in volume and pitch as targets move closer.
* **Three-Zone Visual Proximity Alerts**: Tracks dynamic alert banners (`NOTICE`, `WARNING`, `CRITICAL BREACH`) triggered by target proximity thresholds.
* **Asynchronous Networking**: Runs on `ESPAsyncWebServer` providing high-frequency WebSocket packet delivery without stalling the primary loop thread.

![HUD System in Action](hud1.jpg)

---

## Hardware Architecture & Pin Mapping

The layout runs on a custom **Lonely Binary ESP32-S3 Gold Edition** board paired with an **Ai-Thinker RD-03D** millimeter-wave sensor.

![ESP32-S3 Layout](esp32s3.png)
![RD-03D Interface](rd-030d.png)

### Connection Matrix

| ESP32-S3 Pin | RD-03D Module Pin | Hardware Function |
| :--- | :--- | :--- |
| **5V** | 5V | Sensor VCC Power Input |
| **GND** | GND | Ground Reference Link |
| **GPIO 4** (RX1) | TX | UART High-Speed Data Frame Input |
| **GPIO 5** (TX1) | RX | UART Control Parameter Configuration |
| **GPIO 7** | — | Status LED Anode Pin (via $150\,\Omega\text{--}220\,\Omega$ Resistor) |

For complete trace distribution, refer to the wiring blueprint:

![Wiring Diagram](wiring-scheme.jpg)
![Hardware Internals](radar_open.jpg)

---

## Technical Dependencies

To compile the workspace file `Radar_WebSocket_Test.ino`, verify your compiler workspace has the following library trees installed:

1. **WiFi** (Native ESP32 Library Core)
2. **ESPAsyncWebServer** (Thread-safe network controller)
3. **AsyncTCP** (Required underlying network routing framework for ESP32)

---

## Execution Guide

1. Clone or download this repository layout into your local project environment.
2. Verify your physical board wire configurations match the **Wiring Scheme**.
3. Compile and flash the sketch firmware to your **ESP32-S3**.
4. Power the hardware array. The status indicator LED will loop an initial initialization cycle.
5. Search for local Wi-Fi networks using a personal workstation or mobile terminal. Connect to the following access point credentials:
   * **SSID**: `Human_Tracking_Radar`
   * **Password**: `password123`
6. Open your web browser and navigate directly to: `http://192.168.4.1`
7. Click **`[UNMUTE HUD AUDIO]`** on the terminal UI to enable the dynamic radar proximity synth tone framework.

## Data Frame Architecture
The core system parses continuous 30-byte raw UART data packages at a telemetry rate of **256,000 bps** from the RD-03D module. The underlying C++ execution state engine validates structural headers (`0xAA`, `0xFF`, `0x03`, `0x00`) and footers (`0x55`, `0xCC`) before extracting individual 16-bit target variables. Target tracking status maps out relative velocities which are then converted instantly to miles per hour (mph) inside the UI layer.