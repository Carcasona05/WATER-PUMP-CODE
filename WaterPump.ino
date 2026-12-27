#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <Wire.h>
#include <Adafruit_INA219.h>

const char* ssid = "Jelomurphy Xs Max";
const char* password = "jelojeloqu";

ESP8266WebServer server(80);
Adafruit_INA219 ina219;

unsigned long startMillis = 0;

float vMin = 9999.0, vMax = -9999.0;
float cMin = 9999.0, cMax = -9999.0;
float pMin = 9999.0, pMax = -9999.0;

// ── Relays ─────────────────────────────────────────────────────
const int RELAY_PIN       = D5;   // Light relay
const int BACKUP_RELAY_PIN = D6;  // Backup battery relay
const bool RELAY_ACTIVE_LOW = true;

bool lightState  = false;
bool backupState = false;
  
// ── Battery Range ──────────────────────────────────────────────
const float BAT_MIN_V = 9.6;   // safer true empty (3.2V per cell)
const float BAT_MAX_V = 12.6;  // full charge

// Helper: write relay according to active level
void setRelay(bool on) {
  if (RELAY_ACTIVE_LOW) {
    digitalWrite(RELAY_PIN, on ? LOW : HIGH);
  } else {
    digitalWrite(RELAY_PIN, on ? HIGH : LOW);
  }
}

void setBackupRelay(bool on) {
  if (RELAY_ACTIVE_LOW) {
    digitalWrite(BACKUP_RELAY_PIN, on ? LOW : HIGH);
  } else {
    digitalWrite(BACKUP_RELAY_PIN, on ? HIGH : LOW);
  }
}

// ── Battery Status Helpers ─────────────────────────────────────
String getBatteryStatus(float v) {
  if (v >= 12.50) return "FULL";
  if (v >= 12.00) return "GOOD";
  if (v >= 11.50) return "OK";
  if (v >= 11.00) return "LOW";
  if (v >= 10.50) return "CRITICAL";
  return "EMPTY";
}

// INA219 high-side: positive current = out of battery (discharging)
// negative current = into battery (charging)
String getChargeStatus(float current) {
  if (current < -50.0) return "CHARGING";
  if (current >  50.0) return "DISCHARGING";
  return "IDLE";
}

String getPowerSource() {
  return backupState ? "BACKUP" : "MAIN";
}

