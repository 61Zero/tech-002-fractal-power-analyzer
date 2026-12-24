/*
 * Tech-002: Fractal Power Ripple & Leakage Analyzer (ESP32 + INA226)
 * Лаборатория 61Zero | Автор: Жук Руслан Владимирович
 */

#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <INA226_WE.h>

const char* ssid = "61Zero_Tech002_Analyzer";
const char* password = "61000000";

#define I2C_ADDRESS 0x40
#define BUF_SIZE 256

INA226_WE ina226(I2C_ADDRESS);
WebServer server(80);

float currentBuffer[BUF_SIZE];
float fractalNoiseIndex = 0.0;
float avgCurrent_mA = 0.0;
float busVoltage_V = 0.0;

float calculateFractalIndex(float* data, int len) {
  float minVal = data[0], maxVal = data[0];
  float pathLength = 0.0;

  for (int i = 1; i < len; i++) {
    if (data[i] < minVal) minVal = data[i];
    if (data[i] > maxVal) maxVal = data[i];
    pathLength += abs(data[i] - data[i - 1]);
  }

  float amplitude = maxVal - minVal;
  if (amplitude < 0.05) return 1.0;
  return pathLength / amplitude;
}

void sampleBurst() {
  float sumI = 0.0;
  for (int i = 0; i < BUF_SIZE; i++) {
    ina226.readAndClearFlags();
    currentBuffer[i] = ina226.getCurrent_mA();
    sumI += currentBuffer[i];
    delayMicroseconds(200);
  }
  avgCurrent_mA = sumI / BUF_SIZE;
  busVoltage_V = ina226.getBusVoltage_V();
  fractalNoiseIndex = calculateFractalIndex(currentBuffer, BUF_SIZE);
}

void handleData() {
  sampleBurst();
  String json = "{\"v\":" + String(busVoltage_V, 3) +
                ",\"i\":" + String(avgCurrent_mA, 2) +
                ",\"f\":" + String(fractalNoiseIndex, 2) + ",\"wave\":[";
  for (int i = 0; i < BUF_SIZE; i += 2) {
    json += String(currentBuffer[i], 2);
    if (i < BUF_SIZE - 2) json += ",";
  }
  json += "]}";
  server.send(200, "application/json", json);
}

void handleRoot() {
  String html = R"rawliteral(
<!DOCTYPE html>
<html lang="ru">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>61Zero Tech-002 | Анализатор плат</title>
<style>
  body { background:#0d1117; color:#e6edf3; font-family:sans-serif; margin:0; padding:16px; }
  h2 { color:#58a6ff; margin:0 0 12px 0; font-size:18px; }
  .grid { display:grid; grid-template-columns:repeat(3,1fr); gap:8px; margin-bottom:14px; }
  .card { background:#161b22; border:1px solid #30363d; border-radius:8px; padding:10px; text-align:center; }
  .val { font-size:20px; font-weight:bold; color:#3fb950; }
  .lbl { font-size:11px; color:#8b949e; margin-top:4px; }
  canvas { width:100%; height:240px; background:#161b22; border:1px solid #30363d; border-radius:8px; }
  .status { margin-top:10px; padding:10px; border-radius:8px; background:#161b22; font-size:14px; }
</style>
</head>
<body>
  <h2>61Zero Tech-002: Фрактальный рентген плат</h2>
  <div class="grid">
    <div class="card"><div class="val" id="v">0.00 V</div><div class="lbl">Напряжение</div></div>
    <div class="card"><div class="val" id="i">0.0 mA</div><div class="lbl">Средний ток</div></div>
    <div class="card"><div class="val" id="f">1.00</div><div class="lbl">Индекс хаоса</div></div>
  </div>
  <canvas id="c" width="600" height="240"></canvas>
  <div class="status" id="st">Ожидание подключения платы...</div>
<script>
const cvs = document.getElementById('c');
const ctx = cvs.getContext('2d');
async function update() {
  try {
    const r = await fetch('/data');
    const d = await r.json();
    document.getElementById('v').innerText = d.v.toFixed(2) + ' V';
    document.getElementById('i').innerText = d.i.toFixed(1) + ' mA';
    document.getElementById('f').innerText = d.f.toFixed(2);
    const st = document.getElementById('st');
    if (d.i < 1.0) st.innerText = 'Цепь разомкнута / ожидание нагрузки';
    else if (d.f > 45.0) st.innerText = 'ВНИМАНИЕ: Высокий фрактальный шум (утечка / деградация чипа)';
    else st.innerText = 'Стабильный профиль потребления';
    ctx.clearRect(0,0,600,240);
    ctx.strokeStyle = '#58a6ff';
    ctx.lineWidth = 2;
    ctx.beginPath();
    const min = Math.min(...d.wave);
    const max = Math.max(...d.wave);
    const span = (max - min) || 1;
    d.wave.forEach((val, idx) => {
      const x = (idx / d.wave.length) * 600;
      const y = 220 - ((val - min) / span) * 200;
      if (idx === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.stroke();
  } catch(e) {}
  setTimeout(update, 150);
}
update();
</script>
</body>
</html>
)rawliteral";
  server.send(200, "text/html", html);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  Wire.setClock(400000);

  if (!ina226.init()) {
    Serial.println("Ошибка: INA226 не найден!");
  }
  ina226.setResistorRange(0.1, 1.3);
  ina226.setConversionTime(CONV_TIME_140);
  ina226.setAverage(AVERAGE_1);

  WiFi.softAP(ssid, password);
  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.begin();
}

void loop() {
  server.handleClient();
}
