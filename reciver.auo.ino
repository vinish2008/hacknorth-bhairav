#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>

/*
  ================================================================
  MULTI-HAZARD LoRa CENTRAL NODE
  ESP32 + RA-02 / SX1278
  ---------------------------------------------------------------
  Features:
  - LoRa receiver
  - ESP32 offline Wi-Fi Access Point
  - Professional responsive dashboard
  - Live sensor cards
  - Visual range / level bars
  - Fire / Water / Soil / GPS sections
  - 5 Indian languages: English, Tamil, Hindi, Telugu, Malayalam
  - CSV logging in ESP32 LittleFS
  - Download CSV from dashboard
  - Clear CSV from dashboard
  - No external CSS / JS / CDN
  - LoRa packet format remains compatible with the original code
  ================================================================
*/

// ========================= Wi-Fi AP =============================

const char* AP_SSID = "LoRa_Central_Node";
const char* AP_PASSWORD = "password123";

WebServer server(80);

// ========================= LoRa =================================

#define LORA_FREQUENCY 868E6

#define LORA_SS    5
#define LORA_RST   14
#define LORA_DIO0  26

#define LORA_SCK   18
#define LORA_MISO  19
#define LORA_MOSI  23

// ========================= Dashboard Data =======================

String rawPacketData = "Waiting for sensor data...";
String rssiVal = "--";
String snrVal = "--";

String valFlame = "--";
String valMq2 = "--";
String valFireTemp = "--";
String valFireHum = "--";

String valRain = "--";
String valWaterSoil = "--";
String valDistance = "--";
String valPressure = "--";

String valSoilMoist = "--";
String valSoilTemp = "--";
String valSoilHum = "--";
String valAccel = "--";

String valLat = "--";
String valLng = "--";

String lastNode = "SYSTEM";
String lastUpdate = "Waiting...";

String priorityAlertTitle = "SYSTEM STATUS: NORMAL";
String priorityAlertDesc = "Central node is ready and waiting for sensor packets.";

unsigned long packetCount = 0;

// ========================= Forward Declarations =================

void receiveFire(String packet);
void receiveWater(String packet);
void receiveSoil(String packet);
void receiveGPS(String packet);

void handleRoot();
void handleData();
void handleCSV();
void handleClearCSV();

String jsonEscape(String value);
String getUptime();
void logCSV(String node, String packet);

// ========================= Professional Dashboard ===============

const char WEB_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1.0">
<title>Multi-Hazard Command Center</title>

<style>
:root{
  --bg:#07111f;
  --panel:#101d2f;
  --panel2:#14243a;
  --line:#263b55;
  --text:#edf5ff;
  --muted:#8fa4bc;
  --cyan:#27d8ff;
  --green:#32d583;
  --yellow:#ffc857;
  --red:#ff5d68;
  --blue:#5ea7ff;
  --purple:#b783ff;
}

*{box-sizing:border-box}

html,body{
  margin:0;
  padding:0;
  background:var(--bg);
  color:var(--text);
  font-family:Inter,Segoe UI,Roboto,Arial,sans-serif;
}

body{
  min-height:100vh;
  background:
    radial-gradient(circle at 15% 10%,rgba(39,216,255,.07),transparent 30%),
    radial-gradient(circle at 90% 20%,rgba(183,131,255,.06),transparent 28%),
    var(--bg);
}

button,select{font:inherit}

.topbar{
  position:sticky;
  top:0;
  z-index:20;
  backdrop-filter:blur(14px);
  background:rgba(7,17,31,.90);
  border-bottom:1px solid var(--line);
}

.nav{
  max-width:1250px;
  margin:auto;
  padding:15px 20px;
  display:flex;
  justify-content:space-between;
  align-items:center;
  gap:14px;
}

.brand{
  display:flex;
  align-items:center;
  gap:12px;
}

