# ESP32 Air Quality Monitor

![Arduino](https://img.shields.io/badge/Arduino-IDE-00979D?style=flat&logo=arduino&logoColor=white)
![ESP32](https://img.shields.io/badge/ESP32-WiFi%20AP-E7352C?style=flat&logo=espressif&logoColor=white)
![License](https://img.shields.io/badge/License-MIT-green?style=flat)

A portable, self-hosted air quality monitor built on ESP32. No internet or router required — the ESP32 creates its own WiFi hotspot. Connect any phone or laptop, and a real-time dashboard opens automatically via captive portal.

---

## Features

- **3-second live updates** — smooth animated ring gauges, no page reload
- **Captive portal** — auto-opens on iOS, Android, Windows the moment you connect to the WiFi
- **4 metrics on one screen** — PM2.5 (μg/m³), AQI, CO level, Smoke/Gas level
- **Color-coded status badges** — GOOD / FAIR / POOR based on EPA thresholds
- **Dark Whoop-style UI** — works great on phone screens

---

## Hardware

| Component | Purpose | GPIO |
|-----------|---------|------|
| ESP32 (any 38-pin board) | MCU + WiFi AP | — |
| GP2Y1014AU0F | Optical PM2.5 dust sensor | LED → GPIO 25, AOUT → GPIO 32 |
| MQ-7 | Carbon monoxide (CO) | AOUT → GPIO 35 |
| MQ-2 | Smoke / LPG / gas | AOUT → GPIO 34 |

---

## Wiring

```
GP2Y1014AU0F
  Pin 1 (V-LED) ──[150Ω]── 3.3V
  Pin 2 (LED-GND) ──────── GND
  Pin 3 (LED) ──────────── GPIO 25
  Pin 4 (GND) ──────────── GND
  Pin 5 (AOUT) ─────────── GPIO 32
  Pin 6 (VCC) ──────────── 3.3V (or 5V with voltage divider on AOUT)

MQ-7
  VCC ──── 5V
  GND ──── GND
  AOUT ─── GPIO 35

MQ-2
  VCC ──── 5V
  GND ──── GND
  AOUT ─── GPIO 34
```

> ⚠️ MQ-7 and MQ-2 need a 2–5 minute warm-up time for accurate readings.
> ⚠️ If powering MQ sensors from 5V, add a voltage divider (10kΩ + 10kΩ) on AOUT before connecting to ESP32 analog pin.

---

## How It Works

1. ESP32 boots and starts a WiFi Access Point named **`AirMonitor`** (open, no password)
2. A DNS server redirects all domains to `192.168.4.1` — this triggers the captive portal on phones
3. The web server serves the dashboard HTML at `/` and live JSON at `/data`
4. Every 3 seconds the browser `fetch()`es `/data` and updates the SVG ring gauges without reloading

```
GET /       → full dashboard HTML (stored in PROGMEM)
GET /data   → {"pm25":12.3,"aqi":51,"mq7":18,"mq2":22}
```

---

## Flashing

### Requirements

- [Arduino IDE 2.x](https://www.arduino.cc/en/software)
- ESP32 board package — add this URL in **File → Preferences → Additional boards manager URLs**:
  ```
  https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
  ```
- No extra libraries needed — uses only built-in `WiFi`, `WebServer`, `DNSServer`

### Steps

1. Open `ESP32_AirMonitor.ino` in Arduino IDE
2. Select board: **Tools → Board → ESP32 Dev Module** (or your specific board)
3. Select port: **Tools → Port → /dev/cu.usbserial-XXXX** (macOS) or `COM#` (Windows)
4. Click **Upload** (Ctrl+U)
5. Open Serial Monitor at **115200 baud** to confirm startup:
   ```
   AP запущен: AirMonitor
   Открой в браузере: http://192.168.4.1
   ```
6. On your phone: connect to WiFi **AirMonitor** → dashboard opens automatically

---

## Dashboard Preview

> 📸 photos coming soon

---

## AQI Thresholds (US EPA)

| AQI | PM2.5 (μg/m³) | Status |
|-----|---------------|--------|
| 0–50 | 0–12 | 🟢 Good |
| 51–100 | 12.1–35.4 | 🟡 Moderate |
| 101–150 | 35.5–55.4 | 🟠 Unhealthy for sensitive groups |
| 151–200 | 55.5–150.4 | 🔴 Unhealthy |
| 201–300 | 150.5–250.4 | 🟣 Very Unhealthy |

---

## License

MIT — free to use, modify, and distribute.
