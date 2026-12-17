#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>

/*
  ================================================================
  VAJRA - PROFESSIONAL OFFLINE-FIRST DISASTER MANAGEMENT SYSTEM
  ESP32 + RA-02 / SX1278 @ 433 MHz
  ---------------------------------------------------------------
  Implements (fully offline, running on the ESP32 itself):
  - LoRa receiver (FIRE / WATER / SOIL / GPS / IMG camera node)
  - Live Command Center with system status
  - Real-Time Alert Center (recent alert history)
  - Multi-Hazard Dashboard (sensor cards)
  - IoT Sensor Network status (per-node last-seen / online-stale)
  - Simple offline Analytics (in-memory sparkline trends)
  - System Health (uptime, free memory, packet count)
  - Reports: CSV download / clear (LittleFS)
  - Multilingual UI (English, Tamil, Hindi, Telugu, Malayalam, Kannada)
  - Professional light theme: off-white background, white cards,
    dark text, deep red for emergency, hazard-specific colors

  HONEST LIMITATIONS (things a real VAJRA platform would need a
  server/database/internet for, which this ESP32 version simplifies):
  - No real interactive map with tiles (needs internet) — instead,
    a simple offline node-position schematic is shown.
  - No PDF report generation (ESP32 has no practical PDF library) —
    CSV export is provided instead.
  - Incident "workflow" (Reported -> Verified -> Assigned -> etc.)
    is simplified to an auto-generated alert log, not a full
    multi-user incident tracking system.
  - Emergency Response contact info (shelters/hospitals) is a
    static placeholder section — wire in real local contacts.
  ================================================================
*/

// ========================= Wi-Fi AP =============================

const char* AP_SSID = "VAJRA_Central_Node";
const char* AP_PASSWORD = "password123";

WebServer server(80);

// ========================= LoRa =================================
// Set to match your RA-02 433 MHz antenna hardware.

#define LORA_FREQUENCY 433E6

#define LORA_SS    5
#define LORA_RST   14
#define LORA_DIO0  26

#define LORA_SCK   18
#define LORA_MISO  19
#define LORA_MOSI  23

// ========================= Central Buzzer =========================
// Active buzzer: + -> GPIO 27, - -> GND
// critical = continuously ON, warning = repeating short beep, normal = OFF
#define BUZZER_PIN 27

// ========================= Dashboard Data =======================

String rawPacketData = "Waiting for sensor data...";
String rssiVal = "--";
String snrVal = "--";

String valFlame = "--", valMq2 = "--", valFireTemp = "--", valFireHum = "--";
String valRain = "--", valWaterSoil = "--", valDistance = "--", valPressure = "--";
String valSoilMoist = "--", valSoilTemp = "--", valSoilHum = "--", valAccel = "--";
String valLat = "--", valLng = "--";

String valImgDevice = "--", valImgCategory = "--", valImgConfidence = "--", valImgTrigger = "--";

String lastNode = "SYSTEM";
String priorityAlertTitle = "SYSTEM STATUS: NORMAL";
String priorityAlertDesc = "Central node is ready and waiting for sensor packets.";
String alertLevel = "normal"; // normal | warning | critical -- drives banner color

unsigned long packetCount = 0;

// ---------------- Per-node "last seen" tracking (Sensor Network) ----------------

unsigned long lastSeenFire  = 0;
unsigned long lastSeenWater = 0;
unsigned long lastSeenSoil  = 0;
unsigned long lastSeenGPS   = 0;
unsigned long lastSeenImg   = 0;

const unsigned long NODE_STALE_MS = 60000; // offline if no packet in 60s

// ---------------- Alert log (Real-Time Alert Center) ----------------

#define ALERT_LOG_SIZE 12
String alertLogText[ALERT_LOG_SIZE];
String alertLogTime[ALERT_LOG_SIZE];
int alertLogHead = 0;
int alertLogCount = 0;

void pushAlert(String text)
{
  alertLogText[alertLogHead] = text;
  alertLogTime[alertLogHead] = String(millis() / 1000UL) + "s";
  alertLogHead = (alertLogHead + 1) % ALERT_LOG_SIZE;
  if (alertLogCount < ALERT_LOG_SIZE) alertLogCount++;
}

// ---------------- Simple in-memory trend buffers (Analytics) ----------------

#define TREND_POINTS 20
float trendFire[TREND_POINTS];
float trendWater[TREND_POINTS];
float trendSoil[TREND_POINTS];
int trendIndex = 0;
bool trendFilled = false;

void pushTrend(float fireVal, float waterVal, float soilVal)
{
  trendFire[trendIndex] = fireVal;
  trendWater[trendIndex] = waterVal;
  trendSoil[trendIndex] = soilVal;
  trendIndex = (trendIndex + 1) % TREND_POINTS;
  if (trendIndex == 0) trendFilled = true;
}

// ---------------- Central Buzzer ----------------

void updateCentralBuzzer()
{
  if (alertLevel == "critical")
  {
    digitalWrite(BUZZER_PIN, HIGH);
  }
  else if (alertLevel == "warning")
  {
    unsigned long phase = millis() % 1500UL;
    digitalWrite(BUZZER_PIN, (phase < 400UL) ? HIGH : LOW);
  }
  else
  {
    digitalWrite(BUZZER_PIN, LOW);
  }
}

// ========================= Forward Declarations =================

void receiveFire(String packet);
void receiveWater(String packet);
void receiveSoil(String packet);
void receiveGPS(String packet);
void receiveImage(String packet);
void updateCentralBuzzer();

void handleRoot();
void handleData();
void handleCSV();
void handleClearCSV();

String jsonEscape(String value);
String getUptime();
void logCSV(String node, String packet);

// ========================= Dashboard HTML ========================

const char WEB_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1.0">
<title>VAJRA - Disaster Management Command Center</title>

<style>
:root{
  --bg:#f4f5f7;
  --panel:#ffffff;
  --line:#e2e5ea;
  --text:#1a2130;
  --muted:#6b7482;
  --red:#c0152b;
  --red-soft:#fdecee;
  --amber:#b7791f;
  --amber-soft:#fdf3e0;
  --green:#1c8a4b;
  --green-soft:#e8f7ee;
  --blue:#1f6fb2;
  --blue-soft:#e9f3fb;
  --purple:#6b4fa0;
  --purple-soft:#f1ecf9;
}

*{box-sizing:border-box}

html,body{margin:0;padding:0;background:var(--bg);color:var(--text);
  font-family:Inter,Segoe UI,Roboto,Arial,sans-serif;}

button,select{font:inherit}

.topbar{position:sticky;top:0;z-index:20;background:#ffffffee;
  backdrop-filter:blur(10px);border-bottom:1px solid var(--line);}

.nav{max-width:1300px;margin:auto;padding:14px 20px;display:flex;
  justify-content:space-between;align-items:center;gap:14px;flex-wrap:wrap;}

.brand{display:flex;align-items:center;gap:12px;}

