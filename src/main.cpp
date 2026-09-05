#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DHT.h>

const char* ssid     = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";

#define DHTPIN  4
#define DHTTYPE DHT22

DHT       dht(DHTPIN, DHTTYPE);
WebServer server(80);

float temp = 0, hum = 0;

// ── Круговой буфер ──────────────────────────────────────
const int HIST = 288;       // 5 мин × 288 = 24 часа
float tBuf[HIST], hBuf[HIST];
int   bufHead = 0, bufCount = 0;

void pushReading(float t, float h) {
  tBuf[bufHead] = t;
  hBuf[bufHead] = h;
  bufHead = (bufHead + 1) % HIST;
  if (bufCount < HIST) bufCount++;
}
// ────────────────────────────────────────────────────────

void handleData() {
  server.send(200, "application/json",
    "{" + String("\"t\":") + String(temp,1) +
    ",\"h\":"  + String(hum,1) + "}");
}

void handleHistory() {
  int start = (bufCount == HIST) ? bufHead : 0;
  String j = "{\"t\":[";
  for (int i = 0; i < bufCount; i++) {
    if (i) j += ",";
    j += String(tBuf[(start + i) % HIST], 1);
  }
  j += "],\"h\":[";
  for (int i = 0; i < bufCount; i++) {
    if (i) j += ",";
    j += String(hBuf[(start + i) % HIST], 1);
  }
  j += "]}";
  server.send(200, "application/json", j);
}

void handleRoot() {
  server.send(200, "text/html", R"html(
<!DOCTYPE html><html><head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32 Климат</title>
<script src="https://cdn.jsdelivr.net/npm/chart.js"></script>
<style>
  body{margin:0;background:#0f172a;color:#f1f5f9;font-family:monospace;
       padding:32px 24px;}
  .nums{display:flex;gap:48px;margin-bottom:32px;}
  .label{color:#64748b;font-size:.75rem;letter-spacing:.1em;text-transform:uppercase;}
  .value{font-size:3.5rem;font-weight:700;line-height:1.1;}
  .unit{color:#94a3b8;font-size:1.2rem;}
  .card{background:#1e293b;border-radius:10px;padding:20px;margin-bottom:16px;}
  .card-title{color:#64748b;font-size:.7rem;letter-spacing:.08em;
              text-transform:uppercase;margin-bottom:12px;}
  .upd{color:#475569;font-size:.7rem;margin-top:24px;}
  canvas{width:100%!important;}
</style>
</head><body>
<div class="nums">
  <div><div class="label">температура</div>
       <div class="value"><span id="t">—</span> <span class="unit">°C</span></div></div>
  <div><div class="label">влажность</div>
       <div class="value"><span id="h">—</span> <span class="unit">%</span></div></div>
</div>
<div class="card">
  <div class="card-title">температура, последние 24ч</div>
  <canvas id="tc"></canvas>
</div>
<div class="card">
  <div class="card-title">влажность, последние 24ч</div>
  <canvas id="hc"></canvas>
</div>
<div class="upd" id="upd"></div>
<script>
const cfg = (label, color, data, labels) => ({
  type:'line',
  data:{labels, datasets:[{label, data, borderColor:color,
    backgroundColor:color+'22', borderWidth:2, pointRadius:4, fill:true,
    tension:0.3}]},
  options:{animation:false, scales:{
    x:{ticks:{color:'#475569',maxTicksLimit:8,font:{size:10}},grid:{color:'#1e293b'}},
    y:{ticks:{color:'#94a3b8'},grid:{color:'#334155'}}
  }, plugins:{legend:{display:false}}}
});

const tChart = new Chart(document.getElementById('tc'), cfg('°C','#f97316',[],[]));
const hChart = new Chart(document.getElementById('hc'), cfg('%','#38bdf8',[],[]));

function makeLabels(n) {
  return Array.from({length:n},(_,i)=>{
    const m = (n-1-i)*5;
    if(m===0) return 'сейчас';
    if(m<60)  return m+'м';
    return Math.round(m/60)+'ч';
  });
}

function refreshCurrent() {
  fetch('/data').then(r=>r.json()).then(d=>{
    document.getElementById('t').textContent = d.t;
    document.getElementById('h').textContent = d.h;
  });
}

function refreshHistory() {
  fetch('/history').then(r=>r.json()).then(d=>{
    const labels = makeLabels(d.t.length);
    tChart.data.labels = labels; tChart.data.datasets[0].data = d.t; tChart.update();
    hChart.data.labels = labels; hChart.data.datasets[0].data = d.h; hChart.update();
    document.getElementById('upd').textContent =
      'история обновлена ' + new Date().toLocaleTimeString();
  });
}

refreshCurrent();  refreshHistory();
setInterval(refreshCurrent, 3000);
setInterval(refreshHistory, 300000);
</script>
</body></html>
)html");
}

void setup() {
  Serial.begin(115200);
  dht.begin();

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println("\nОткрывай: http://" + WiFi.localIP().toString());

  server.on("/",        handleRoot);
  server.on("/data",    handleData);
  server.on("/history", handleHistory);
  server.begin();
}

void loop() {
  server.handleClient();

  static unsigned long lastSensor = 0, lastHist = 0;
  static bool firstPushDone = false; // Флаг для первой записи
  unsigned long now = millis();

  // 1. Опрос датчика каждые 2 секунды
  if (now - lastSensor > 2000) {
    lastSensor = now;
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    
    if (!isnan(t)) temp = t;
    if (!isnan(h)) hum  = h;

    // Как только получили первые реальные цифры (не нули старта) — сразу кидаем их в график
    if (!firstPushDone && !isnan(t) && !isnan(h)) {
      pushReading(temp, hum);
      lastHist = now;
      firstPushDone = true;
    }
  }

  // 2. Дальнейшая запись в историю каждые 5 минут
  if (firstPushDone && (now - lastHist > 300000UL)) {
    lastHist = now;
    pushReading(temp, hum);
  }
}