void handleData() {
  float shuntVoltage = ina219.getShuntVoltage_mV() / 1000.0;
  float busVoltage   = ina219.getBusVoltage_V();
  float voltage      = busVoltage + shuntVoltage;

  float current = ina219.getCurrent_mA();
  if (abs(current) < 5) current = 0;
  
  float power = (voltage * current) / 1000.0;

  if (isnan(voltage) || isinf(voltage)) voltage = 0.0;
  if (isnan(current) || isinf(current)) current = 0.0;
  if (isnan(power)   || isinf(power))   power   = 0.0;

  if (voltage > 0.0) {
    if (voltage < vMin) vMin = voltage;
    if (voltage > vMax) vMax = voltage;
  }
  if (current != 0.0) {
    if (current < cMin) cMin = current;
    if (current > cMax) cMax = current;
  }
  if (power > 0.0) {
    if (power < pMin) pMin = power;
    if (power > pMax) pMax = power;
  }

  // ── New Engineering-Level Battery Metrics ─────────────────────
  String batStatus    = getBatteryStatus(voltage);
  String chargeStatus = getChargeStatus(current);
  String powerSource  = getPowerSource();

  // Keep percentage only for the thin bar visual (secondary)
  float batteryPct;
  if (voltage >= 12.6) batteryPct = 100;
  else if (voltage >= 12.4) batteryPct = 90;
  else if (voltage >= 12.2) batteryPct = 75;
  else if (voltage >= 12.0) batteryPct = 60;
  else if (voltage >= 11.8) batteryPct = 45;
  else if (voltage >= 11.6) batteryPct = 30;
  else if (voltage >= 11.3) batteryPct = 15;
  else if (voltage >= 10.5) batteryPct = 5;
  else batteryPct = 0;

  unsigned long up = (millis() - startMillis) / 1000;
  int days = up / 86400;
  int hours = (up % 86400) / 3600;
  int minutes = (up % 3600) / 60;

  String uptimeStr = String(days) + "d "
                   + (hours < 10 ? "0" : "") + String(hours) + "h "
                   + (minutes < 10 ? "0" : "") + String(minutes) + "m";

  String json = "{";
  json += "\"voltage\":"       + String(voltage, 2) + ",";
  json += "\"current\":"       + String(current, 2) + ",";
  json += "\"power\":"         + String(power, 2)   + ",";
  json += "\"vMin\":"          + String(vMin, 2)    + ",";
  json += "\"vMax\":"          + String(vMax, 2)    + ",";
  json += "\"cMin\":"          + String(cMin, 2)    + ",";
  json += "\"cMax\":"          + String(cMax, 2)    + ",";
  json += "\"pMin\":"          + String(pMin, 2)    + ",";
  json += "\"pMax\":"          + String(pMax, 2)    + ",";
  json += "\"batteryStatus\":\"" + batStatus + "\",";
  json += "\"chargeStatus\":\""  + chargeStatus + "\",";
  json += "\"powerSource\":\""   + powerSource + "\",";
  json += "\"batteryPct\":"    + String(batteryPct, 1) + ",";
  json += "\"light\":"         + String(lightState ? "true" : "false") + ",";
  json += "\"backup\":"        + String(backupState ? "true" : "false") + ",";
  json += "\"uptime\":\""      + uptimeStr + "\",";
  json += "\"ip\":\""          + WiFi.localIP().toString() + "\",";
  json += "\"status\":\"Connected\",";
  json += "\"rssi\":"          + String(WiFi.RSSI());
  json += "}";

  server.send(200, "application/json", json);
}

void handleToggle() {
  lightState = !lightState;
  setRelay(lightState);
  String json = "{\"state\":" + String(lightState ? "true" : "false") + "}";
  server.send(200, "application/json", json);
}

void handleBackupToggle() {
  backupState = !backupState;
  setBackupRelay(backupState);
  String json = "{\"state\":" + String(backupState ? "true" : "false") + "}";
  server.send(200, "application/json", json);
}