.logo{width:42px;height:42px;border-radius:10px;display:grid;place-items:center;
  color:#fff;background:var(--red);font-weight:900;letter-spacing:.5px;}

.brand h1{margin:0;font-size:17px;}
.brand small{color:var(--muted);font-size:11px;}

.navright{display:flex;align-items:center;gap:10px;flex-wrap:wrap;}

.offlinePill{display:flex;align-items:center;gap:7px;background:var(--green-soft);
  color:var(--green);border:1px solid #bfe6cf;padding:7px 12px;border-radius:999px;
  font-size:12px;font-weight:700;}
.offlinePill .dot{width:7px;height:7px;background:var(--green);border-radius:50%;}

select{color:var(--text);background:#fff;border:1px solid var(--line);
  border-radius:8px;padding:8px 10px;outline:none;}

.container{max-width:1300px;margin:auto;padding:22px 20px 50px;}

.hero{display:grid;grid-template-columns:1.6fr .9fr;gap:16px;margin-bottom:16px;}

.heroMain,.statusPanel{background:var(--panel);border:1px solid var(--line);
  border-radius:14px;padding:22px;box-shadow:0 1px 3px rgba(20,20,40,.04);}

.heroMain h2{margin:0 0 8px;font-size:24px;}
.heroMain p{color:var(--muted);margin:0;line-height:1.55;font-size:13.5px;}

.statusPanel{display:flex;flex-direction:column;justify-content:center;}
.statusLabel{color:var(--muted);font-size:11px;text-transform:uppercase;letter-spacing:1.2px;}
.statusTitle{margin-top:6px;font-size:19px;font-weight:800;}
.statusDesc{color:var(--muted);font-size:12.5px;line-height:1.4;margin-top:6px;}

.statusPanel.normal .statusTitle{color:var(--green);}
.statusPanel.warning{background:var(--amber-soft);border-color:#f0dcae;}
.statusPanel.warning .statusTitle{color:var(--amber);}
.statusPanel.critical{background:var(--red-soft);border-color:#f3c3c9;}
.statusPanel.critical .statusTitle{color:var(--red);}

.metrics{display:grid;grid-template-columns:repeat(4,1fr);gap:12px;margin-bottom:20px;}
.metric{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:15px;}
.metricLabel{color:var(--muted);font-size:10.5px;text-transform:uppercase;letter-spacing:1px;}
.metricValue{font-family:ui-monospace,Consolas,monospace;color:var(--text);
  font-size:19px;font-weight:800;margin-top:6px;}

.sectionTitle{display:flex;justify-content:space-between;align-items:end;margin:26px 0 11px;}
.sectionTitle h3{margin:0;font-size:15px;}
.sectionTitle span{color:var(--muted);font-size:11px;}

.grid{display:grid;grid-template-columns:repeat(2,1fr);gap:14px;}

.card{background:var(--panel);border:1px solid var(--line);border-radius:14px;
  padding:17px;position:relative;overflow:hidden;box-shadow:0 1px 3px rgba(20,20,40,.03);}
.card:before{content:"";position:absolute;left:0;top:0;bottom:0;width:4px;background:var(--accent);}

.cardHead{display:flex;justify-content:space-between;align-items:center;margin-bottom:13px;}
.cardHead h4{margin:0;font-size:14px;}
.nodeTag{color:var(--muted);font-size:10px;border:1px solid var(--line);
  padding:4px 7px;border-radius:6px;}
.nodeStatus{font-size:10px;font-weight:800;padding:4px 8px;border-radius:6px;}
.nodeStatus.online{color:var(--green);background:var(--green-soft);}
.nodeStatus.stale{color:var(--muted);background:#eef0f3;}

.fire{--accent:var(--red)}
.water{--accent:var(--blue)}
.soil{--accent:var(--green)}
.gps{--accent:var(--purple)}
.cam{--accent:var(--amber)}

.rows{display:grid;grid-template-columns:1fr 1fr;gap:9px;}
.item{background:#fafbfc;border:1px solid var(--line);border-radius:9px;padding:10px;}
.itemLabel{color:var(--muted);font-size:10.5px;}
.itemValue{margin-top:5px;font-family:ui-monospace,Consolas,monospace;
  color:var(--text);font-size:15px;font-weight:700;word-break:break-word;}
.unit{color:var(--muted);font-size:10px;font-family:inherit;}

.range{margin-top:11px;}
.rangeTop{display:flex;justify-content:space-between;color:var(--muted);
  font-size:10px;margin-bottom:5px;}
.track{height:6px;border-radius:99px;overflow:hidden;background:#eceff3;
  border:1px solid var(--line);}
.fill{width:0%;height:100%;border-radius:99px;background:var(--accent);
  transition:width .45s ease;}

.spark{margin-top:10px;width:100%;height:44px;display:block;}

.accel{margin-top:11px;}
.accelLine{display:grid;grid-template-columns:repeat(3,1fr);gap:7px;}
.axis{background:#fafbfc;border:1px solid var(--line);border-radius:8px;
  text-align:center;padding:8px;}
.axis b{display:block;color:var(--accent);font-size:10px;}
.axis span{font-family:ui-monospace,Consolas,monospace;font-size:12.5px;}

.gpsBox{display:grid;grid-template-columns:1fr 1fr;gap:9px;}
.mapWrap{margin-top:11px;background:#fafbfc;border:1px dashed #c7cdd6;
  border-radius:10px;padding:10px;}
.mapHintTop{color:var(--muted);font-size:10.5px;margin-bottom:6px;}

/* Alert Center */
.alertList{display:flex;flex-direction:column;gap:8px;}
.alertRow{display:flex;justify-content:space-between;gap:10px;background:var(--panel);
  border:1px solid var(--line);border-left:3px solid var(--muted);border-radius:8px;
  padding:10px 12px;font-size:12.5px;}
.alertRow.critical{border-left-color:var(--red);background:var(--red-soft);}
.alertRow.warning{border-left-color:var(--amber);background:var(--amber-soft);}
.alertRow .t{color:var(--muted);font-size:10.5px;white-space:nowrap;}

/* Sensor Network table */
.netTable{width:100%;border-collapse:collapse;background:var(--panel);
  border:1px solid var(--line);border-radius:10px;overflow:hidden;}
.netTable th,.netTable td{padding:10px 12px;text-align:left;font-size:12.5px;
  border-bottom:1px solid var(--line);}
.netTable th{color:var(--muted);font-size:10.5px;text-transform:uppercase;
  letter-spacing:.5px;background:#fafbfc;}
.netTable tr:last-child td{border-bottom:none;}

.raw{margin-top:6px;background:var(--panel);border:1px solid var(--line);
  border-radius:12px;padding:14px;}
.rawLabel{color:var(--muted);font-size:10px;text-transform:uppercase;letter-spacing:1px;}
.rawText{margin-top:8px;color:var(--text);font-family:ui-monospace,Consolas,monospace;
  font-size:12px;white-space:pre-wrap;word-break:break-all;background:#fafbfc;
  border:1px solid var(--line);border-radius:8px;padding:9px;}

.actions{display:flex;gap:9px;flex-wrap:wrap;margin-top:12px;}
.btn{border:1px solid var(--line);background:#fff;color:var(--text);
  border-radius:8px;padding:9px 13px;cursor:pointer;font-size:11.5px;font-weight:600;}
.btn:hover{border-color:var(--red);color:var(--red);}

.footer{margin-top:26px;padding-top:14px;border-top:1px solid var(--line);
  display:flex;justify-content:space-between;gap:12px;color:var(--muted);font-size:10px;}

@media(max-width:850px){.hero{grid-template-columns:1fr}.metrics{grid-template-columns:repeat(2,1fr)}}
@media(max-width:600px){.grid{grid-template-columns:1fr}.rows{grid-template-columns:1fr 1fr}
  .gpsBox{grid-template-columns:1fr}.footer{flex-direction:column}}
</style>
</head>

<body>

<div class="topbar">
  <div class="nav">
    <div class="brand">
      <div class="logo">VJ</div>
      <div>
        <h1 data-i18n="brand">VAJRA Command Center</h1>
        <small data-i18n="subtitle">Offline-First LoRa Disaster Monitoring</small>
      </div>
    </div>
    <div class="navright">
      <div class="offlinePill"><span class="dot"></span><span data-i18n="offlineActive">Offline Operation Active</span></div>
      <select id="language" onchange="changeLanguage()">
        <option value="en">English</option>
        <option value="ta">தமிழ்</option>
        <option value="hi">हिन्दी</option>
        <option value="te">తెలుగు</option>
        <option value="ml">മലയാളം</option>
        <option value="kn">ಕನ್ನಡ</option>
      </select>
    </div>
  </div>
</div>

<main class="container">

  <div class="hero">
    <div class="heroMain">
      <h2 data-i18n="heroTitle">Real-Time Disaster Intelligence</h2>
      <p data-i18n="heroDesc">A local, offline command interface for multi-hazard sensor nodes. Data arrives over LoRa and is displayed here with no internet connection required.</p>
    </div>
    <div class="statusPanel normal" id="statusPanel">
      <div class="statusLabel" data-i18n="systemStatus">System Status</div>
      <div class="statusTitle" id="alertTitle">SYSTEM STATUS: NORMAL</div>
      <div class="statusDesc" id="alertDesc">Central node is ready.</div>
    </div>
  </div>

  <div class="metrics">
    <div class="metric"><div class="metricLabel" data-i18n="packets">Packets Received</div><div class="metricValue" id="packetCount">0</div></div>
    <div class="metric"><div class="metricLabel">RSSI</div><div class="metricValue" id="rssi">--</div></div>
    <div class="metric"><div class="metricLabel">SNR</div><div class="metricValue" id="snr">--</div></div>
    <div class="metric"><div class="metricLabel" data-i18n="uptime">Uptime</div><div class="metricValue" id="uptime">--</div></div>
  </div>

  <div class="sectionTitle"><h3 data-i18n="alertCenter">Real-Time Alert Center</h3><span data-i18n="alertCenterSub">Most recent events first</span></div>
  <div class="alertList" id="alertList"></div>

  <div class="sectionTitle">
    <h3 data-i18n="sensorOverview">Multi-Hazard Dashboard</h3>
    <span id="lastUpdate">Waiting...</span>
  </div>

  <div class="grid">

    <section class="card fire">
      <div class="cardHead"><h4 data-i18n="fireNode">FIRE NODE</h4><span class="nodeStatus" id="fireStatus">--</span></div>
      <div class="rows">
        <div class="item"><div class="itemLabel" data-i18n="flame">Flame Sensor</div><div class="itemValue" id="flame">--</div></div>
        <div class="item"><div class="itemLabel">MQ-2 Gas</div><div class="itemValue" id="mq2">--</div></div>
        <div class="item"><div class="itemLabel" data-i18n="temperature">Temperature</div><div class="itemValue"><span id="fireTemp">--</span> <span class="unit">°C</span></div></div>
        <div class="item"><div class="itemLabel" data-i18n="humidity">Humidity</div><div class="itemValue"><span id="fireHum">--</span> <span class="unit">%</span></div></div>
      </div>
      <div class="range"><div class="rangeTop"><span data-i18n="signalRange">Temperature Range</span><span id="fireRangeText">--</span></div>
      <div class="track"><div class="fill" id="fireRange"></div></div></div>
      <canvas class="spark" id="fireSpark"></canvas>
    </section>

    <section class="card water">
      <div class="cardHead"><h4 data-i18n="waterNode">WATER / FLOOD NODE</h4><span class="nodeStatus" id="waterStatus">--</span></div>
      <div class="rows">
        <div class="item"><div class="itemLabel" data-i18n="rain">Rain Sensor</div><div class="itemValue" id="rain">--</div></div>
        <div class="item"><div class="itemLabel" data-i18n="soilWater">Soil Water</div><div class="itemValue" id="waterSoil">--</div></div>
        <div class="item"><div class="itemLabel" data-i18n="distance">Water Distance</div><div class="itemValue"><span id="distance">--</span> <span class="unit">cm</span></div></div>
        <div class="item"><div class="itemLabel" data-i18n="pressure">Pressure</div><div class="itemValue"><span id="pressure">--</span> <span class="unit">hPa</span></div></div>
      </div>
      <div class="range"><div class="rangeTop"><span data-i18n="waterLevel">Water Level / Range</span><span id="waterRangeText">--</span></div>
      <div class="track"><div class="fill" id="waterRange"></div></div></div>
      <canvas class="spark" id="waterSpark"></canvas>
    </section>

    <section class="card soil">
      <div class="cardHead"><h4 data-i18n="soilNode">SOIL / MOTION NODE</h4><span class="nodeStatus" id="soilStatus">--</span></div>
      <div class="rows">
        <div class="item"><div class="itemLabel" data-i18n="soilMoisture">Soil Moisture</div><div class="itemValue" id="soilMoist">--</div></div>
        <div class="item"><div class="itemLabel" data-i18n="soilTemp">Soil Temperature</div><div class="itemValue"><span id="soilTemp">--</span> <span class="unit">°C</span></div></div>
        <div class="item"><div class="itemLabel" data-i18n="soilHumidity">Soil Humidity</div><div class="itemValue"><span id="soilHum">--</span> <span class="unit">%</span></div></div>
        <div class="item"><div class="itemLabel" data-i18n="motion">Ground Motion</div><div class="itemValue" id="motion">--</div></div>
      </div>
      <div class="accel"><div class="rangeTop"><span data-i18n="acceleration">Acceleration X / Y / Z</span><span>g</span></div>
        <div class="accelLine">
          <div class="axis"><b>X</b><span id="ax">--</span></div>
          <div class="axis"><b>Y</b><span id="ay">--</span></div>
          <div class="axis"><b>Z</b><span id="az">--</span></div>
        </div>
      </div>
      <canvas class="spark" id="soilSpark"></canvas>
    </section>

    <section class="card gps">
      <div class="cardHead"><h4 data-i18n="gpsNode">GPS LOCATION</h4><span class="nodeStatus" id="gpsStatus">--</span></div>
      <div class="gpsBox">
        <div class="item"><div class="itemLabel" data-i18n="latitude">Latitude</div><div class="itemValue" id="lat">--</div></div>
        <div class="item"><div class="itemLabel" data-i18n="longitude">Longitude</div><div class="itemValue" id="lng">--</div></div>
      </div>
      <div class="mapWrap">
        <div class="mapHintTop" data-i18n="gpsHint">Offline node position (schematic, no internet map tiles)</div>
        <canvas class="spark" id="mapCanvas" style="height:90px"></canvas>
      </div>
    </section>

    <section class="card cam">
      <div class="cardHead"><h4 data-i18n="camNode">CAMERA NODE</h4><span class="nodeStatus" id="camStatus">--</span></div>
      <div class="rows">
        <div class="item"><div class="itemLabel" data-i18n="device">Device</div><div class="itemValue" id="imgDevice">--</div></div>
        <div class="item"><div class="itemLabel" data-i18n="category">Category</div><div class="itemValue" id="imgCategory">--</div></div>
        <div class="item"><div class="itemLabel" data-i18n="confidence">Confidence</div><div class="itemValue" id="imgConfidence">--</div></div>
        <div class="item"><div class="itemLabel" data-i18n="trigger">Trigger</div><div class="itemValue" id="imgTrigger">--</div></div>
      </div>
    </section>

  </div>

  <div class="sectionTitle"><h3 data-i18n="sensorNetwork">IoT Sensor Network</h3><span data-i18n="sensorNetworkSub">Node status derived from last packet time</span></div>
  <table class="netTable">
    <thead><tr>
      <th data-i18n="nodeId">Node ID</th>
      <th data-i18n="nodeStatusCol">Status</th>
      <th data-i18n="lastSeen">Last Seen</th>
    </tr></thead>
    <tbody id="netTableBody"></tbody>
  </table>

  <div class="sectionTitle"><h3 data-i18n="packetMonitor">Packet Monitor & Reports</h3><span data-i18n="localStorage">Local CSV storage enabled</span></div>
  <div class="raw">
    <div class="rawLabel" data-i18n="latestPacket">Latest Raw LoRa Packet</div>
    <div class="rawText" id="rawPacket">Waiting for packet...</div>
    <div class="actions">
      <button class="btn" onclick="downloadCSV()" data-i18n="downloadCSV">Download CSV Report</button>
      <button class="btn" onclick="clearCSV()" data-i18n="clearCSV">Clear CSV</button>
    </div>
  </div>

  <div class="footer">
    <span>VAJRA • ESP32 • LoRa 433MHz • Offline Command Interface</span>
    <span data-i18n="footer">Designed for field monitoring and demonstration</span>
  </div>

</main>

<script>
const translations = {
  en:{brand:"VAJRA Command Center",subtitle:"Offline-First LoRa Disaster Monitoring",
  offlineActive:"Offline Operation Active",
  heroTitle:"Real-Time Disaster Intelligence",
  heroDesc:"A local, offline command interface for multi-hazard sensor nodes. Data arrives over LoRa and is displayed here with no internet connection required.",
  systemStatus:"System Status",packets:"Packets Received",uptime:"Uptime",
  alertCenter:"Real-Time Alert Center",alertCenterSub:"Most recent events first",
  sensorOverview:"Multi-Hazard Dashboard",
  fireNode:"FIRE NODE",waterNode:"WATER / FLOOD NODE",soilNode:"SOIL / MOTION NODE",
  gpsNode:"GPS LOCATION",camNode:"CAMERA NODE",
  flame:"Flame Sensor",temperature:"Temperature",humidity:"Humidity",
  rain:"Rain Sensor",soilWater:"Soil Water",distance:"Water Distance",pressure:"Pressure",
  waterLevel:"Water Level / Range",soilMoisture:"Soil Moisture",soilTemp:"Soil Temperature",
  soilHumidity:"Soil Humidity",motion:"Ground Motion",acceleration:"Acceleration X / Y / Z",
  latitude:"Latitude",longitude:"Longitude",
  gpsHint:"Offline node position (schematic, no internet map tiles)",
  signalRange:"Temperature Range",device:"Device",category:"Category",confidence:"Confidence",trigger:"Trigger",
  sensorNetwork:"IoT Sensor Network",sensorNetworkSub:"Node status derived from last packet time",
  nodeId:"Node ID",nodeStatusCol:"Status",lastSeen:"Last Seen",
  packetMonitor:"Packet Monitor & Reports",localStorage:"Local CSV storage enabled",
  latestPacket:"Latest Raw LoRa Packet",downloadCSV:"Download CSV Report",clearCSV:"Clear CSV",
  footer:"Designed for field monitoring and demonstration"},

  ta:{brand:"VAJRA கட்டுப்பாட்டு மையம்",subtitle:"இணையம் இல்லாத LoRa பேரிடர் கண்காணிப்பு",
  offlineActive:"ஆஃப்லைன் செயல்பாடு இயங்குகிறது",
  heroTitle:"நேரடி பேரிடர் கண்காணிப்பு",
  heroDesc:"பல வகையான பேரிடர் சென்சார்களை இணையம் இல்லாமலேயே LoRa மூலம் கண்காணிக்கும் உள்ளூர் அமைப்பு.",
  systemStatus:"அமைப்பு நிலை",packets:"பெறப்பட்ட பாக்கெட்டுகள்",uptime:"இயக்க நேரம்",
  alertCenter:"நேரடி எச்சரிக்கை மையம்",alertCenterSub:"சமீபத்திய நிகழ்வுகள் முதலில்",
  sensorOverview:"பல அபாய டாஷ்போர்டு",
  fireNode:"தீ நோட்",waterNode:"நீர் / வெள்ள நோட்",soilNode:"மண் / இயக்க நோட்",
  gpsNode:"GPS இருப்பிடம்",camNode:"கேமரா நோட்",
  flame:"தீ சென்சார்",temperature:"வெப்பநிலை",humidity:"ஈரப்பதம்",
  rain:"மழை சென்சார்",soilWater:"மண் நீர்",distance:"நீர் தூரம்",pressure:"அழுத்தம்",
  waterLevel:"நீர் நிலை / வரம்பு",soilMoisture:"மண் ஈரப்பதம்",soilTemp:"மண் வெப்பநிலை",
  soilHumidity:"மண் ஈரப்பதம்",motion:"தரை இயக்கம்",acceleration:"முடுக்கம் X / Y / Z",
  latitude:"அட்சரேகை",longitude:"தீர்க்கரேகை",
  gpsHint:"ஆஃப்லைன் நோட் இருப்பிடம் (வரைபட விவரம் மட்டும்)",
  signalRange:"வெப்பநிலை வரம்பு",device:"சாதனம்",category:"வகை",confidence:"நம்பகத்தன்மை",trigger:"தூண்டல்",
  sensorNetwork:"IoT சென்சார் நெட்வொர்க்",sensorNetworkSub:"கடைசி பாக்கெட் நேரத்தின் அடிப்படையில் நிலை",
  nodeId:"நோட் ஐடி",nodeStatusCol:"நிலை",lastSeen:"கடைசியாக பார்க்கப்பட்டது",
  packetMonitor:"பாக்கெட் கண்காணிப்பு & அறிக்கைகள்",localStorage:"உள்ளூர் CSV சேமிப்பு இயக்கத்தில் உள்ளது",
  latestPacket:"சமீபத்திய LoRa பாக்கெட்",downloadCSV:"CSV அறிக்கை பதிவிறக்கம்",clearCSV:"CSV அழி",
  footer:"கள கண்காணிப்பு மற்றும் விளக்கத்திற்காக வடிவமைக்கப்பட்டது"},

  hi:{brand:"VAJRA कमांड सेंटर",subtitle:"ऑफलाइन LoRa आपदा निगरानी",
  offlineActive:"ऑफलाइन संचालन सक्रिय",heroTitle:"रीयल-टाइम आपदा निगरानी",
  heroDesc:"इंटरनेट के बिना LoRa के माध्यम से कई आपदा सेंसर नोड की निगरानी करने वाला स्थानीय सिस्टम।",
  systemStatus:"सिस्टम स्थिति",packets:"प्राप्त पैकेट",uptime:"अपटाइम",
  alertCenter:"रीयल-टाइम अलर्ट सेंटर",alertCenterSub:"नवीनतम घटनाएं पहले",
  sensorOverview:"बहु-आपदा डैशबोर्ड",fireNode:"फायर नोड",waterNode:"जल / बाढ़ नोड",
  soilNode:"मिट्टी / गति नोड",gpsNode:"GPS स्थान",camNode:"कैमरा नोड",
  flame:"फ्लेम सेंसर",temperature:"तापमान",humidity:"आर्द्रता",rain:"वर्षा सेंसर",
  soilWater:"मिट्टी का पानी",distance:"पानी की दूरी",pressure:"दबाव",
  waterLevel:"जल स्तर / रेंज",soilMoisture:"मिट्टी की नमी",soilTemp:"मिट्टी का तापमान",
  soilHumidity:"मिट्टी की आर्द्रता",motion:"भूमि गति",acceleration:"त्वरण X / Y / Z",
  latitude:"अक्षांश",longitude:"देशांतर",gpsHint:"ऑफलाइन नोड स्थिति (योजनाबद्ध)",
  signalRange:"तापमान रेंज",device:"डिवाइस",category:"श्रेणी",confidence:"विश्वास",trigger:"ट्रिगर",
  sensorNetwork:"IoT सेंसर नेटवर्क",sensorNetworkSub:"अंतिम पैकेट समय के आधार पर नोड स्थिति",
  nodeId:"नोड आईडी",nodeStatusCol:"स्थिति",lastSeen:"अंतिम बार देखा गया",
  packetMonitor:"पैकेट मॉनिटर और रिपोर्ट",localStorage:"स्थानीय CSV स्टोरेज सक्रिय है",
  latestPacket:"नवीनतम LoRa पैकेट",downloadCSV:"CSV रिपोर्ट डाउनलोड",clearCSV:"CSV साफ करें",
  footer:"फील्ड मॉनिटरिंग और प्रदर्शन के लिए बनाया गया"},

  te:{brand:"VAJRA కమాండ్ సెంటర్",subtitle:"ఆఫ్‌లైన్ LoRa విపత్తు పర్యవేక్షణ",
  offlineActive:"ఆఫ్‌లైన్ ఆపరేషన్ యాక్టివ్",heroTitle:"రియల్-టైమ్ విపత్తు పర్యవేక్షణ",
  heroDesc:"ఇంటర్నెట్ లేకుండా LoRa ద్వారా అనేక విపత్తు సెన్సార్ నోడ్లను పర్యవేక్షించే స్థానిక వ్యవస్థ.",
  systemStatus:"సిస్టమ్ స్థితి",packets:"స్వీకరించిన ప్యాకెట్లు",uptime:"అప్‌టైమ్",
  alertCenter:"రియల్-టైమ్ అలర్ట్ సెంటర్",alertCenterSub:"ఇటీవలి ఈవెంట్లు మొదట",
  sensorOverview:"బహుళ-విపత్తు డాష్‌బోర్డ్",fireNode:"ఫైర్ నోడ్",waterNode:"నీరు / వరద నోడ్",
  soilNode:"మట్టి / మోషన్ నోడ్",gpsNode:"GPS స్థానం",camNode:"కెమెరా నోడ్",
  flame:"ఫ్లేమ్ సెన్సార్",temperature:"ఉష్ణోగ్రత",humidity:"తేమ",rain:"వర్షం సెన్సార్",
  soilWater:"మట్టి నీరు",distance:"నీటి దూరం",pressure:"పీడనం",
  waterLevel:"నీటి స్థాయి / పరిధి",soilMoisture:"మట్టి తేమ",soilTemp:"మట్టి ఉష్ణోగ్రత",
  soilHumidity:"మట్టి తేమ",motion:"భూమి కదలిక",acceleration:"త్వరణం X / Y / Z",
  latitude:"అక్షాంశం",longitude:"రేఖాంశం",gpsHint:"ఆఫ్‌లైన్ నోడ్ స్థానం (స్కీమాటిక్)",
  signalRange:"ఉష్ణోగ్రత పరిధి",device:"పరికరం",category:"వర్గం",confidence:"నమ్మకం",trigger:"ట్రిగ్గర్",
  sensorNetwork:"IoT సెన్సార్ నెట్‌వర్క్",sensorNetworkSub:"చివరి ప్యాకెట్ సమయం ఆధారంగా నోడ్ స్థితి",
  nodeId:"నోడ్ ఐడీ",nodeStatusCol:"స్థితి",lastSeen:"చివరిసారి కనిపించింది",
  packetMonitor:"ప్యాకెట్ మానిటర్ & నివేదికలు",localStorage:"లోకల్ CSV స్టోరేజ్ యాక్టివ్",
  latestPacket:"తాజా LoRa ప్యాకెట్",downloadCSV:"CSV నివేదిక డౌన్‌లోడ్",clearCSV:"CSV క్లియర్",
  footer:"ఫీల్డ్ మానిటరింగ్ మరియు ప్రదర్శన కోసం రూపొందించబడింది"},

  ml:{brand:"VAJRA കമാൻഡ് സെന്റർ",subtitle:"ഓഫ്‌ലൈൻ LoRa ദുരന്ത നിരീക്ഷണം",
  offlineActive:"ഓഫ്‌ലൈൻ പ്രവർത്തനം സജീവം",heroTitle:"തത്സമയ ദുരന്ത നിരീക്ഷണം",
  heroDesc:"ഇന്റർനെറ്റ് ഇല്ലാതെ LoRa വഴി നിരവധി ദുരന്ത സെൻസർ നോഡുകൾ നിരീക്ഷിക്കുന്ന ലോക്കൽ സംവിധാനം.",
  systemStatus:"സിസ്റ്റം നില",packets:"ലഭിച്ച പാക്കറ്റുകൾ",uptime:"അപ്‌ടൈം",
  alertCenter:"തത്സമയ അലേർട്ട് സെന്റർ",alertCenterSub:"ഏറ്റവും പുതിയവ ആദ്യം",
  sensorOverview:"മൾട്ടി-ഹസാർഡ് ഡാഷ്‌ബോർഡ്",fireNode:"ഫയർ നോഡ്",waterNode:"വാട്ടർ / ഫ്ലഡ് നോഡ്",
  soilNode:"സോയിൽ / മോഷൻ നോഡ്",gpsNode:"GPS സ്ഥാനം",camNode:"ക്യാമറ നോഡ്",
  flame:"ഫ്ലെയിം സെൻസർ",temperature:"താപനില",humidity:"ഈർപ്പം",rain:"മഴ സെൻസർ",
  soilWater:"മണ്ണിലെ ജലം",distance:"ജല ദൂരം",pressure:"മർദ്ദം",
  waterLevel:"ജലനില / പരിധി",soilMoisture:"മണ്ണിലെ ഈർപ്പം",soilTemp:"മണ്ണിന്റെ താപനില",
  soilHumidity:"മണ്ണിന്റെ ഈർപ്പം",motion:"ഭൂചലനം",acceleration:"ആക്സിലറേഷൻ X / Y / Z",
  latitude:"അക്ഷാംശം",longitude:"രേഖാംശം",gpsHint:"ഓഫ്‌ലൈൻ നോഡ് സ്ഥാനം (സ്കീമാറ്റിക്)",
  signalRange:"താപനില പരിധി",device:"ഉപകരണം",category:"വിഭാഗം",confidence:"വിശ്വാസ്യത",trigger:"ട്രിഗ്ഗർ",
  sensorNetwork:"IoT സെൻസർ നെറ്റ്‌വർക്ക്",sensorNetworkSub:"അവസാന പാക്കറ്റ് സമയം അടിസ്ഥാനമാക്കി നില",
  nodeId:"നോഡ് ഐഡി",nodeStatusCol:"നില",lastSeen:"അവസാനം കണ്ടത്",
  packetMonitor:"പാക്കറ്റ് മോണിറ്റർ & റിപ്പോർട്ടുകൾ",localStorage:"ലോക്കൽ CSV സ്റ്റോറേജ് സജീവം",
  latestPacket:"ഏറ്റവും പുതിയ LoRa പാക്കറ്റ്",downloadCSV:"CSV റിപ്പോർട്ട് ഡൗൺലോഡ്",clearCSV:"CSV ക്ലിയർ",
  footer:"ഫീൽഡ് നിരീക്ഷണത്തിനും പ്രദർശനത്തിനുമായി രൂപകൽപ്പന ചെയ്തത്"},

  kn:{brand:"VAJRA ಕಮಾಂಡ್ ಸೆಂಟರ್",subtitle:"ಆಫ್‌ಲೈನ್ LoRa ವಿಪತ್ತು ಮೇಲ್ವಿಚಾರಣೆ",
  offlineActive:"ಆಫ್‌ಲೈನ್ ಕಾರ್ಯಾಚರಣೆ ಸಕ್ರಿಯ",heroTitle:"ರಿಯಲ್-ಟೈಮ್ ವಿಪತ್ತು ಮೇಲ್ವಿಚಾರಣೆ",
  heroDesc:"ಇಂಟರ್ನೆಟ್ ಇಲ್ಲದೆ LoRa ಮೂಲಕ ಬಹು-ಅಪಾಯ ಸೆನ್ಸರ್ ನೋಡ್‌ಗಳನ್ನು ಮೇಲ್ವಿಚಾರಣೆ ಮಾಡುವ ಸ್ಥಳೀಯ ವ್ಯವಸ್ಥೆ.",
  systemStatus:"ಸಿಸ್ಟಮ್ ಸ್ಥಿತಿ",packets:"ಸ್ವೀಕರಿಸಿದ ಪ್ಯಾಕೆಟ್‌ಗಳು",uptime:"ಅಪ್‌ಟೈಮ್",
  alertCenter:"ರಿಯಲ್-ಟೈಮ್ ಅಲರ್ಟ್ ಸೆಂಟರ್",alertCenterSub:"ಇತ್ತೀಚಿನ ಘಟನೆಗಳು ಮೊದಲು",
  sensorOverview:"ಬಹು-ಅಪಾಯ ಡ್ಯಾಶ್‌ಬೋರ್ಡ್",fireNode:"ಫೈರ್ ನೋಡ್",waterNode:"ನೀರು / ಪ್ರವಾಹ ನೋಡ್",
  soilNode:"ಮಣ್ಣು / ಚಲನೆ ನೋಡ್",gpsNode:"GPS ಸ್ಥಳ",camNode:"ಕ್ಯಾಮೆರಾ ನೋಡ್",
  flame:"ಫ್ಲೇಮ್ ಸೆನ್ಸರ್",temperature:"ತಾಪಮಾನ",humidity:"ಆರ್ದ್ರತೆ",rain:"ಮಳೆ ಸೆನ್ಸರ್",
  soilWater:"ಮಣ್ಣಿನ ನೀರು",distance:"ನೀರಿನ ದೂರ",pressure:"ಒತ್ತಡ",
  waterLevel:"ನೀರಿನ ಮಟ್ಟ / ವ್ಯಾಪ್ತಿ",soilMoisture:"ಮಣ್ಣಿನ ತೇವಾಂಶ",soilTemp:"ಮಣ್ಣಿನ ತಾಪಮಾನ",
  soilHumidity:"ಮಣ್ಣಿನ ಆರ್ದ್ರತೆ",motion:"ನೆಲದ ಚಲನೆ",acceleration:"ವೇಗವರ್ಧನೆ X / Y / Z",
  latitude:"ಅಕ್ಷಾಂಶ",longitude:"ರೇಖಾಂಶ",gpsHint:"ಆಫ್‌ಲೈನ್ ನೋಡ್ ಸ್ಥಾನ (ಸ್ಕೀಮ್ಯಾಟಿಕ್)",
  signalRange:"ತಾಪಮಾನ ವ್ಯಾಪ್ತಿ",device:"ಸಾಧನ",category:"ವರ್ಗ",confidence:"ವಿಶ್ವಾಸ",trigger:"ಟ್ರಿಗ್ಗರ್",
  sensorNetwork:"IoT ಸೆನ್ಸರ್ ನೆಟ್‌ವರ್ಕ್",sensorNetworkSub:"ಕೊನೆಯ ಪ್ಯಾಕೆಟ್ ಸಮಯದ ಆಧಾರದ ಮೇಲೆ ನೋಡ್ ಸ್ಥಿತಿ",
  nodeId:"ನೋಡ್ ಐಡಿ",nodeStatusCol:"ಸ್ಥಿತಿ",lastSeen:"ಕೊನೆಯದಾಗಿ ಕಂಡಿದ್ದು",
  packetMonitor:"ಪ್ಯಾಕೆಟ್ ಮಾನಿಟರ್ ಮತ್ತು ವರದಿಗಳು",localStorage:"ಸ್ಥಳೀಯ CSV ಸಂಗ್ರಹಣೆ ಸಕ್ರಿಯ",
  latestPacket:"ಇತ್ತೀಚಿನ LoRa ಪ್ಯಾಕೆಟ್",downloadCSV:"CSV ವರದಿ ಡೌನ್‌ಲೋಡ್",clearCSV:"CSV ತೆರವುಗೊಳಿಸಿ",
  footer:"ಫೀಲ್ಡ್ ಮೇಲ್ವಿಚಾರಣೆ ಮತ್ತು ಪ್ರದರ್ಶನಕ್ಕಾಗಿ ವಿನ್ಯಾಸಗೊಳಿಸಲಾಗಿದೆ"}
};

function changeLanguage(){
  const lang=document.getElementById("language").value;
  localStorage.setItem("vajraLanguage",lang);
  document.querySelectorAll("[data-i18n]").forEach(el=>{
    const key=el.getAttribute("data-i18n");
    if(translations[lang] && translations[lang][key]) el.textContent=translations[lang][key];
  });
}

function setText(id,value){const el=document.getElementById(id); if(el) el.textContent=value;}
function numberValue(v){const n=parseFloat(v); return isNaN(n)?null:n;}

function setRange(id,textId,value,maxValue){
  const n=numberValue(value);
  if(n===null){setText(id,"0%");setText(textId,"--");return;}
  let percent=(n/maxValue)*100;
  if(percent<0)percent=0; if(percent>100)percent=100;
  document.getElementById(id).style.width=percent+"%";
  setText(textId,Math.round(percent)+"%");
}

function drawSpark(canvasId, values, color){
  const canvas=document.getElementById(canvasId);
  if(!canvas) return;
  canvas.width=canvas.clientWidth;
  canvas.height=44;
  const ctx=canvas.getContext('2d');
  ctx.clearRect(0,0,canvas.width,canvas.height);
  const nums=values.map(numberValue).filter(v=>v!==null);
  if(nums.length<2) return;
  const max=Math.max(...nums), min=Math.min(...nums);
  const range=(max-min)||1;
  ctx.beginPath();
  ctx.strokeStyle=color; ctx.lineWidth=2;
  nums.forEach((v,i)=>{
    const x=(i/(nums.length-1))*canvas.width;
    const y=canvas.height-((v-min)/range)*canvas.height;
    if(i===0) ctx.moveTo(x,y); else ctx.lineTo(x,y);
  });
  ctx.stroke();
}

function nodeBadge(id, lastSeenSec){
  const el=document.getElementById(id);
  if(!el) return;
  if(lastSeenSec===null){el.textContent="--";el.className="nodeStatus stale";return;}
  const online = lastSeenSec < 60;
  el.textContent = online ? "ONLINE" : "STALE";
  el.className = "nodeStatus " + (online ? "online" : "stale");
}

function renderAlerts(list){
  const el=document.getElementById("alertList");
  el.innerHTML="";
  if(!list || list.length===0){
    el.innerHTML="<div class='alertRow'><span>No alerts yet.</span></div>";
    return;
  }
  list.forEach(a=>{
    const row=document.createElement("div");
    row.className="alertRow " + (a.level||"");
    row.innerHTML="<span>"+a.text+"</span><span class='t'>"+a.time+"</span>";
    el.appendChild(row);
  });
}

function renderNetTable(rows){
  const body=document.getElementById("netTableBody");
  body.innerHTML="";
  rows.forEach(r=>{
    const tr=document.createElement("tr");
    const statusClass = r.online ? "online" : "stale";
    tr.innerHTML = "<td>"+r.name+"</td>"+
      "<td><span class='nodeStatus "+statusClass+"'>"+(r.online?"ONLINE":"STALE")+"</span></td>"+
      "<td>"+r.lastSeen+"</td>";
    body.appendChild(tr);
  });
}

function updateDashboard(d){
  setText("packetCount",d.packetCount);
  setText("rssi",d.rssi+" dBm");
  setText("snr",d.snr+" dB");
  setText("uptime",d.uptime);
  setText("lastUpdate",d.uptime);

  setText("alertTitle",d.alertTitle);
  setText("alertDesc",d.alertDesc);
  document.getElementById("statusPanel").className = "statusPanel " + (d.alertLevel||"normal");

  setText("flame",d.flame); setText("mq2",d.mq2);
  setText("fireTemp",d.fireTemp); setText("fireHum",d.fireHum);

  setText("rain",d.rain); setText("waterSoil",d.waterSoil);
  setText("distance",d.distance); setText("pressure",d.pressure);

  setText("soilMoist",d.soilMoist); setText("soilTemp",d.soilTemp); setText("soilHum",d.soilHum);

  setText("lat",d.lat); setText("lng",d.lng);

  setText("imgDevice",d.imgDevice); setText("imgCategory",d.imgCategory);
  setText("imgConfidence",d.imgConfidence+"%"); setText("imgTrigger",d.imgTrigger);

  setText("rawPacket",d.rawPacket);

  const a=(d.accel||"").split(",");
  setText("ax",a[0]?a[0].trim():"--");
  setText("ay",a[1]?a[1].trim():"--");
  setText("az",a[2]?a[2].trim():"--");

  const ax=numberValue(a[0]), ay=numberValue(a[1]), az=numberValue(a[2]);
  if(ax!==null||ay!==null||az!==null){
    const total=Math.sqrt((ax||0)**2+(ay||0)**2+(az||0)**2);
    setText("motion",total.toFixed(2)+" g");
  } else setText("motion","--");

  setRange("fireRange","fireRangeText",d.fireTemp,100);
  setRange("waterRange","waterRangeText",d.distance,200);

  drawSpark("fireSpark", d.trendFire, "#c0152b");
  drawSpark("waterSpark", d.trendWater, "#1f6fb2");
  drawSpark("soilSpark", d.trendSoil, "#1c8a4b");

  nodeBadge("fireStatus", d.lastSeenFire);
  nodeBadge("waterStatus", d.lastSeenWater);
  nodeBadge("soilStatus", d.lastSeenSoil);
  nodeBadge("gpsStatus", d.lastSeenGps);
  nodeBadge("camStatus", d.lastSeenImg);

  renderAlerts(d.alerts);

  renderNetTable([
    {name:"FIRE-01", online:d.lastSeenFire!==null && d.lastSeenFire<60, lastSeen: d.lastSeenFire===null?"--":d.lastSeenFire+"s ago"},
    {name:"WATER-01", online:d.lastSeenWater!==null && d.lastSeenWater<60, lastSeen: d.lastSeenWater===null?"--":d.lastSeenWater+"s ago"},
    {name:"SOIL-01", online:d.lastSeenSoil!==null && d.lastSeenSoil<60, lastSeen: d.lastSeenSoil===null?"--":d.lastSeenSoil+"s ago"},
    {name:"GPS-01", online:d.lastSeenGps!==null && d.lastSeenGps<60, lastSeen: d.lastSeenGps===null?"--":d.lastSeenGps+"s ago"},
    {name:"CAMNODE-01", online:d.lastSeenImg!==null && d.lastSeenImg<60, lastSeen: d.lastSeenImg===null?"--":d.lastSeenImg+"s ago"}
  ]);
}

async function refreshData(){
  try{
    const response=await fetch("/data?x="+Date.now());
    const data=await response.json();
    updateDashboard(data);
  }catch(e){ console.log("Waiting for ESP32 data..."); }
}

function downloadCSV(){ window.location.href="/download.csv"; }
async function clearCSV(){
  if(!confirm("Clear stored CSV data?")) return;
  try{ await fetch("/clear.csv"); alert("CSV storage cleared."); }
  catch(e){ alert("Unable to clear CSV."); }
}

const savedLanguage=localStorage.getItem("vajraLanguage")||"en";
document.getElementById("language").value=savedLanguage;
changeLanguage();

refreshData();
setInterval(refreshData,3000);
</script>

</body>
</html>
)rawliteral";

// ========================= JSON Escape ==========================

String jsonEscape(String value)
{
  value.replace("\\", "\\\\");
  value.replace("\"", "\\\"");
  value.replace("\r", "");
  value.replace("\n", "\\n");
  return value;
}

// ========================= Uptime ================================

String getUptime()
{
  unsigned long sec = millis() / 1000UL;
  unsigned long days = sec / 86400UL; sec %= 86400UL;
  unsigned long hours = sec / 3600UL; sec %= 3600UL;
  unsigned long minutes = sec / 60UL; sec %= 60UL;

  char buffer[40];
  if (days > 0)
    snprintf(buffer, sizeof(buffer), "%lud %02lu:%02lu:%02lu", days, hours, minutes, sec);
  else
    snprintf(buffer, sizeof(buffer), "%02lu:%02lu:%02lu", hours, minutes, sec);

  return String(buffer);
}

// ========================= CSV Logging ===========================

void logCSV(String node, String packet)
{
  File file = LittleFS.open("/sensor_log.csv", FILE_APPEND);
  if (!file) { Serial.println("CSV ERROR: Cannot open sensor_log.csv"); return; }

  String line;
  line += String(millis()); line += ",";
  line += node; line += ",";
  line += rssiVal; line += ",";
  line += snrVal; line += ",";
  line += "\""; line += packet; line += "\"\n";

  file.print(line);
  file.close();
}

// ========================= Root Page =============================

void handleRoot()
{
  server.send_P(200, "text/html", WEB_PAGE);
}

// ========================= JSON Data =============================

long secondsSince(unsigned long lastSeen)
{
  if (lastSeen == 0) return -1; // never seen
  return (millis() - lastSeen) / 1000UL;
}

void handleData()
{
  String json = "{";

  json += "\"packetCount\":" + String(packetCount) + ",";
  json += "\"rssi\":\"" + jsonEscape(rssiVal) + "\",";
  json += "\"snr\":\"" + jsonEscape(snrVal) + "\",";
  json += "\"uptime\":\"" + jsonEscape(getUptime()) + "\",";

  json += "\"alertTitle\":\"" + jsonEscape(priorityAlertTitle) + "\",";
  json += "\"alertDesc\":\"" + jsonEscape(priorityAlertDesc) + "\",";
  json += "\"alertLevel\":\"" + jsonEscape(alertLevel) + "\",";

  json += "\"flame\":\"" + jsonEscape(valFlame) + "\",";
  json += "\"mq2\":\"" + jsonEscape(valMq2) + "\",";
  json += "\"fireTemp\":\"" + jsonEscape(valFireTemp) + "\",";
  json += "\"fireHum\":\"" + jsonEscape(valFireHum) + "\",";

  json += "\"rain\":\"" + jsonEscape(valRain) + "\",";
  json += "\"waterSoil\":\"" + jsonEscape(valWaterSoil) + "\",";
  json += "\"distance\":\"" + jsonEscape(valDistance) + "\",";
  json += "\"pressure\":\"" + jsonEscape(valPressure) + "\",";

  json += "\"soilMoist\":\"" + jsonEscape(valSoilMoist) + "\",";
  json += "\"soilTemp\":\"" + jsonEscape(valSoilTemp) + "\",";
  json += "\"soilHum\":\"" + jsonEscape(valSoilHum) + "\",";
  json += "\"accel\":\"" + jsonEscape(valAccel) + "\",";

  json += "\"lat\":\"" + jsonEscape(valLat) + "\",";
  json += "\"lng\":\"" + jsonEscape(valLng) + "\",";

  json += "\"imgDevice\":\"" + jsonEscape(valImgDevice) + "\",";
  json += "\"imgCategory\":\"" + jsonEscape(valImgCategory) + "\",";
  json += "\"imgConfidence\":\"" + jsonEscape(valImgConfidence) + "\",";
  json += "\"imgTrigger\":\"" + jsonEscape(valImgTrigger) + "\",";

  json += "\"rawPacket\":\"" + jsonEscape(rawPacketData) + "\",";

  // Last-seen seconds per node (-1 => never seen => shown as "--")
  long lsFire  = secondsSince(lastSeenFire);
  long lsWater = secondsSince(lastSeenWater);
  long lsSoil  = secondsSince(lastSeenSoil);
  long lsGPS   = secondsSince(lastSeenGPS);
  long lsImg   = secondsSince(lastSeenImg);

  json += "\"lastSeenFire\":" + String(lsFire < 0 ? -1 : lsFire) + ",";
  json += "\"lastSeenWater\":" + String(lsWater < 0 ? -1 : lsWater) + ",";
  json += "\"lastSeenSoil\":" + String(lsSoil < 0 ? -1 : lsSoil) + ",";
  json += "\"lastSeenGps\":" + String(lsGPS < 0 ? -1 : lsGPS) + ",";
  json += "\"lastSeenImg\":" + String(lsImg < 0 ? -1 : lsImg) + ",";

  // Trend arrays (sparklines)
  json += "\"trendFire\":[";
  for (int i = 0; i < TREND_POINTS; i++) { json += String(trendFire[i], 1); if (i < TREND_POINTS - 1) json += ","; }
  json += "],";

  json += "\"trendWater\":[";
  for (int i = 0; i < TREND_POINTS; i++) { json += String(trendWater[i], 1); if (i < TREND_POINTS - 1) json += ","; }
  json += "],";

  json += "\"trendSoil\":[";
  for (int i = 0; i < TREND_POINTS; i++) { json += String(trendSoil[i], 1); if (i < TREND_POINTS - 1) json += ","; }
  json += "],";

  // Alert log
  json += "\"alerts\":[";
  int shown = 0;
  for (int i = 0; i < alertLogCount; i++)
  {
    int idx = (alertLogHead - 1 - i + ALERT_LOG_SIZE) % ALERT_LOG_SIZE;
    if (shown > 0) json += ",";
    json += "{\"text\":\"" + jsonEscape(alertLogText[idx]) + "\",";
    json += "\"time\":\"" + jsonEscape(alertLogTime[idx]) + "\",";
    json += "\"level\":\"\"}";
    shown++;
  }
  json += "]";

  json += "}";

  server.send(200, "application/json", json);
}

// ========================= CSV Download ==========================

void handleCSV()
{
  if (!LittleFS.exists("/sensor_log.csv"))
  {
    File newFile = LittleFS.open("/sensor_log.csv", FILE_WRITE);
    if (newFile) { newFile.println("Millis,Node,RSSI,SNR,RawPacket"); newFile.close(); }
  }

  File file = LittleFS.open("/sensor_log.csv", FILE_READ);
  if (!file) { server.send(500, "text/plain", "CSV file unavailable"); return; }

  server.sendHeader("Content-Disposition", "attachment; filename=vajra_sensor_log.csv");
  server.streamFile(file, "text/csv");
  file.close();
}

// ========================= Clear CSV =============================

void handleClearCSV()
{
  if (LittleFS.exists("/sensor_log.csv")) LittleFS.remove("/sensor_log.csv");

  File file = LittleFS.open("/sensor_log.csv", FILE_WRITE);
  if (file) { file.println("Millis,Node,RSSI,SNR,RawPacket"); file.close(); }

  server.send(200, "text/plain", "CSV cleared");
}

// ========================= SETUP ================================

void setup()
{
  Serial.begin(115200);

  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  delay(1000);

  Serial.println();
  Serial.println("================================================");
  Serial.println("     VAJRA - MULTI-HAZARD LoRa CENTRAL NODE");
  Serial.println("================================================");

  if (!LittleFS.begin(true))
  {
    Serial.println("ERROR: LittleFS initialization failed!");
  }
  else
  {
    Serial.println("LittleFS initialized.");
    if (!LittleFS.exists("/sensor_log.csv"))
    {
      File file = LittleFS.open("/sensor_log.csv", FILE_WRITE);
      if (file) { file.println("Millis,Node,RSSI,SNR,RawPacket"); file.close(); Serial.println("CSV file created."); }
    }
  }

  WiFi.mode(WIFI_AP);
  bool apOK = WiFi.softAP(AP_SSID, AP_PASSWORD);

  if (apOK)
  {
    Serial.println("Access Point Started.");
    Serial.print("SSID: "); Serial.println(AP_SSID);
    Serial.print("IP Address: "); Serial.println(WiFi.softAPIP());
  }
  else
  {
    Serial.println("ERROR: Access Point failed!");
  }

  server.on("/", HTTP_GET, handleRoot);
  server.on("/data", HTTP_GET, handleData);
  server.on("/download.csv", HTTP_GET, handleCSV);
  server.on("/clear.csv", HTTP_GET, handleClearCSV);
  server.begin();

  Serial.println("Web Server Started.");

  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_SS);
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);

  if (!LoRa.begin(LORA_FREQUENCY))
  {
    Serial.println("ERROR: LoRa initialization failed!");
    while (true) { delay(1000); }
  }

  LoRa.setSpreadingFactor(7);
  LoRa.setSignalBandwidth(125E3);
  LoRa.setCodingRate4(5);
  LoRa.setSyncWord(0x12);
  LoRa.enableCrc();

  Serial.println("LoRa initialized successfully (433 MHz).");
  Serial.println("VAJRA CENTRAL NODE READY.");
  Serial.println("Open: http://192.168.4.1");
  Serial.println("================================================");

  pushAlert("System started, waiting for sensor packets");
}

// ========================= LOOP =================================

void loop()
{
  server.handleClient();
  updateCentralBuzzer();

  int packetSize = LoRa.parsePacket();
  if (packetSize == 0) return;

  String packet = "";
  while (LoRa.available()) packet += (char)LoRa.read();
  packet.trim();

  rssiVal = String(LoRa.packetRssi());
  snrVal = String(LoRa.packetSnr());
  rawPacketData = packet;
  packetCount++;

  Serial.println();
  Serial.println("************************************************");
  Serial.println("                PACKET RECEIVED");
  Serial.println("************************************************");
  Serial.print("Packet Size : "); Serial.print(packetSize); Serial.println(" bytes");
  Serial.print("RSSI        : "); Serial.print(LoRa.packetRssi()); Serial.println(" dBm");
  Serial.print("SNR         : "); Serial.print(LoRa.packetSnr()); Serial.println(" dB");
  Serial.print("RAW DATA    : "); Serial.println(packet);
  Serial.println("------------------------------------------------");

  if (packet.startsWith("FIRE,"))
  {
    lastNode = "FIRE"; lastSeenFire = millis();
    receiveFire(packet); logCSV("FIRE", packet);
  }
  else if (packet.startsWith("WATER,"))
  {
    lastNode = "WATER"; lastSeenWater = millis();
    receiveWater(packet); logCSV("WATER", packet);
  }
  else if (packet.startsWith("SOIL,"))
  {
    lastNode = "SOIL"; lastSeenSoil = millis();
    receiveSoil(packet); logCSV("SOIL", packet);
  }
  else if (packet.startsWith("GPS,"))
  {
    lastNode = "GPS"; lastSeenGPS = millis();
    receiveGPS(packet); logCSV("GPS", packet);
  }
  else if (packet.startsWith("IMG,"))
  {
    lastNode = "CAMERA"; lastSeenImg = millis();
    receiveImage(packet); logCSV("IMG", packet);
  }
  else
  {
    lastNode = "UNKNOWN";
    priorityAlertTitle = "UNKNOWN PACKET";
    priorityAlertDesc = "A packet was received, but its node type was not recognized.";
    alertLevel = "normal";
    pushAlert("Unknown packet received");
    logCSV("UNKNOWN", packet);
    Serial.println("WARNING: Unknown packet received.");
  }

  // Update the shared trend buffers on every packet (uses latest known
  // values for each hazard, whichever node just reported)
  pushTrend(valFireTemp.toFloat(), valDistance.toFloat(), valSoilMoist.toFloat());

  // Apply the newly received hazard state immediately.
  updateCentralBuzzer();

  Serial.println("************************************************");
}

// ========================= FIRE PARSER ===========================

void receiveFire(String packet)
{
  Serial.println("FIRE NODE DATA");
  packet.remove(0, 5);

  int c1 = packet.indexOf(','); if (c1 == -1) { Serial.println("Invalid FIRE packet."); return; }
  valFlame = packet.substring(0, c1); packet.remove(0, c1 + 1);

  int c2 = packet.indexOf(','); if (c2 == -1) { Serial.println("Invalid FIRE packet."); return; }
  valMq2 = packet.substring(0, c2); packet.remove(0, c2 + 1);

  int c3 = packet.indexOf(','); if (c3 == -1) { Serial.println("Invalid FIRE packet."); return; }
  valFireTemp = packet.substring(0, c3); packet.remove(0, c3 + 1);

  valFireHum = packet; valFireHum.trim();

  float flameF = valFlame.toFloat();
  float mq2F = valMq2.toFloat();
  float tempF = valFireTemp.toFloat();

  if (flameF > 800 || mq2F > 800)
  {
    priorityAlertTitle = "CRITICAL FIRE ALERT";
    priorityAlertDesc = "Flame or gas levels are critically high.";
    alertLevel = "critical";
    pushAlert("CRITICAL: Fire node flame/gas critical");
  }
  else if (flameF > 400 || mq2F > 500 || tempF > 50)
  {
    priorityAlertTitle = "FIRE WARNING";
    priorityAlertDesc = "Elevated flame, gas or temperature detected.";
    alertLevel = "warning";
    pushAlert("WARNING: Fire node elevated readings");
  }
  else
  {
    priorityAlertTitle = "SYSTEM STATUS: NORMAL";
    priorityAlertDesc = "Fire-node data received. Levels normal.";
    alertLevel = "normal";
  }

  Serial.println("------------- FIRE -------------");
  Serial.print("Flame       : "); Serial.println(valFlame);
  Serial.print("MQ2         : "); Serial.println(valMq2);
  Serial.print("Temperature : "); Serial.println(valFireTemp);
  Serial.print("Humidity    : "); Serial.println(valFireHum);
  Serial.println("--------------------------------");
}

// ========================= WATER PARSER ==========================

void receiveWater(String packet)
{
  Serial.println("WATER NODE DATA");
  packet.remove(0, 6);

  int c1 = packet.indexOf(','); if (c1 == -1) { Serial.println("Invalid WATER packet."); return; }
  valRain = packet.substring(0, c1); packet.remove(0, c1 + 1);

  int c2 = packet.indexOf(','); if (c2 == -1) { Serial.println("Invalid WATER packet."); return; }
  valWaterSoil = packet.substring(0, c2); packet.remove(0, c2 + 1);

  int c3 = packet.indexOf(','); if (c3 == -1) { Serial.println("Invalid WATER packet."); return; }
  valDistance = packet.substring(0, c3); packet.remove(0, c3 + 1);

  int c4 = packet.indexOf(','); if (c4 == -1) { Serial.println("Invalid WATER packet."); return; }
  packet.remove(0, c4 + 1); // temp field, not shown separately here

  int c5 = packet.indexOf(',');
  if (c5 == -1) { valPressure = packet; }
  else { packet.remove(0, c5 + 1); valPressure = packet; }

  valRain.trim(); valWaterSoil.trim(); valDistance.trim(); valPressure.trim();

  float distF = valDistance.toFloat();
  float rainF = valRain.toFloat();

  if (distF < 10 || rainF > 900)
  {
    priorityAlertTitle = "CRITICAL FLOOD ALERT";
    priorityAlertDesc = "Water level critically high / very heavy rain.";
    alertLevel = "critical";
    pushAlert("CRITICAL: Water node flood risk");
  }
  else if (distF < 25 || rainF > 600)
  {
    priorityAlertTitle = "FLOOD WARNING";
    priorityAlertDesc = "Rising water level or heavy rain detected.";
    alertLevel = "warning";
    pushAlert("WARNING: Water node rising levels");
  }
  else
  {
    priorityAlertTitle = "SYSTEM STATUS: NORMAL";
    priorityAlertDesc = "Water-node data received. Levels normal.";
    alertLevel = "normal";
  }

  Serial.println("------------ WATER ------------");
  Serial.print("Rain        : "); Serial.println(valRain);
  Serial.print("Soil Water  : "); Serial.println(valWaterSoil);
  Serial.print("Distance    : "); Serial.println(valDistance);
  Serial.print("Pressure    : "); Serial.println(valPressure);
  Serial.println("--------------------------------");
}

// ========================= SOIL PARSER ===========================

void receiveSoil(String packet)
{
  Serial.println("SOIL / MOTION NODE DATA");
  packet.remove(0, 5);

  int c1 = packet.indexOf(','); if (c1 == -1) { Serial.println("Invalid SOIL packet."); return; }
  valSoilMoist = packet.substring(0, c1); packet.remove(0, c1 + 1);

  int c2 = packet.indexOf(','); if (c2 == -1) { Serial.println("Invalid SOIL packet."); return; }
  valSoilTemp = packet.substring(0, c2); packet.remove(0, c2 + 1);

  int c3 = packet.indexOf(','); if (c3 == -1) { Serial.println("Invalid SOIL packet."); return; }
  valSoilHum = packet.substring(0, c3); packet.remove(0, c3 + 1);

  int c4 = packet.indexOf(','); if (c4 == -1) { Serial.println("Invalid SOIL packet."); return; }
  String ax = packet.substring(0, c4); packet.remove(0, c4 + 1);

  int c5 = packet.indexOf(','); if (c5 == -1) { Serial.println("Invalid SOIL packet."); return; }
  String ay = packet.substring(0, c5); packet.remove(0, c5 + 1);

  packet.trim();
  String az = packet;
  valAccel = ax + ", " + ay + ", " + az;

  float axF = ax.toFloat(), ayF = ay.toFloat(), azF = az.toFloat();
  float mag = sqrt(axF * axF + ayF * ayF + azF * azF);
  float moistF = valSoilMoist.toFloat();

  if (mag > 2.5 || moistF > 900)
  {
    priorityAlertTitle = "CRITICAL GROUND MOVEMENT";
    priorityAlertDesc = "Significant ground motion or saturated soil detected.";
    alertLevel = "critical";
    pushAlert("CRITICAL: Soil node ground movement");
  }
  else if (mag > 1.5 || moistF > 750)
  {
    priorityAlertTitle = "SOIL / MOTION WARNING";
    priorityAlertDesc = "Elevated ground motion or soil moisture.";
    alertLevel = "warning";
    pushAlert("WARNING: Soil node elevated readings");
  }
  else
  {
    priorityAlertTitle = "SYSTEM STATUS: NORMAL";
    priorityAlertDesc = "Soil and motion data received. Levels normal.";
    alertLevel = "normal";
  }

  Serial.println("--------- SOIL / MOTION ---------");
  Serial.print("Soil Moisture : "); Serial.println(valSoilMoist);
  Serial.print("Soil Temp     : "); Serial.println(valSoilTemp);
  Serial.print("Soil Humidity : "); Serial.println(valSoilHum);
  Serial.print("Acceleration  : "); Serial.println(valAccel);
  Serial.println("---------------------------------");
}

// ========================= GPS PARSER ============================

void receiveGPS(String packet)
{
  Serial.println("GPS NODE DATA");
  packet.remove(0, 4);

  int comma = packet.indexOf(','); if (comma == -1) { Serial.println("Invalid GPS packet."); return; }

  valLat = packet.substring(0, comma);
  valLng = packet.substring(comma + 1);
  valLat.trim(); valLng.trim();

  pushAlert("GPS location update received");

  Serial.println("------------- GPS -------------");
  Serial.print("Latitude  : "); Serial.println(valLat);
  Serial.print("Longitude : "); Serial.println(valLng);
  Serial.println("--------------------------------");
}

// ========================= CAMERA / IMAGE PARSER =================
//
// Node sends:
// IMG,device_id,image_number,image_bytes,lat,lng,category,confidence,trigger
//
void receiveImage(String packet)
{
  Serial.println("CAMERA / IMAGE NODE DATA");
  packet.remove(0, 4);

  int c1 = packet.indexOf(','); if (c1 == -1) return;
  valImgDevice = packet.substring(0, c1); packet.remove(0, c1 + 1);

  int c2 = packet.indexOf(','); if (c2 == -1) return;
  packet.remove(0, c2 + 1); // image number, not surfaced separately here

  int c3 = packet.indexOf(','); if (c3 == -1) return;
  packet.remove(0, c3 + 1); // image size, not surfaced separately here

  int c4 = packet.indexOf(','); if (c4 == -1) return;
  packet.remove(0, c4 + 1); // lat (camera node's own GPS - could add a card if desired)

  int c5 = packet.indexOf(','); if (c5 == -1) return;
  packet.remove(0, c5 + 1); // lng

  int c6 = packet.indexOf(','); if (c6 == -1) return;
  valImgCategory = packet.substring(0, c6); packet.remove(0, c6 + 1);

  int c7 = packet.indexOf(','); if (c7 == -1) return;
  valImgConfidence = packet.substring(0, c7); packet.remove(0, c7 + 1);

  packet.trim();
  valImgTrigger = packet;

  pushAlert("Camera capture: " + valImgCategory + " (" + valImgConfidence + "%)");

  Serial.println("--------- CAMERA / IMAGE ---------");
  Serial.print("Device     : "); Serial.println(valImgDevice);
  Serial.print("Category   : "); Serial.println(valImgCategory);
  Serial.print("Confidence : "); Serial.println(valImgConfidence);
  Serial.print("Trigger    : "); Serial.println(valImgTrigger);
  Serial.println("-----------------------------------");
}
