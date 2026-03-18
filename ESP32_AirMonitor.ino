#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>

// ── Access Point settings ─────────────────────────────────────
const char* AP_SSID = "AirMonitor";   // имя WiFi сети
const char* AP_PASS = "";             // пустой = открытая сеть
//                                       поставь пароль если нужно (мин 8 симв)

WebServer server(80);
DNSServer dns;

// ── GP2Y1014AU0F — Optical PM2.5 Sensor ──────────────────────
//   LED pin → GPIO 25 (digital out, active LOW) via 150Ω resistor
//   AOUT    → GPIO 32гзд (analog in)
#define DUST_LED_PIN  25
#define DUST_AOUT_PIN 32

// ── MQ-7 — Carbon Monoxide ────────────────────────────────────
//   AOUT → GPIO 35
#define MQ7_PIN 35

// ── MQ-2 — Smoke / Gas ────────────────────────────────────────
//   AOUT → GPIO 34
#define MQ2_PIN 34

// ── Live readings ─────────────────────────────────────────────
float pm25   = 0;
int   aqiVal = 0;
int   mq7Pct = 0;
int   mq2Pct = 0;

// ─────────────────────────────────────────────────────────────
// GP2Y1014AU: pulse LED, wait 280 μs, read ADC, convert to μg/m³
// ─────────────────────────────────────────────────────────────
float readDust() {
  digitalWrite(DUST_LED_PIN, LOW);   // LED on (active LOW)
  delayMicroseconds(280);
  float raw = analogRead(DUST_AOUT_PIN);
  delayMicroseconds(40);
  digitalWrite(DUST_LED_PIN, HIGH);  // LED off
  delayMicroseconds(9680);           // rest of 10 ms cycle

  // ESP32 ADC: 12-bit, 3.3 V
  float voltage = raw * (3.3f / 4095.0f);
  float density = (voltage >= 0.6f) ? (170.0f * voltage - 100.0f) : 0.0f;
  return max(0.0f, density);
}

// ── AQI from PM2.5 (US EPA linear breakpoints) ───────────────
int calcAQI(float p) {
  if (p <  12.1f) return (int)( (50.0f /  12.0f) * p);
  if (p <  35.5f) return (int)(50  + (50.0f /  23.3f) * (p -  12.1f));
  if (p <  55.5f) return (int)(100 + (50.0f /  19.9f) * (p -  35.5f));
  if (p < 150.5f) return (int)(150 + (50.0f /  95.0f) * (p -  55.5f));
  if (p < 250.5f) return (int)(200 + (100.0f / 99.9f) * (p - 150.5f));
  return 300;
}

// ── JSON endpoint  GET /data ──────────────────────────────────
void handleData() {
  char buf[96];
  snprintf(buf, sizeof(buf),
    "{\"pm25\":%.1f,\"aqi\":%d,\"mq7\":%d,\"mq2\":%d}",
    pm25, aqiVal, mq7Pct, mq2Pct);
  server.send(200, "application/json", buf);
}