.logo{
  width:42px;
  height:42px;
  border-radius:12px;
  display:grid;
  place-items:center;
  color:#00131b;
  background:linear-gradient(135deg,#27d8ff,#32d583);
  font-weight:900;
  box-shadow:0 0 25px rgba(39,216,255,.18);
}

.brand h1{
  margin:0;
  font-size:18px;
  letter-spacing:.2px;
}

.brand small{
  color:var(--muted);
  font-size:11px;
}

.navright{
  display:flex;
  align-items:center;
  gap:9px;
}

select{
  color:var(--text);
  background:#102238;
  border:1px solid #2a4563;
  border-radius:9px;
  padding:9px 10px;
  outline:none;
}

.container{
  max-width:1250px;
  margin:auto;
  padding:24px 20px 45px;
}

.hero{
  display:grid;
  grid-template-columns:1.6fr .9fr;
  gap:16px;
  margin-bottom:18px;
}

.heroMain,.statusPanel{
  background:linear-gradient(145deg,#122238,#0d192a);
  border:1px solid var(--line);
  border-radius:18px;
  padding:24px;
  box-shadow:0 14px 35px rgba(0,0,0,.20);
}

.heroMain h2{
  margin:0 0 8px;
  font-size:29px;
  letter-spacing:-.5px;
}

.heroMain p{
  color:var(--muted);
  margin:0;
  line-height:1.55;
  font-size:14px;
}

.live{
  display:inline-flex;
  align-items:center;
  gap:8px;
  margin-top:18px;
  padding:8px 12px;
  border-radius:999px;
  background:rgba(50,213,131,.11);
  border:1px solid rgba(50,213,131,.3);
  color:#64e9a1;
  font-size:12px;
  font-weight:700;
}

.dot{
  width:8px;
  height:8px;
  background:var(--green);
  border-radius:50%;
  box-shadow:0 0 10px var(--green);
}

.statusPanel{
  display:flex;
  flex-direction:column;
  justify-content:center;
}

.statusLabel{
  color:var(--muted);
  font-size:11px;
  text-transform:uppercase;
  letter-spacing:1.5px;
}

.statusTitle{
  margin-top:8px;
  color:var(--green);
  font-size:21px;
  font-weight:800;
}

.statusDesc{
  color:#bdcad9;
  font-size:13px;
  line-height:1.45;
  margin-top:7px;
}

.metrics{
  display:grid;
  grid-template-columns:repeat(4,1fr);
  gap:12px;
  margin-bottom:18px;
}

.metric{
  background:var(--panel);
  border:1px solid var(--line);
  border-radius:14px;
  padding:16px;
}

.metricLabel{
  color:var(--muted);
  font-size:11px;
  text-transform:uppercase;
  letter-spacing:1px;
}

.metricValue{
  font-family:ui-monospace,SFMono-Regular,Consolas,monospace;
  color:var(--cyan);
  font-size:21px;
  font-weight:700;
  margin-top:7px;
}

.sectionTitle{
  display:flex;
  justify-content:space-between;
  align-items:end;
  margin:27px 0 11px;
}

.sectionTitle h3{
  margin:0;
  font-size:16px;
}

.sectionTitle span{
  color:var(--muted);
  font-size:11px;
}

.grid{
  display:grid;
  grid-template-columns:repeat(2,1fr);
  gap:15px;
}

.card{
  background:rgba(16,29,47,.96);
  border:1px solid var(--line);
  border-radius:16px;
  padding:18px;
  position:relative;
  overflow:hidden;
}

.card:before{
  content:"";
  position:absolute;
  left:0;
  top:0;
  bottom:0;
  width:3px;
  background:var(--accent);
}

.cardHead{
  display:flex;
  justify-content:space-between;
  align-items:center;
  margin-bottom:15px;
}

.cardHead h4{
  margin:0;
  font-size:15px;
}

.nodeTag{
  color:var(--muted);
  font-size:10px;
  border:1px solid var(--line);
  padding:5px 7px;
  border-radius:7px;
}

.fire{--accent:var(--red)}
.water{--accent:var(--blue)}
.soil{--accent:var(--green)}
.gps{--accent:var(--purple)}

.rows{
  display:grid;
  grid-template-columns:1fr 1fr;
  gap:10px;
}

.item{
  background:#0c1828;
  border:1px solid #1e334b;
  border-radius:10px;
  padding:11px;
}

.itemLabel{
  color:var(--muted);
  font-size:11px;
}

.itemValue{
  margin-top:5px;
  font-family:ui-monospace,SFMono-Regular,Consolas,monospace;
  color:var(--text);
  font-size:16px;
  font-weight:700;
  word-break:break-word;
}

.unit{
  color:var(--muted);
  font-size:10px;
  font-family:inherit;
}

.range{
  margin-top:12px;
}

.rangeTop{
  display:flex;
  justify-content:space-between;
  color:var(--muted);
  font-size:10px;
  margin-bottom:6px;
}

.track{
  height:7px;
  border-radius:99px;
  overflow:hidden;
  background:#0a1421;
  border:1px solid #20344b;
}

.fill{
  width:0%;
  height:100%;
  border-radius:99px;
  background:var(--accent);
  box-shadow:0 0 10px rgba(39,216,255,.25);
  transition:width .45s ease;
}

.accel{
  margin-top:12px;
}

.accelLine{
  display:grid;
  grid-template-columns:repeat(3,1fr);
  gap:7px;
}

.axis{
  background:#0c1828;
  border:1px solid #1e334b;
  border-radius:9px;
  text-align:center;
  padding:9px;
}

.axis b{
  display:block;
  color:var(--accent);
  font-size:10px;
}

.axis span{
  font-family:ui-monospace,SFMono-Regular,Consolas,monospace;
  font-size:13px;
}

.gpsBox{
  display:grid;
  grid-template-columns:1fr 1fr;
  gap:10px;
}

.mapHint{
  margin-top:11px;
  padding:11px;
  border:1px dashed #34506f;
  border-radius:10px;
  color:var(--muted);
  font-size:11px;
}

.raw{
  margin-top:18px;
  background:#07111f;
  border:1px solid var(--line);
  border-radius:13px;
  padding:14px;
}

.rawLabel{
  color:var(--muted);
  font-size:10px;
  text-transform:uppercase;
  letter-spacing:1px;
}

.rawText{
  margin-top:8px;
  color:#68e5a1;
  font-family:ui-monospace,SFMono-Regular,Consolas,monospace;
  font-size:12px;
  white-space:pre-wrap;
  word-break:break-all;
}

.actions{
  display:flex;
  gap:9px;
  flex-wrap:wrap;
  margin-top:13px;
}

.btn{
  border:1px solid #31506e;
  background:#102238;
  color:var(--text);
  border-radius:9px;
  padding:9px 12px;
  cursor:pointer;
  font-size:11px;
}

.btn:hover{
  border-color:var(--cyan);
}

.footer{
  margin-top:28px;
  padding-top:16px;
  border-top:1px solid var(--line);
  display:flex;
  justify-content:space-between;
  gap:12px;
  color:var(--muted);
  font-size:10px;
}

@media(max-width:850px){
  .hero{grid-template-columns:1fr}
  .metrics{grid-template-columns:repeat(2,1fr)}
}

@media(max-width:600px){
  .nav{padding:12px 14px}
  .container{padding:18px 13px 35px}
  .brand h1{font-size:14px}
  .heroMain h2{font-size:23px}
  .grid{grid-template-columns:1fr}
  .rows{grid-template-columns:1fr 1fr}
  .gpsBox{grid-template-columns:1fr}
  .footer{flex-direction:column}
}
</style>
</head>

<body>

<div class="topbar">
  <div class="nav">
    <div class="brand">
      <div class="logo">MH</div>
      <div>
        <h1 data-i18n="brand">Multi-Hazard Command Center</h1>
        <small data-i18n="subtitle">LoRa Central Monitoring System</small>
      </div>
    </div>

    <div class="navright">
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
      <p data-i18n="heroDesc">
        A local, offline monitoring interface for multi-hazard sensor nodes.
        Sensor packets are received through LoRa and displayed here without internet.
      </p>
      <div class="live">
        <span class="dot"></span>
        <span data-i18n="live">SYSTEM ONLINE • LIVE DATA</span>
      </div>
    </div>

    <div class="statusPanel">
      <div class="statusLabel" data-i18n="systemStatus">System Status</div>
      <div class="statusTitle" id="alertTitle">SYSTEM STATUS: NORMAL</div>
      <div class="statusDesc" id="alertDesc">Central node is ready.</div>
    </div>
  </div>

  <div class="metrics">
    <div class="metric">
      <div class="metricLabel" data-i18n="packets">Packets Received</div>
      <div class="metricValue" id="packetCount">0</div>
    </div>

    <div class="metric">
      <div class="metricLabel">RSSI</div>
      <div class="metricValue" id="rssi">--</div>
    </div>

    <div class="metric">
      <div class="metricLabel">SNR</div>
      <div class="metricValue" id="snr">--</div>
    </div>

    <div class="metric">
      <div class="metricLabel" data-i18n="lastNode">Last Node</div>
      <div class="metricValue" id="lastNode">SYSTEM</div>
    </div>
  </div>

  <div class="sectionTitle">
    <h3 data-i18n="sensorOverview">Sensor Overview</h3>
    <span id="lastUpdate">Waiting...</span>
  </div>

  <div class="grid">

    <!-- FIRE -->
    <section class="card fire">
      <div class="cardHead">
        <h4 data-i18n="fireNode">FIRE NODE</h4>
        <span class="nodeTag">NODE 01</span>
      </div>

      <div class="rows">
        <div class="item">
          <div class="itemLabel" data-i18n="flame">Flame Sensor</div>
          <div class="itemValue" id="flame">--</div>
        </div>

        <div class="item">
          <div class="itemLabel">MQ-2 Gas</div>
          <div class="itemValue" id="mq2">--</div>
        </div>

        <div class="item">
          <div class="itemLabel" data-i18n="temperature">Temperature</div>
          <div class="itemValue"><span id="fireTemp">--</span> <span class="unit">°C</span></div>
        </div>

        <div class="item">
          <div class="itemLabel" data-i18n="humidity">Humidity</div>
          <div class="itemValue"><span id="fireHum">--</span> <span class="unit">%</span></div>
        </div>
      </div>

      <div class="range">
        <div class="rangeTop">
          <span data-i18n="signalRange">Sensor Range</span>
          <span id="fireRangeText">--</span>
        </div>
        <div class="track"><div class="fill" id="fireRange"></div></div>
      </div>
    </section>

    <!-- WATER -->
    <section class="card water">
      <div class="cardHead">
        <h4 data-i18n="waterNode">WATER / FLOOD NODE</h4>
        <span class="nodeTag">NODE 02</span>
      </div>

      <div class="rows">
        <div class="item">
          <div class="itemLabel" data-i18n="rain">Rain Sensor</div>
          <div class="itemValue" id="rain">--</div>
        </div>

        <div class="item">
          <div class="itemLabel" data-i18n="soilWater">Soil Water</div>
          <div class="itemValue" id="waterSoil">--</div>
        </div>

        <div class="item">
          <div class="itemLabel" data-i18n="distance">Water Distance</div>
          <div class="itemValue"><span id="distance">--</span> <span class="unit">cm</span></div>
        </div>

        <div class="item">
          <div class="itemLabel" data-i18n="pressure">Pressure</div>
          <div class="itemValue"><span id="pressure">--</span> <span class="unit">hPa</span></div>
        </div>
      </div>

      <div class="range">
        <div class="rangeTop">
          <span data-i18n="waterLevel">Water Level / Range</span>
          <span id="waterRangeText">--</span>
        </div>
        <div class="track"><div class="fill" id="waterRange"></div></div>
      </div>
    </section>

    <!-- SOIL -->
    <section class="card soil">
      <div class="cardHead">
        <h4 data-i18n="soilNode">SOIL / MOTION NODE</h4>
        <span class="nodeTag">NODE 03</span>
      </div>

      <div class="rows">
        <div class="item">
          <div class="itemLabel" data-i18n="soilMoisture">Soil Moisture</div>
          <div class="itemValue" id="soilMoist">--</div>
        </div>

        <div class="item">
          <div class="itemLabel" data-i18n="soilTemp">Soil Temperature</div>
          <div class="itemValue"><span id="soilTemp">--</span> <span class="unit">°C</span></div>
        </div>

        <div class="item">
          <div class="itemLabel" data-i18n="soilHumidity">Soil Humidity</div>
          <div class="itemValue"><span id="soilHum">--</span> <span class="unit">%</span></div>
        </div>

        <div class="item">
          <div class="itemLabel" data-i18n="motion">Ground Motion</div>
          <div class="itemValue" id="motion">--</div>
        </div>
      </div>

      <div class="accel">
        <div class="rangeTop">
          <span data-i18n="acceleration">Acceleration X / Y / Z</span>
          <span>g</span>
        </div>

        <div class="accelLine">
          <div class="axis"><b>X</b><span id="ax">--</span></div>
          <div class="axis"><b>Y</b><span id="ay">--</span></div>
          <div class="axis"><b>Z</b><span id="az">--</span></div>
        </div>
      </div>
    </section>

    <!-- GPS -->
    <section class="card gps">
      <div class="cardHead">
        <h4 data-i18n="gpsNode">GPS LOCATION</h4>
        <span class="nodeTag">NODE 04</span>
      </div>

      <div class="gpsBox">
        <div class="item">
          <div class="itemLabel" data-i18n="latitude">Latitude</div>
          <div class="itemValue" id="lat">--</div>
        </div>

        <div class="item">
          <div class="itemLabel" data-i18n="longitude">Longitude</div>
          <div class="itemValue" id="lng">--</div>
        </div>
      </div>

      <div class="mapHint" data-i18n="gpsHint">
        GPS coordinates received from the remote node are shown here.
      </div>
    </section>

  </div>

  <div class="sectionTitle">
    <h3 data-i18n="packetMonitor">Packet Monitor</h3>
    <span data-i18n="localStorage">Local CSV storage enabled</span>
  </div>

  <div class="raw">
    <div class="rawLabel" data-i18n="latestPacket">Latest Raw LoRa Packet</div>
    <div class="rawText" id="rawPacket">Waiting for packet...</div>

    <div class="actions">
      <button class="btn" onclick="downloadCSV()" data-i18n="downloadCSV">Download CSV</button>
      <button class="btn" onclick="clearCSV()" data-i18n="clearCSV">Clear CSV</button>
    </div>
  </div>

  <div class="footer">
    <span>ESP32 • LoRa • Offline Command Interface</span>
    <span data-i18n="footer">Designed for field monitoring and demonstration</span>
  </div>

</main>

<script>
const translations = {
  en:{
    brand:"Multi-Hazard Command Center",
    subtitle:"LoRa Central Monitoring System",
    heroTitle:"Real-Time Disaster Intelligence",
    heroDesc:"A local, offline monitoring interface for multi-hazard sensor nodes. Sensor packets are received through LoRa and displayed here without internet.",
    live:"SYSTEM ONLINE • LIVE DATA",
    systemStatus:"System Status",
    packets:"Packets Received",
    lastNode:"Last Node",
    sensorOverview:"Sensor Overview",
    fireNode:"FIRE NODE",
    waterNode:"WATER / FLOOD NODE",
    soilNode:"SOIL / MOTION NODE",
    gpsNode:"GPS LOCATION",
    flame:"Flame Sensor",
    temperature:"Temperature",
    humidity:"Humidity",
    rain:"Rain Sensor",
    soilWater:"Soil Water",
    distance:"Water Distance",
    pressure:"Pressure",
    waterLevel:"Water Level / Range",
    soilMoisture:"Soil Moisture",
    soilTemp:"Soil Temperature",
    soilHumidity:"Soil Humidity",
    motion:"Ground Motion",
    acceleration:"Acceleration X / Y / Z",
    latitude:"Latitude",
    longitude:"Longitude",
    gpsHint:"GPS coordinates received from the remote node are shown here.",
    signalRange:"Sensor Range",
    packetMonitor:"Packet Monitor",
    localStorage:"Local CSV storage enabled",
    latestPacket:"Latest Raw LoRa Packet",
    downloadCSV:"Download CSV",
    clearCSV:"Clear CSV",
    footer:"Designed for field monitoring and demonstration"
  },

  ta:{
    brand:"பல அபாய கண்காணிப்பு மையம்",
    subtitle:"LoRa மத்திய கண்காணிப்பு அமைப்பு",
    heroTitle:"நேரடி பேரிடர் கண்காணிப்பு",
    heroDesc:"பல வகையான பேரிடர் சென்சார்களை இணையம் இல்லாமலேயே LoRa மூலம் கண்காணிக்கும் உள்ளூர் அமைப்பு.",
    live:"அமைப்பு இயங்குகிறது • நேரடி தரவு",
    systemStatus:"அமைப்பு நிலை",
    packets:"பெறப்பட்ட பாக்கெட்டுகள்",
    lastNode:"கடைசி நோட்",
    sensorOverview:"சென்சார் தகவல்",
    fireNode:"தீ நோட்",
    waterNode:"நீர் / வெள்ள நோட்",
    soilNode:"மண் / இயக்க நோட்",
    gpsNode:"GPS இருப்பிடம்",
    flame:"தீ சென்சார்",
    temperature:"வெப்பநிலை",
    humidity:"ஈரப்பதம்",
    rain:"மழை சென்சார்",
    soilWater:"மண் நீர்",
    distance:"நீர் தூரம்",
    pressure:"அழுத்தம்",
    waterLevel:"நீர் நிலை / வரம்பு",
    soilMoisture:"மண் ஈரப்பதம்",
    soilTemp:"மண் வெப்பநிலை",
    soilHumidity:"மண் ஈரப்பதம்",
    motion:"தரை இயக்கம்",
    acceleration:"முடுக்கம் X / Y / Z",
    latitude:"அட்சரேகை",
    longitude:"தீர்க்கரேகை",
    gpsHint:"தொலைநிலை நோடிலிருந்து பெறப்பட்ட GPS தகவல் இங்கே காட்டப்படும்.",
    signalRange:"சென்சார் வரம்பு",
    packetMonitor:"பாக்கெட் கண்காணிப்பு",
    localStorage:"உள்ளூர் CSV சேமிப்பு இயக்கத்தில் உள்ளது",
    latestPacket:"சமீபத்திய LoRa பாக்கெட்",
    downloadCSV:"CSV பதிவிறக்கம்",
    clearCSV:"CSV அழி",
    footer:"கள கண்காணிப்பு மற்றும் விளக்கத்திற்காக வடிவமைக்கப்பட்டது"
  },

  hi:{
    brand:"बहु-आपदा कमांड सेंटर",
    subtitle:"LoRa केंद्रीय निगरानी प्रणाली",
    heroTitle:"रीयल-टाइम आपदा निगरानी",
    heroDesc:"इंटरनेट के बिना LoRa के माध्यम से कई आपदा सेंसर नोड की निगरानी करने वाला स्थानीय सिस्टम।",
    live:"सिस्टम ऑनलाइन • लाइव डेटा",
    systemStatus:"सिस्टम स्थिति",
    packets:"प्राप्त पैकेट",
    lastNode:"अंतिम नोड",
    sensorOverview:"सेंसर जानकारी",
    fireNode:"फायर नोड",
    waterNode:"जल / बाढ़ नोड",
    soilNode:"मिट्टी / गति नोड",
    gpsNode:"GPS स्थान",
    flame:"फ्लेम सेंसर",
    temperature:"तापमान",
    humidity:"आर्द्रता",
    rain:"वर्षा सेंसर",
    soilWater:"मिट्टी का पानी",
    distance:"पानी की दूरी",
    pressure:"दबाव",
    waterLevel:"जल स्तर / रेंज",
    soilMoisture:"मिट्टी की नमी",
    soilTemp:"मिट्टी का तापमान",
    soilHumidity:"मिट्टी की आर्द्रता",
    motion:"भूमि गति",
    acceleration:"त्वरण X / Y / Z",
    latitude:"अक्षांश",
    longitude:"देशांतर",
    gpsHint:"रिमोट नोड से प्राप्त GPS निर्देशांक यहां दिखाए जाते हैं।",
    signalRange:"सेंसर रेंज",
    packetMonitor:"पैकेट मॉनिटर",
    localStorage:"स्थानीय CSV स्टोरेज सक्रिय है",
    latestPacket:"नवीनतम LoRa पैकेट",
    downloadCSV:"CSV डाउनलोड",
    clearCSV:"CSV साफ करें",
    footer:"फील्ड मॉनिटरिंग और प्रदर्शन के लिए बनाया गया"
  },

  te:{
    brand:"బహుళ విపత్తుల కమాండ్ సెంటర్",
    subtitle:"LoRa కేంద్ర పర్యవేక్షణ వ్యవస్థ",
    heroTitle:"రియల్-టైమ్ విపత్తు పర్యవేక్షణ",
    heroDesc:"ఇంటర్నెట్ లేకుండా LoRa ద్వారా అనేక విపత్తు సెన్సార్ నోడ్లను పర్యవేక్షించే స్థానిక వ్యవస్థ.",
    live:"సిస్టమ్ ఆన్‌లైన్ • లైవ్ డేటా",
    systemStatus:"సిస్టమ్ స్థితి",
    packets:"స్వీకరించిన ప్యాకెట్లు",
    lastNode:"చివరి నోడ్",
    sensorOverview:"సెన్సార్ సమాచారం",
    fireNode:"ఫైర్ నోడ్",
    waterNode:"నీరు / వరద నోడ్",
    soilNode:"మట్టి / మోషన్ నోడ్",
    gpsNode:"GPS స్థానం",
    flame:"ఫ్లేమ్ సెన్సార్",
    temperature:"ఉష్ణోగ్రత",
    humidity:"తేమ",
    rain:"వర్షం సెన్సార్",
    soilWater:"మట్టి నీరు",
    distance:"నీటి దూరం",
    pressure:"పీడనం",
    waterLevel:"నీటి స్థాయి / పరిధి",
    soilMoisture:"మట్టి తేమ",
    soilTemp:"మట్టి ఉష్ణోగ్రత",
    soilHumidity:"మట్టి తేమ",
    motion:"భూమి కదలిక",
    acceleration:"త్వరణం X / Y / Z",
    latitude:"అక్షాంశం",
    longitude:"రేఖాంశం",
    gpsHint:"రిమోట్ నోడ్ నుండి వచ్చిన GPS వివరాలు ఇక్కడ కనిపిస్తాయి.",
    signalRange:"సెన్సార్ పరిధి",
    packetMonitor:"ప్యాకెట్ మానిటర్",
    localStorage:"లోకల్ CSV స్టోరేజ్ యాక్టివ్",
    latestPacket:"తాజా LoRa ప్యాకెట్",
    downloadCSV:"CSV డౌన్‌లోడ్",
    clearCSV:"CSV క్లియర్",
    footer:"ఫీల్డ్ మానిటరింగ్ మరియు ప్రదర్శన కోసం రూపొందించబడింది"
  },

  ml:{
    brand:"മൾട്ടി-ഹസാർഡ് കമാൻഡ് സെന്റർ",
    subtitle:"LoRa കേന്ദ്ര നിരീക്ഷണ സംവിധാനം",
    heroTitle:"തത്സമയ ദുരന്ത നിരീക്ഷണം",
    heroDesc:"ഇന്റർനെറ്റ് ഇല്ലാതെ LoRa വഴി നിരവധി ദുരന്ത സെൻസർ നോഡുകൾ നിരീക്ഷിക്കുന്ന ലോക്കൽ സംവിധാനം.",
    live:"സിസ്റ്റം ഓൺലൈൻ • ലൈവ് ഡാറ്റ",
    systemStatus:"സിസ്റ്റം നില",
    packets:"ലഭിച്ച പാക്കറ്റുകൾ",
    lastNode:"അവസാന നോഡ്",
    sensorOverview:"സെൻസർ വിവരങ്ങൾ",
    fireNode:"ഫയർ നോഡ്",
    waterNode:"വാട്ടർ / ഫ്ലഡ് നോഡ്",
    soilNode:"സോയിൽ / മോഷൻ നോഡ്",
    gpsNode:"GPS സ്ഥാനം",
    flame:"ഫ്ലെയിം സെൻസർ",
    temperature:"താപനില",
    humidity:"ഈർപ്പം",
    rain:"മഴ സെൻസർ",
    soilWater:"മണ്ണിലെ ജലം",
    distance:"ജല ദൂരം",
    pressure:"മർദ്ദം",
    waterLevel:"ജലനില / പരിധി",
    soilMoisture:"മണ്ണിലെ ഈർപ്പം",
    soilTemp:"മണ്ണിന്റെ താപനില",
    soilHumidity:"മണ്ണിന്റെ ഈർപ്പം",
    motion:"ഭൂചലനം",
    acceleration:"ആക്സിലറേഷൻ X / Y / Z",
    latitude:"അക്ഷാംശം",
    longitude:"രേഖാംശം",
    gpsHint:"റിമോട്ട് നോഡിൽ നിന്ന് ലഭിച്ച GPS വിവരങ്ങൾ ഇവിടെ കാണിക്കും.",
    signalRange:"സെൻസർ പരിധി",
    packetMonitor:"പാക്കറ്റ് മോണിറ്റർ",
    localStorage:"ലോക്കൽ CSV സ്റ്റോറേജ് പ്രവർത്തനക്ഷമമാണ്",
    latestPacket:"ഏറ്റവും പുതിയ LoRa പാക്കറ്റ്",
    downloadCSV:"CSV ഡൗൺലോഡ്",
    clearCSV:"CSV ക്ലിയർ",
    footer:"ഫീൽഡ് നിരീക്ഷണത്തിനും പ്രദർശനത്തിനുമായി രൂപകൽപ്പന ചെയ്തത്"
  },

  kn:{
    brand:"ಬಹು-ಅಪಾಯ ಕಮಾಂಡ್ ಸೆಂಟರ್",
    subtitle:"LoRa ಕೇಂದ್ರ ಮೇಲ್ವಿಚಾರಣಾ ವ್ಯವಸ್ಥೆ",
    heroTitle:"ರಿಯಲ್-ಟೈಮ್ ವಿಪತ್ತು ಮೇಲ್ವಿಚಾರಣೆ",
    heroDesc:"ಇಂಟರ್ನೆಟ್ ಇಲ್ಲದೆ LoRa ಮೂಲಕ ಬಹು-ಅಪಾಯ ಸೆನ್ಸರ್ ನೋಡ್‌ಗಳನ್ನು ಮೇಲ್ವಿಚಾರಣೆ ಮಾಡುವ ಸ್ಥಳೀಯ ವ್ಯವಸ್ಥೆ.",
    live:"ಸಿಸ್ಟಮ್ ಆನ್‌ಲೈನ್ • ಲೈವ್ ಡೇಟಾ",
    systemStatus:"ಸಿಸ್ಟಮ್ ಸ್ಥಿತಿ", packets:"ಸ್ವೀಕರಿಸಿದ ಪ್ಯಾಕೆಟ್‌ಗಳು", lastNode:"ಕೊನೆಯ ನೋಡ್",
    sensorOverview:"ಸೆನ್ಸರ್ ಮಾಹಿತಿ", fireNode:"ಫೈರ್ ನೋಡ್", waterNode:"ನೀರು / ಪ್ರವಾಹ ನೋಡ್",
    soilNode:"ಮಣ್ಣು / ಚಲನೆ ನೋಡ್", gpsNode:"GPS ಸ್ಥಳ", flame:"ಫ್ಲೇಮ್ ಸೆನ್ಸರ್",
    temperature:"ತಾಪಮಾನ", humidity:"ಆರ್ದ್ರತೆ", rain:"ಮಳೆ ಸೆನ್ಸರ್", soilWater:"ಮಣ್ಣಿನ ನೀರು",
    distance:"ನೀರಿನ ದೂರ", pressure:"ಒತ್ತಡ", waterLevel:"ನೀರಿನ ಮಟ್ಟ / ವ್ಯಾಪ್ತಿ",
    soilMoisture:"ಮಣ್ಣಿನ ತೇವಾಂಶ", soilTemp:"ಮಣ್ಣಿನ ತಾಪಮಾನ", soilHumidity:"ಮಣ್ಣಿನ ಆರ್ದ್ರತೆ",
    motion:"ನೆಲದ ಚಲನೆ", acceleration:"ವೇಗವರ್ಧನೆ X / Y / Z", latitude:"ಅಕ್ಷಾಂಶ", longitude:"ರೇಖಾಂಶ",
    gpsHint:"ರಿಮೋಟ್ ನೋಡ್‌ನಿಂದ ಪಡೆದ GPS ನಿರ್ದೇಶಾಂಕಗಳನ್ನು ಇಲ್ಲಿ ತೋರಿಸಲಾಗುತ್ತದೆ.", signalRange:"ಸೆನ್ಸರ್ ವ್ಯಾಪ್ತಿ",
    packetMonitor:"ಪ್ಯಾಕೆಟ್ ಮಾನಿಟರ್", localStorage:"ಸ್ಥಳೀಯ CSV ಸಂಗ್ರಹಣೆ ಸಕ್ರಿಯವಾಗಿದೆ",
    latestPacket:"ಇತ್ತೀಚಿನ LoRa ಪ್ಯಾಕೆಟ್", downloadCSV:"CSV ಡೌನ್‌ಲೋಡ್", clearCSV:"CSV ತೆರವುಗೊಳಿಸಿ",
    footer:"ಫೀಲ್ಡ್ ಮೇಲ್ವಿಚಾರಣೆ ಮತ್ತು ಪ್ರದರ್ಶನಕ್ಕಾಗಿ ವಿನ್ಯಾಸಗೊಳಿಸಲಾಗಿದೆ"
  }
};

function changeLanguage(){
  const lang=document.getElementById("language").value;
  localStorage.setItem("dashboardLanguage",lang);

  document.querySelectorAll("[data-i18n]").forEach(el=>{
    const key=el.getAttribute("data-i18n");
    if(translations[lang] && translations[lang][key]){
      el.textContent=translations[lang][key];
    }
  });
}

function setText(id,value){
  const el=document.getElementById(id);
  if(el) el.textContent=value;
}

function numberValue(v){
  const n=parseFloat(v);
  return isNaN(n)?null:n;
}

function setRange(id,textId,value,maxValue){
  const n=numberValue(value);
  if(n===null){
    setText(id,"0%");
    setText(textId,"--");
    return;
  }

  let percent=(n/maxValue)*100;
  if(percent<0) percent=0;
  if(percent>100) percent=100;

  document.getElementById(id).style.width=percent+"%";
  setText(textId,Math.round(percent)+"%");
}

function updateDashboard(d){

  setText("packetCount",d.packetCount);
  setText("rssi",d.rssi+" dBm");
  setText("snr",d.snr+" dB");
  setText("lastNode",d.lastNode);
  setText("lastUpdate",d.lastUpdate);

  setText("alertTitle",d.alertTitle);
  setText("alertDesc",d.alertDesc);

  setText("flame",d.flame);
  setText("mq2",d.mq2);
  setText("fireTemp",d.fireTemp);
  setText("fireHum",d.fireHum);

  setText("rain",d.rain);
  setText("waterSoil",d.waterSoil);
  setText("distance",d.distance);
  setText("pressure",d.pressure);

  setText("soilMoist",d.soilMoist);
  setText("soilTemp",d.soilTemp);
  setText("soilHum",d.soilHum);

  setText("lat",d.lat);
  setText("lng",d.lng);

  setText("rawPacket",d.rawPacket);

  const a=(d.accel||"").split(",");
  setText("ax",a[0] ? a[0].trim() : "--");
  setText("ay",a[1] ? a[1].trim() : "--");
  setText("az",a[2] ? a[2].trim() : "--");

  const ax=numberValue(a[0]);
  const ay=numberValue(a[1]);
  const az=numberValue(a[2]);

  if(ax!==null || ay!==null || az!==null){
    const total=Math.sqrt(
      (ax||0)*(ax||0)+
      (ay||0)*(ay||0)+
      (az||0)*(az||0)
    );
    setText("motion",total.toFixed(2)+" g");
  }else{
    setText("motion","--");
  }

  setRange("fireRange","fireRangeText",d.fireTemp,100);
  setRange("waterRange","waterRangeText",d.distance,200);
}

async function refreshData(){
  try{
    const response=await fetch("/data?x="+Date.now());
    const data=await response.json();
    updateDashboard(data);
  }catch(e){
    console.log("Waiting for ESP32 data...");
  }
}

function downloadCSV(){
  window.location.href="/download.csv";
}

async function clearCSV(){
  if(!confirm("Clear stored CSV data?")) return;
  try{
    await fetch("/clear.csv");
    alert("CSV storage cleared.");
  }catch(e){
    alert("Unable to clear CSV.");
  }
}

const savedLanguage=localStorage.getItem("dashboardLanguage")||"en";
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

  unsigned long days = sec / 86400UL;
  sec %= 86400UL;

  unsigned long hours = sec / 3600UL;
  sec %= 3600UL;

  unsigned long minutes = sec / 60UL;
  sec %= 60UL;

  char buffer[40];

  if(days > 0)
  {
    snprintf(buffer,sizeof(buffer),"%lud %02lu:%02lu:%02lu",
             days,hours,minutes,sec);
  }
  else
  {
    snprintf(buffer,sizeof(buffer),"%02lu:%02lu:%02lu",
             hours,minutes,sec);
  }

  return String(buffer);
}

// ========================= CSV Logging ===========================

void logCSV(String node, String packet)
{
  File file = LittleFS.open("/sensor_log.csv", FILE_APPEND);

  if(!file)
  {
    Serial.println("CSV ERROR: Cannot open sensor_log.csv");
    return;
  }

  String line;

  line += String(millis());
  line += ",";
  line += node;
  line += ",";
  line += rssiVal;
  line += ",";
  line += snrVal;
  line += ",";
  line += "\"";
  line += packet;
  line += "\"\n";

  file.print(line);
  file.close();
}

// ========================= Root Page =============================

void handleRoot()
{
  server.send_P(200,"text/html",WEB_PAGE);
}

// ========================= JSON Data =============================

void handleData()
{
  String json = "{";

  json += "\"packetCount\":" + String(packetCount) + ",";
  json += "\"rssi\":\"" + jsonEscape(rssiVal) + "\",";
  json += "\"snr\":\"" + jsonEscape(snrVal) + "\",";
  json += "\"lastNode\":\"" + jsonEscape(lastNode) + "\",";
  json += "\"lastUpdate\":\"" + jsonEscape(lastUpdate) + "\",";

  json += "\"alertTitle\":\"" + jsonEscape(priorityAlertTitle) + "\",";
  json += "\"alertDesc\":\"" + jsonEscape(priorityAlertDesc) + "\",";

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

  json += "\"rawPacket\":\"" + jsonEscape(rawPacketData) + "\"";

  json += "}";

  server.send(200,"application/json",json);
}

// ========================= CSV Download ==========================

void handleCSV()
{
  if(!LittleFS.exists("/sensor_log.csv"))
  {
    File newFile = LittleFS.open("/sensor_log.csv",FILE_WRITE);

    if(newFile)
    {
      newFile.println("Millis,Node,RSSI,SNR,RawPacket");
      newFile.close();
    }
  }

  File file = LittleFS.open("/sensor_log.csv",FILE_READ);

  if(!file)
  {
    server.send(500,"text/plain","CSV file unavailable");
    return;
  }

  server.sendHeader("Content-Disposition",
                    "attachment; filename=sensor_log.csv");

  server.streamFile(file,"text/csv");
  file.close();
}

// ========================= Clear CSV =============================

void handleClearCSV()
{
  if(LittleFS.exists("/sensor_log.csv"))
  {
    LittleFS.remove("/sensor_log.csv");
  }

  File file = LittleFS.open("/sensor_log.csv",FILE_WRITE);

  if(file)
  {
    file.println("Millis,Node,RSSI,SNR,RawPacket");
    file.close();
  }

  server.send(200,"text/plain","CSV cleared");
}

// ========================= SETUP ================================

void setup()
{
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("================================================");
  Serial.println("        MULTI-HAZARD LoRa CENTRAL NODE");
  Serial.println("================================================");

  // LittleFS
  if(!LittleFS.begin(true))
  {
    Serial.println("ERROR: LittleFS initialization failed!");
  }
  else
  {
    Serial.println("LittleFS initialized.");

    if(!LittleFS.exists("/sensor_log.csv"))
    {
      File file = LittleFS.open("/sensor_log.csv",FILE_WRITE);

      if(file)
      {
        file.println("Millis,Node,RSSI,SNR,RawPacket");
        file.close();
        Serial.println("CSV file created.");
      }
    }
  }

  // Wi-Fi Access Point
  WiFi.mode(WIFI_AP);

  bool apOK = WiFi.softAP(AP_SSID,AP_PASSWORD);

  if(apOK)
  {
    Serial.println("Access Point Started.");
    Serial.print("SSID: ");
    Serial.println(AP_SSID);

    Serial.print("IP Address: ");
    Serial.println(WiFi.softAPIP());
  }
  else
  {
    Serial.println("ERROR: Access Point failed!");
  }

  // Web routes
  server.on("/",HTTP_GET,handleRoot);
  server.on("/data",HTTP_GET,handleData);
  server.on("/download.csv",HTTP_GET,handleCSV);
  server.on("/clear.csv",HTTP_GET,handleClearCSV);

  server.begin();

  Serial.println("Web Server Started.");

  // LoRa
  SPI.begin(LORA_SCK,LORA_MISO,LORA_MOSI,LORA_SS);

  LoRa.setPins(LORA_SS,LORA_RST,LORA_DIO0);

  if(!LoRa.begin(LORA_FREQUENCY))
  {
    Serial.println("ERROR: LoRa initialization failed!");

    while(true)
    {
      delay(1000);
    }
  }

  LoRa.setSpreadingFactor(7);
  LoRa.setSignalBandwidth(125E3);
  LoRa.setCodingRate4(5);
  LoRa.setSyncWord(0x12);
  LoRa.enableCrc();

  Serial.println("LoRa initialized successfully.");
  Serial.println("CENTRAL NODE READY.");
  Serial.println("Open: http://192.168.4.1");
  Serial.println("================================================");
}

// ========================= LOOP =================================

void loop()
{
  server.handleClient();

  int packetSize = LoRa.parsePacket();

  if(packetSize == 0)
  {
    return;
  }

  String packet = "";

  while(LoRa.available())
  {
    packet += (char)LoRa.read();
  }

  packet.trim();

  rssiVal = String(LoRa.packetRssi());
  snrVal = String(LoRa.packetSnr());

  rawPacketData = packet;

  packetCount++;

  lastUpdate = getUptime();

  Serial.println();
  Serial.println("************************************************");
  Serial.println("                PACKET RECEIVED");
  Serial.println("************************************************");
  Serial.print("Packet Size : ");
  Serial.print(packetSize);
  Serial.println(" bytes");

  Serial.print("RSSI        : ");
  Serial.print(LoRa.packetRssi());
  Serial.println(" dBm");

  Serial.print("SNR         : ");
  Serial.print(LoRa.packetSnr());
  Serial.println(" dB");

  Serial.print("RAW DATA    : ");
  Serial.println(packet);

  Serial.println("------------------------------------------------");

  if(packet.startsWith("FIRE,"))
  {
    lastNode = "FIRE";
    receiveFire(packet);
    logCSV("FIRE",packet);
  }
  else if(packet.startsWith("WATER,"))
  {
    lastNode = "WATER";
    receiveWater(packet);
    logCSV("WATER",packet);
  }
  else if(packet.startsWith("SOIL,"))
  {
    lastNode = "SOIL";
    receiveSoil(packet);
    logCSV("SOIL",packet);
  }
  else if(packet.startsWith("GPS,"))
  {
    lastNode = "GPS";
    receiveGPS(packet);
    logCSV("GPS",packet);
  }
  else
  {
    lastNode = "UNKNOWN";
    priorityAlertTitle = "UNKNOWN PACKET";
    priorityAlertDesc = "A packet was received, but its node type was not recognized.";

    logCSV("UNKNOWN",packet);

    Serial.println("WARNING: Unknown packet received.");
  }

  Serial.println("************************************************");
}

// ========================= FIRE PARSER ===========================

void receiveFire(String packet)
{
  Serial.println("FIRE NODE DATA");

  packet.remove(0,5);

  int c1 = packet.indexOf(',');

  if(c1 == -1)
  {
    Serial.println("Invalid FIRE packet.");
    return;
  }

  valFlame = packet.substring(0,c1);
  packet.remove(0,c1 + 1);

  int c2 = packet.indexOf(',');

  if(c2 == -1)
  {
    Serial.println("Invalid FIRE packet.");
    return;
  }

  valMq2 = packet.substring(0,c2);
  packet.remove(0,c2 + 1);

  int c3 = packet.indexOf(',');

  if(c3 == -1)
  {
    Serial.println("Invalid FIRE packet.");
    return;
  }

  valFireTemp = packet.substring(0,c3);
  packet.remove(0,c3 + 1);

  valFireHum = packet;
  valFireHum.trim();

  priorityAlertTitle = "FIRE ALERT";
  priorityAlertDesc = "Fire-node data received. Check flame, gas and temperature values.";

  Serial.println("------------- FIRE -------------");
  Serial.print("Flame       : ");
  Serial.println(valFlame);

  Serial.print("MQ2         : ");
  Serial.println(valMq2);

  Serial.print("Temperature : ");
  Serial.println(valFireTemp);

  Serial.print("Humidity    : ");
  Serial.println(valFireHum);

  Serial.println("--------------------------------");
}

// ========================= WATER PARSER ==========================

void receiveWater(String packet)
{
  Serial.println("WATER NODE DATA");

  packet.remove(0,6);

  int c1 = packet.indexOf(',');

  if(c1 == -1)
  {
    Serial.println("Invalid WATER packet.");
    return;
  }

  valRain = packet.substring(0,c1);
  packet.remove(0,c1 + 1);

  int c2 = packet.indexOf(',');

  if(c2 == -1)
  {
    Serial.println("Invalid WATER packet.");
    return;
  }

  valWaterSoil = packet.substring(0,c2);
  packet.remove(0,c2 + 1);

  int c3 = packet.indexOf(',');

  if(c3 == -1)
  {
    Serial.println("Invalid WATER packet.");
    return;
  }

  valDistance = packet.substring(0,c3);
  packet.remove(0,c3 + 1);

  // The sender format contains temperature here.
  // We keep reading it so the original packet structure stays intact.

  int c4 = packet.indexOf(',');

  if(c4 == -1)
  {
    Serial.println("Invalid WATER packet.");
    return;
  }

  String waterTemp = packet.substring(0,c4);
  packet.remove(0,c4 + 1);

  // The sender format contains humidity here.

  int c5 = packet.indexOf(',');

  if(c5 == -1)
  {
    // If pressure is the final field and there is no humidity field,
    // keep the remaining value as pressure.
    valPressure = packet;
  }
  else
  {
    String waterHum = packet.substring(0,c5);
    packet.remove(0,c5 + 1);

    valPressure = packet;
  }

  valRain.trim();
  valWaterSoil.trim();
  valDistance.trim();
  valPressure.trim();

  priorityAlertTitle = "WATER / FLOOD WARNING";
  priorityAlertDesc = "Water-node data received. Monitor rain, water level and distance.";

  Serial.println("------------ WATER ------------");

  Serial.print("Rain        : ");
  Serial.println(valRain);

  Serial.print("Soil Water  : ");
  Serial.println(valWaterSoil);

  Serial.print("Distance    : ");
  Serial.println(valDistance);

  Serial.print("Pressure    : ");
  Serial.println(valPressure);

  Serial.println("--------------------------------");
}

// ========================= SOIL PARSER ===========================

void receiveSoil(String packet)
{
  Serial.println("SOIL / MOTION NODE DATA");

  packet.remove(0,5);

  int c1 = packet.indexOf(',');

  if(c1 == -1)
  {
    Serial.println("Invalid SOIL packet.");
    return;
  }

  valSoilMoist = packet.substring(0,c1);
  packet.remove(0,c1 + 1);

  int c2 = packet.indexOf(',');

  if(c2 == -1)
  {
    Serial.println("Invalid SOIL packet.");
    return;
  }

  valSoilTemp = packet.substring(0,c2);
  packet.remove(0,c2 + 1);

  int c3 = packet.indexOf(',');

  if(c3 == -1)
  {
    Serial.println("Invalid SOIL packet.");
    return;
  }

  valSoilHum = packet.substring(0,c3);
  packet.remove(0,c3 + 1);

  int c4 = packet.indexOf(',');

  if(c4 == -1)
  {
    Serial.println("Invalid SOIL packet.");
    return;
  }

  String ax = packet.substring(0,c4);
  packet.remove(0,c4 + 1);

  int c5 = packet.indexOf(',');

  if(c5 == -1)
  {
    Serial.println("Invalid SOIL packet.");
    return;
  }

  String ay = packet.substring(0,c5);
  packet.remove(0,c5 + 1);

  packet.trim();

  String az = packet;

  valAccel = ax + ", " + ay + ", " + az;

  priorityAlertTitle = "SOIL / MOTION ALERT";
  priorityAlertDesc = "Soil and motion data received. Monitor moisture and acceleration.";

  Serial.println("--------- SOIL / MOTION ---------");

  Serial.print("Soil Moisture : ");
  Serial.println(valSoilMoist);

  Serial.print("Soil Temp     : ");
  Serial.println(valSoilTemp);

  Serial.print("Soil Humidity : ");
  Serial.println(valSoilHum);

  Serial.print("Acceleration  : ");
  Serial.println(valAccel);

  Serial.println("---------------------------------");
}

// ========================= GPS PARSER ============================

void receiveGPS(String packet)
{
  Serial.println("GPS NODE DATA");

  packet.remove(0,4);

  int comma = packet.indexOf(',');

  if(comma == -1)
  {
    Serial.println("Invalid GPS packet.");
    return;
  }

  valLat = packet.substring(0,comma);
  valLng = packet.substring(comma + 1);

  valLat.trim();
  valLng.trim();

  priorityAlertTitle = "GPS LOCATION RECEIVED";
  priorityAlertDesc = "Location coordinates received from the GPS node.";

  Serial.println("------------- GPS -------------");

  Serial.print("Latitude  : ");
  Serial.println(valLat);

  Serial.print("Longitude : ");
  Serial.println(valLng);

  Serial.println("--------------------------------");
}