String webpage() {
  String page = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>IoT Power Monitor</title>
<style>
* { margin:0; padding:0; box-sizing:border-box; }
:root {
  --bg:#070B14;
  --card:#0F1724;
  --card-border:#1E293B;
  --text:#64748B;
  --text-bright:#F1F5F9;
  --accent-v:#38BDF8;
  --accent-c:#34D399;
  --accent-p:#FB923C;
  --accent-bat:#A78BFA;
  --live:#4ADE80;
  --on:#4ADE80;
  --off:#EF4444;
  --accent-backup:#F472B6;
}
body {
  background:var(--bg);
  color:var(--text);
  font-family:'Segoe UI',system-ui,-apple-system,sans-serif;
  min-height:100vh;
  padding:16px;
  max-width:520px;
  margin:0 auto;
}
header {
  display:flex;
  justify-content:space-between;
  align-items:center;
  margin-bottom:20px;
}
.brand {
  display:flex;
  align-items:center;
  gap:12px;
}
.bolt {
  width:36px;height:36px;
  background:linear-gradient(135deg,#34D399,#059669);
  border-radius:8px;
  display:flex;align-items:center;justify-content:center;
  color:#fff;font-size:20px;
}
h1 { font-size:20px;color:var(--text-bright);font-weight:600; }
.subtitle { font-size:12px;color:var(--text);margin-top:2px; }
.live-badge {
  display:flex;align-items:center;gap:6px;
  background:rgba(74,222,128,0.10);
  color:var(--live);
  padding:4px 12px;
  border-radius:20px;
  font-size:12px;
  font-weight:600;
}
.dot {
  width:8px;height:8px;
  background:var(--live);
  border-radius:50%;
  animation:pulse 2s infinite;
}
@keyframes pulse {
  0%,100%{opacity:1;}
  50%{opacity:0.4;}
}
.status-bar {
  display:grid;
  grid-template-columns:repeat(3,1fr);
  gap:12px;
  margin-bottom:20px;
}
.status-item {
  background:var(--card);
  border:1px solid var(--card-border);
  border-radius:10px;
  padding:12px 8px;
  text-align:center;
}
.status-label {
  font-size:10px;
  text-transform:uppercase;
  letter-spacing:0.5px;
  color:var(--text);
  margin-bottom:4px;
  display:flex;align-items:center;justify-content:center;gap:4px;
}
.status-value {
  font-size:13px;
  color:var(--text-bright);
  font-weight:600;
}
.status-value.connected { color:var(--accent-c); }

.metric-card {
  background:var(--card);
  border:1px solid var(--card-border);
  border-radius:12px;
  padding:18px;
  margin-bottom:12px;
  display:grid;
  grid-template-columns:auto 1fr auto;
  gap:14px;
  align-items:center;
  position:relative;
  overflow:hidden;
}
.metric-card::before {
  content:'';position:absolute;left:0;top:0;bottom:0;width:3px;
}
.metric-card.voltage::before { background:var(--accent-v); }
.metric-card.current::before { background:var(--accent-c); }
.metric-card.power::before   { background:var(--accent-p); }

.icon-circle {
  width:44px;height:44px;
  border-radius:50%;
  display:flex;align-items:center;justify-content:center;
  font-size:18px;font-weight:700;
}
.voltage .icon-circle { background:rgba(56,189,248,0.10);color:var(--accent-v); }
.current .icon-circle { background:rgba(52,211,153,0.10);color:var(--accent-c); }
.power   .icon-circle { background:rgba(251,146,60,0.10);color:var(--accent-p); }

.metric-info { flex:1; }
.metric-label {
  font-size:11px;
  text-transform:uppercase;
  letter-spacing:0.8px;
  margin-bottom:4px;
}
.voltage .metric-label { color:var(--accent-v); }
.current .metric-label { color:var(--accent-c); }
.power   .metric-label { color:var(--accent-p); }

.metric-value {
  font-size:32px;
  font-weight:700;
  color:var(--text-bright);
  line-height:1;
}
.metric-unit {
  font-size:11px;
  color:var(--text);
  margin-top:4px;
}
.metric-right {
  display:flex;
  flex-direction:column;
  align-items:flex-end;
  gap:4px;
}
.unit-badge {
  font-size:10px;
  font-weight:700;
  padding:2px 8px;
  border-radius:4px;
}
.voltage .unit-badge { background:rgba(56,189,248,0.15);color:var(--accent-v); }
.current .unit-badge { background:rgba(52,211,153,0.15);color:var(--accent-c); }
.power   .unit-badge { background:rgba(251,146,60,0.15);color:var(--accent-p); }
.metric-chart {
  width:120px;
  height:44px;
}
.metric-extremes {
  grid-column:1 / -1;
  display:flex;
  justify-content:space-between;
  font-size:11px;
  color:var(--text);
  margin-top:2px;
}

.toggle-card {
  background:var(--card);
  border:1px solid var(--card-border);
  border-radius:14px;
  padding:28px;
  margin-bottom:12px;
  text-align:center;
  cursor:pointer;
  transition:all 0.3s ease;
  user-select:none;
}
.toggle-card:hover { border-color:#334155; }
.toggle-card.on {
  border-color:var(--on);
  background:rgba(74,222,128,0.05);
}
.toggle-card.off {
  border-color:var(--off);
  background:rgba(239,68,68,0.05);
}
.toggle-icon {
  width:72px;height:72px;
  border-radius:50%;
  margin:0 auto 14px;
  display:flex;align-items:center;justify-content:center;
  font-size:32px;
  transition:all 0.3s ease;
}
.toggle-card.on .toggle-icon {
  background:rgba(74,222,128,0.15);
  color:var(--on);
  box-shadow:0 0 24px rgba(74,222,128,0.25);
}
.toggle-card.off .toggle-icon {
  background:rgba(239,68,68,0.15);
  color:var(--off);
}
.toggle-label {
  font-size:11px;
  text-transform:uppercase;
  letter-spacing:1.2px;
  margin-bottom:6px;
  font-weight:600;
}
.toggle-card.on .toggle-label { color:var(--on); }
.toggle-card.off .toggle-label { color:var(--off); }
.toggle-status {
  font-size:22px;
  font-weight:700;
  color:var(--text-bright);
}

/* Backup toggle uses pink accent */
.toggle-card.backup.on {
  border-color:var(--accent-backup);
  background:rgba(244,114,182,0.05);
}
.toggle-card.backup.on .toggle-icon {
  background:rgba(244,114,182,0.15);
  color:var(--accent-backup);
  box-shadow:0 0 24px rgba(244,114,182,0.25);
}
.toggle-card.backup.on .toggle-label { color:var(--accent-backup); }

.grid-2 {
  display:grid;
  grid-template-columns:repeat(2,1fr);
  gap:12px;
  margin-bottom:20px;
}
.stat-card {
  background:var(--card);
  border:1px solid var(--card-border);
  border-radius:10px;
  padding:16px 8px;
  text-align:center;
}
.stat-icon {
  width:32px;height:32px;
  margin:0 auto 8px;
  border-radius:50%;
  display:flex;align-items:center;justify-content:center;
  font-size:14px;
}
.stat-card.bat .stat-icon { background:rgba(167,139,250,0.10);color:var(--accent-bat); }
.stat-card.time .stat-icon { background:rgba(251,191,36,0.10);color:#FBBF24; }
.stat-label {
  font-size:10px;
  text-transform:uppercase;
  letter-spacing:0.5px;
  color:var(--text);
  margin-bottom:4px;
}
.stat-value {
  font-size:15px;
  color:var(--text-bright);
  font-weight:600;
}

/* ── New Badge System ───────────────────────────────────────── */
.battery-badges {
  display: flex;
  gap: 6px;
  justify-content: center;
  margin-top: 8px;
  flex-wrap: wrap;
}
.badge {
  font-size: 10px;
  font-weight: 700;
  padding: 3px 10px;
  border-radius: 20px;
  text-transform: uppercase;
  letter-spacing: 0.6px;
  border: 1px solid transparent;
}
/* Battery level status */
.badge.full { background: rgba(74,222,128,0.12); color: #4ADE80; border-color: rgba(74,222,128,0.25); }
.badge.good { background: rgba(52,211,153,0.12); color: #34D399; border-color: rgba(52,211,153,0.25); }
.badge.ok { background: rgba(56,189,248,0.12); color: #38BDF8; border-color: rgba(56,189,248,0.25); }
.badge.low { background: rgba(251,191,36,0.12); color: #FBBF24; border-color: rgba(251,191,36,0.25); }
.badge.critical { background: rgba(251,146,60,0.12); color: #FB923C; border-color: rgba(251,146,60,0.25); }
.badge.empty { background: rgba(239,68,68,0.12); color: #EF4444; border-color: rgba(239,68,68,0.25); }

/* Charge status */
.badge.charging { background: rgba(74,222,128,0.12); color: #4ADE80; border-color: rgba(74,222,128,0.25); }
.badge.discharging { background: rgba(251,146,60,0.12); color: #FB923C; border-color: rgba(251,146,60,0.25); }
.badge.idle { background: rgba(100,116,139,0.12); color: #94A3B8; border-color: rgba(100,116,139,0.25); }

/* Power source */
.badge.main { background: rgba(56,189,248,0.12); color: #38BDF8; border-color: rgba(56,189,248,0.25); }
.badge.backup { background: rgba(244,114,182,0.12); color: #F472B6; border-color: rgba(244,114,182,0.25); }

/* Thin secondary bar */
.battery-bar {
  width:80%;
  height:4px;
  background:#1E293B;
  border-radius:2px;
  margin:10px auto 0;
  overflow:hidden;
}
.battery-fill {
  height:100%;
  border-radius:2px;
  background:var(--accent-bat);
  transition:width 0.5s ease, background 0.3s ease;
}

footer {
  display:flex;
  justify-content:space-between;
  align-items:center;
  font-size:11px;
  color:var(--text);
  margin-top:8px;
  gap:8px;
}
.settings-btn {
  width:32px;height:32px;
  background:var(--card);
  border:1px solid var(--card-border);
  border-radius:8px;
  display:flex;align-items:center;justify-content:center;
  color:var(--text);
  cursor:pointer;
  flex-shrink:0;
}
</style>
</head>
<body>

<header>
  <div class="brand">
    <div class="bolt">⚡</div>
    <div>
      <h1>IoT Power Monitor</h1>
      <div class="subtitle">Real-time power consumption monitoring</div>
    </div>
  </div>
  <div class="live-badge"><span class="dot"></span> LIVE</div>
</header>

<div class="status-bar">
  <div class="status-item">
    <div class="status-label">📶 Status</div>
    <div class="status-value connected" id="status">Connected</div>
  </div>
  <div class="status-item">
    <div class="status-label">🌐 IP Address</div>
    <div class="status-value" id="ip">--</div>
  </div>
  <div class="status-item">
    <div class="status-label">🕐 Last Update</div>
    <div class="status-value" id="lastUpdate">--</div>
  </div>
</div>

<div class="metric-card voltage">
  <div class="icon-circle">V</div>
  <div class="metric-info">
    <div class="metric-label">Voltage</div>
    <div class="metric-value" id="voltage">--</div>
    <div class="metric-unit">DC Volts</div>
  </div>
  <div class="metric-right">
    <div class="unit-badge">V</div>
    <canvas class="metric-chart" id="voltChart" width="120" height="44"></canvas>
  </div>
  <div class="metric-extremes">
    <span>min: <span id="vMin">--</span></span>
    <span>max: <span id="vMax">--</span></span>
  </div>
</div>

<div class="metric-card current">
  <div class="icon-circle">A</div>
  <div class="metric-info">
    <div class="metric-label">Current</div>
    <div class="metric-value" id="current">--</div>
    <div class="metric-unit">MilliAmps</div>
  </div>
  <div class="metric-right">
    <div class="unit-badge">mA</div>
    <canvas class="metric-chart" id="currChart" width="120" height="44"></canvas>
  </div>
  <div class="metric-extremes">
    <span>min: <span id="cMin">--</span></span>
    <span>max: <span id="cMax">--</span></span>
  </div>
</div>

<div class="metric-card power">
  <div class="icon-circle">⚡</div>
  <div class="metric-info">
    <div class="metric-label">Power</div>
    <div class="metric-value" id="power">--</div>
    <div class="metric-unit">Watts</div>
  </div>
  <div class="metric-right">
    <div class="unit-badge">W</div>
    <canvas class="metric-chart" id="pwrChart" width="120" height="44"></canvas>
  </div>
  <div class="metric-extremes">
    <span>min: <span id="pMin">--</span></span>
    <span>max: <span id="pMax">--</span></span>
  </div>
</div>

<!-- Light Toggle -->
<div class="toggle-card off" id="toggleCard" onclick="toggleLight()">
  <div class="toggle-icon" id="toggleIcon">💡</div>
  <div class="toggle-label" id="toggleLabel">LIGHTS</div>
  <div class="toggle-status" id="toggleStatus">OFF</div>
</div>

<!-- Backup Battery Toggle -->
<div class="toggle-card backup off" id="backupCard" onclick="toggleBackup()">
  <div class="toggle-icon" id="backupIcon">🔋</div>
  <div class="toggle-label" id="backupLabel">BACKUP BATTERY</div>
  <div class="toggle-status" id="backupStatus">OFF</div>
</div>

<div class="grid-2">
  <!-- Battery: Voltage Primary + Badges -->
  <div class="stat-card bat">
    <div class="stat-icon">🔋</div>
    <div class="stat-label">Battery</div>
    <div class="stat-value" id="battery">--</div>
    <div class="battery-badges">
      <span class="badge" id="chargeBadge">--</span>
      <span class="badge" id="sourceBadge">--</span>
    </div>
    <div class="battery-bar"><div class="battery-fill" id="batFill" style="width:0%"></div></div>
  </div>
  <div class="stat-card time">
    <div class="stat-icon">⏱️</div>
    <div class="stat-label">Uptime</div>
    <div class="stat-value" id="uptime">--</div>
  </div>
</div>

<footer>
  <div>🔄 Auto refresh every 3 seconds</div>
  <div>Built with ESP8266 & INA219</div>
  <div class="settings-btn">⚙️</div>
</footer>

<script>
const history = { voltage:[], current:[], power:[] };
const MAX_POINTS = 30;

const BAT_COLOR_MAP = {
  'FULL': '#4ADE80', 'GOOD': '#34D399', 'OK': '#38BDF8',
  'LOW': '#FBBF24', 'CRITICAL': '#FB923C', 'EMPTY': '#EF4444'
};

function drawSparkline(id, data, color) {
  const c = document.getElementById(id);
  if (!c || data.length < 2) return;
  const ctx = c.getContext('2d');
  const w = c.width, h = c.height;
  ctx.clearRect(0,0,w,h);

  const min = Math.min(...data);
  const max = Math.max(...data);
  const range = (max - min) || 1;

  ctx.beginPath();
  ctx.strokeStyle = color;
  ctx.lineWidth = 2;
  ctx.lineJoin = 'round';
  ctx.lineCap = 'round';

  data.forEach((v,i)=>{
    const x = (i / (data.length-1)) * w;
    const y = h - ((v - min) / range) * (h - 10) - 5;
    i===0 ? ctx.moveTo(x,y) : ctx.lineTo(x,y);
  });
  ctx.stroke();

  ctx.lineTo(w,h);
  ctx.lineTo(0,h);
  ctx.closePath();
  const g = ctx.createLinearGradient(0,0,0,h);
  g.addColorStop(0, color+'33');
  g.addColorStop(1, color+'00');
  ctx.fillStyle = g;
  ctx.fill();
}

function updateToggleUI(state) {
  const card = document.getElementById('toggleCard');
  const status = document.getElementById('toggleStatus');
  if (state) {
    card.classList.remove('off');
    card.classList.add('on');
    status.textContent = 'ON';
  } else {
    card.classList.remove('on');
    card.classList.add('off');
    status.textContent = 'OFF';
  }
}

function updateBackupUI(state) {
  const card = document.getElementById('backupCard');
  const status = document.getElementById('backupStatus');
  if (state) {
    card.classList.remove('off');
    card.classList.add('on');
    status.textContent = 'ON';
  } else {
    card.classList.remove('on');
    card.classList.add('off');
    status.textContent = 'OFF';
  }
}

async function toggleLight() {
  try {
    const r = await fetch('/toggle', {method:'POST'});
    const d = await r.json();
    updateToggleUI(d.state);
  } catch(e) {
    console.error('Toggle failed', e);
  }
}

async function toggleBackup() {
  try {
    const r = await fetch('/backup', {method:'POST'});
    const d = await r.json();
    updateBackupUI(d.state);
  } catch(e) {
    console.error('Backup toggle failed', e);
  }
}

async function fetchData() {
  try {
    const r = await fetch('/data');
    const d = await r.json();

    document.getElementById('voltage').textContent = d.voltage.toFixed(2);
    document.getElementById('current').textContent = d.current.toFixed(2);
    document.getElementById('power').textContent   = d.power.toFixed(2);

    document.getElementById('vMin').textContent = d.vMin.toFixed(2);
    document.getElementById('vMax').textContent = d.vMax.toFixed(2);
    document.getElementById('cMin').textContent = d.cMin.toFixed(2);
    document.getElementById('cMax').textContent = d.cMax.toFixed(2);
    document.getElementById('pMin').textContent = d.pMin.toFixed(2);
    document.getElementById('pMax').textContent = d.pMax.toFixed(2);

    // ── New Battery Display ──────────────────────────────────
    document.getElementById('battery').textContent = d.voltage.toFixed(2) + 'V (' + d.batteryStatus + ')';

    const chargeBadge = document.getElementById('chargeBadge');
    chargeBadge.textContent = d.chargeStatus;
    chargeBadge.className = 'badge ' + d.chargeStatus.toLowerCase();

    const sourceBadge = document.getElementById('sourceBadge');
    sourceBadge.textContent = d.powerSource;
    sourceBadge.className = 'badge ' + d.powerSource.toLowerCase();

    // Secondary: thin bar + color by status
    const batFill = document.getElementById('batFill');
    batFill.style.width = Math.min(d.batteryPct, 100) + '%';
    batFill.style.background = BAT_COLOR_MAP[d.batteryStatus] || '#A78BFA';

    document.getElementById('uptime').textContent = d.uptime;
    document.getElementById('ip').textContent     = d.ip;
    document.getElementById('status').textContent = d.status;

    updateToggleUI(d.light);
    updateBackupUI(d.backup);

    const now = new Date();
    document.getElementById('lastUpdate').textContent = now.toLocaleTimeString();

    history.voltage.push(d.voltage);
    history.current.push(d.current);
    history.power.push(d.power);
    if (history.voltage.length > MAX_POINTS) history.voltage.shift();
    if (history.current.length > MAX_POINTS) history.current.shift();
    if (history.power.length   > MAX_POINTS) history.power.shift();

    drawSparkline('voltChart', history.voltage, '#38BDF8');
    drawSparkline('currChart', history.current, '#34D399');
    drawSparkline('pwrChart',  history.power,   '#FB923C');
  } catch (e) {
    document.getElementById('status').textContent = 'Error';
    console.error(e);
  }
}

fetchData();
setInterval(fetchData, 3000);
</script>

</body>
</html>
)rawliteral";

  return page;
}

void handleRoot() {
  server.send(200, "text/html", webpage());
}

void setup() {
  Serial.begin(115200);
  startMillis = millis();

  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BACKUP_RELAY_PIN, OUTPUT);
  setRelay(false);       // Light OFF
  setBackupRelay(false); // Backup OFF

  Wire.begin(D2, D1);

  if (!ina219.begin()) {
    Serial.println("⚠️  INA219 not found!");
  } else {
    Serial.println("INA219 found!");
  }
  ina219.setCalibration_32V_2A();

  Serial.println("Connecting to WiFi...");
  Serial.println(ssid);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    attempts++;
    if (attempts > 30) {
      Serial.println("\n❌ FAILED TO CONNECT");
      Serial.println("Check SSID, Password, and 2.4GHz band.");
      break;
    }
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ CONNECTED!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
  }

  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/toggle", HTTP_POST, handleToggle);
  server.on("/backup", HTTP_POST, handleBackupToggle);
  server.begin();
  Serial.println("HTTP server started");
}

void loop() {
  server.handleClient();
}