// ── Main HTML page ────────────────────────────────────────────
// Whoop-style: dark background, animated SVG ring gauges,
// JS fetch every 3 s — no page reload, smooth live update
// ─────────────────────────────────────────────────────────────
const char HTML[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Air Monitor</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{
  background:#0a0a0a;
  color:#fff;
  font-family:-apple-system,BlinkMacSystemFont,"SF Pro Display",Arial,sans-serif;
  min-height:100vh;
  display:flex;flex-direction:column;align-items:center;
  padding:28px 16px 32px;
}
/* ── header ── */
.header{display:flex;flex-direction:column;align-items:center;margin-bottom:28px}
.title{font-size:12px;letter-spacing:5px;text-transform:uppercase;color:#444;margin-bottom:8px}
.live-row{display:flex;align-items:center;gap:7px}
.dot{width:7px;height:7px;border-radius:50%;background:#00ff88;
     animation:blink 2s ease-in-out infinite}
@keyframes blink{0%,100%{opacity:1;box-shadow:0 0 6px #00ff88}50%{opacity:.25;box-shadow:none}}
.live-label{font-size:10px;letter-spacing:3px;color:#333;text-transform:uppercase}
/* ── grid ── */
.grid{
  display:grid;
  grid-template-columns:1fr 1fr;
  gap:12px;
  width:100%;max-width:350px;
}
/* ── card ── */
.card{
  background:#111;
  border:1px solid #1a1a1a;
  border-radius:24px;
  padding:22px 12px 18px;
  display:flex;flex-direction:column;align-items:center;
  transition:border-color .4s;
}
/* ── ring ── */
.ring{position:relative;width:118px;height:118px}
.ring svg{width:100%;height:100%;transform:rotate(-90deg)}
.ring-bg{fill:none;stroke:#1c1c1c;stroke-width:9}
.ring-arc{
  fill:none;stroke-width:9;
  stroke-linecap:round;
  stroke-dasharray:0 276.46;
  transition:stroke-dasharray .6s cubic-bezier(.4,0,.2,1),stroke .4s;
}
.ring-center{
  position:absolute;inset:0;
  display:flex;flex-direction:column;align-items:center;justify-content:center;
}
.val{font-size:27px;font-weight:700;line-height:1;letter-spacing:-1px;transition:color .4s}
.unit{font-size:9px;color:#3a3a3a;margin-top:4px;letter-spacing:1.5px;text-transform:uppercase}
/* ── label / badge ── */
.metric-name{font-size:9px;letter-spacing:2.5px;text-transform:uppercase;color:#444;margin-top:11px}
.badge{
  font-size:9px;font-weight:700;
  padding:3px 11px;border-radius:20px;
  margin-top:7px;letter-spacing:1.5px;text-transform:uppercase;
  transition:background .4s,color .4s;
}
.g{background:rgba(0,255,136,.1);color:#00ff88}
.y{background:rgba(255,214,10,.1);color:#ffd60a}
.r{background:rgba(255,59,48,.1) ;color:#ff3b30}
/* ── footer ── */
.ts{font-size:10px;color:#222;margin-top:22px;letter-spacing:1px}
</style>
</head>
<body>

<div class="header">
  <div class="title">Air Quality Monitor</div>
  <div class="live-row">
    <div class="dot"></div>
    <div class="live-label">Live &bull; ESP32</div>
  </div>
</div>

<div class="grid">

  <!-- PM 2.5 -->
  <div class="card" id="card0">
    <div class="ring">
      <svg viewBox="0 0 118 118">
        <circle class="ring-bg" cx="59" cy="59" r="44"/>
        <circle class="ring-arc" id="arc0" cx="59" cy="59" r="44"/>
      </svg>
      <div class="ring-center">
        <div class="val" id="v0">--</div>
        <div class="unit">μg/m³</div>
      </div>
    </div>
    <div class="metric-name">PM 2.5</div>
    <div class="badge g" id="b0">--</div>
  </div>

  <!-- AQI -->
  <div class="card" id="card1">
    <div class="ring">
      <svg viewBox="0 0 118 118">
        <circle class="ring-bg" cx="59" cy="59" r="44"/>
        <circle class="ring-arc" id="arc1" cx="59" cy="59" r="44"/>
      </svg>
      <div class="ring-center">
        <div class="val" id="v1">--</div>
        <div class="unit">AQI</div>
      </div>
    </div>
    <div class="metric-name">Air Quality Index</div>
    <div class="badge g" id="b1">--</div>
  </div>

  <!-- CO — MQ-7 -->
  <div class="card" id="card2">
    <div class="ring">
      <svg viewBox="0 0 118 118">
        <circle class="ring-bg" cx="59" cy="59" r="44"/>
        <circle class="ring-arc" id="arc2" cx="59" cy="59" r="44"/>
      </svg>
      <div class="ring-center">
        <div class="val" id="v2">--</div>
        <div class="unit">CO level</div>
      </div>
    </div>
    <div class="metric-name">Carbon Monoxide</div>
    <div class="badge g" id="b2">--</div>
  </div>

  <!-- Gas — MQ-2 -->
  <div class="card" id="card3">
    <div class="ring">
      <svg viewBox="0 0 118 118">
        <circle class="ring-bg" cx="59" cy="59" r="44"/>
        <circle class="ring-arc" id="arc3" cx="59" cy="59" r="44"/>
      </svg>
      <div class="ring-center">
        <div class="val" id="v3">--</div>
        <div class="unit">Gas level</div>
      </div>
    </div>
    <div class="metric-name">Smoke / Gas</div>
    <div class="badge g" id="b3">--</div>
  </div>

</div>
<div class="ts" id="ts">Connecting...</div>

<script>
const CIRC = 276.46; // 2π × 44

function clr(v, g, m)  { return v<=g ? '#00ff88' : v<=m ? '#ffd60a' : '#ff3b30'; }
function cls(v, g, m)  { return v<=g ? 'g' : v<=m ? 'y' : 'r'; }
function lbl(v, g, m)  { return v<=g ? 'GOOD' : v<=m ? 'FAIR' : 'POOR'; }

function setCard(i, displayVal, pct, good, mod) {
  const c = clr(pct, good, mod);
  const arcLen = (Math.min(pct, 100) / 100 * CIRC).toFixed(1);
  document.getElementById('arc'+i).style.strokeDasharray = arcLen + ' ' + CIRC;
  document.getElementById('arc'+i).style.stroke = c;
  document.getElementById('v'+i).textContent  = displayVal;
  document.getElementById('v'+i).style.color  = c;
  const b = document.getElementById('b'+i);
  b.className = 'badge ' + cls(pct, good, mod);
  b.textContent = lbl(pct, good, mod);
}

function poll() {
  fetch('/data')
    .then(r => r.json())
    .then(d => {
      // PM2.5  — good ≤12, fair ≤35 μg/m³  → map 0-150 to 0-100%
      setCard(0, d.pm25.toFixed(1), d.pm25 / 1.5, 8, 23);
      // AQI    — good ≤50, fair ≤100         → map 0-300 to 0-100%
      setCard(1, d.aqi, d.aqi / 3, 17, 33);
      // MQ-7 CO% (0-100 from ADC)
      setCard(2, d.mq7 + '%', d.mq7, 30, 60);
      // MQ-2 Gas% (0-100 from ADC)
      setCard(3, d.mq2 + '%', d.mq2, 30, 60);

      const t = new Date();
      document.getElementById('ts').textContent =
        'Last update: ' + t.toLocaleTimeString();
    })
    .catch(() => {
      document.getElementById('ts').textContent = 'Reconnecting...';
    });
}

poll();
setInterval(poll, 3000);
</script>
</body>
</html>
)rawhtml";

void handleRoot() {
  server.send_P(200, "text/html", HTML);
}

// Captive portal: любой неизвестный URL → редирект на главную
void handleCaptive() {
  server.sendHeader("Location", "http://192.168.4.1/", true);
  server.send(302, "text/plain", "");
}

// ─────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);

  pinMode(DUST_LED_PIN, OUTPUT);
  digitalWrite(DUST_LED_PIN, HIGH); // LED off

  // ── Поднимаем точку доступа ───────────────────────────────
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  delay(500);

  IPAddress ip = WiFi.softAPIP();   // обычно 192.168.4.1
  Serial.println("AP запущен: " + String(AP_SSID));
  Serial.println("Открой в браузере: http://" + ip.toString());

  // ── DNS: все домены → наш IP (captive portal) ─────────────
  dns.start(53, "*", ip);

  // ── Маршруты веб-сервера ───────────────────────────────────
  server.on("/",            handleRoot);
  server.on("/data",        handleData);
  // Стандартные captive-portal URL для iOS / Android / Windows
  server.on("/generate_204",       handleCaptive); // Android
  server.on("/fwlink",             handleCaptive); // Windows
  server.on("/hotspot-detect.html",handleCaptive); // iOS/macOS
  server.on("/connecttest.txt",    handleCaptive); // Windows 10
  server.onNotFound(handleCaptive);                // всё остальное

  server.begin();
}

void loop() {
  dns.processNextRequest();   // обрабатываем DNS запросы
  pm25   = readDust();
  mq7Pct = map(analogRead(MQ7_PIN), 0, 4095, 0, 100);
  mq2Pct = map(analogRead(MQ2_PIN), 0, 4095, 0, 100);
  aqiVal = calcAQI(pm25);
  server.handleClient();
}
