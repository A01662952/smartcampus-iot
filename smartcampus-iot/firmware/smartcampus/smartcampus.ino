// ============================================================
// smartcampus.ino — Smart Campus · un solo sketch para dos placas
//
//  · Arduino UNO Q (MCU)  -> lee PIR, IR y HC-SR04 y los manda al
//                            Linux con Bridge.notify (smartcampus.py
//                            publica a MQTT).
//  · ESP32                -> lee DHT11 y sonido y publica a MQTT.
//
// El compilador elige la sección según la placa (-b):
//   UNO Q : arduino:zephyr:unoq   (tarea "Arduino UNO Q: Upload via SSH")
//   ESP32 : esp32:esp32:esp32     (tarea "ESP32: Upload Current Sketch")
//
// MQTT (Mosquitto 192.168.137.1:1883) — mismo patrón que mqtt.py:
// un valor simple por tópico; Node-RED lo guarda en dbo.prj (sensor = tópico)
//   smartcampus/ubicacion1/unoq/pir|ir|dist
//   smartcampus/ubicacion1/esp32/temp|hum|sonido|sonido_det
//   smartcampus/ubicacion1/<placa>/estado  online / offline (retenido)
// Lecturas inválidas no se publican.
// ============================================================

#include <Arduino.h>

const unsigned long PERIODO_MS = 2000;   // envío cada 2 s (ambas placas)

// ============================================================
#if defined(ARDUINO_ARCH_ZEPHYR)   // ===== ARDUINO UNO Q (MCU) =====
// ============================================================
// PIR OUT -> D2 · IR OUT -> D3 · TRIG -> D4
// ECHO -> 10k -> D5 -> 10k -> 10k -> GND  (≈3.3 V en D5)
#include <Arduino_RouterBridge.h>

const uint8_t PIN_PIR = 2, PIN_IR = 3, PIN_TRIG = 4, PIN_ECHO = 5;
const unsigned long ECHO_TIMEOUT_US = 30000UL;   // ~5 m

// Una medición del HC-SR04 con micros(); -1 si no hay eco
float medirUnaVez() {
  digitalWrite(PIN_TRIG, HIGH); delayMicroseconds(10); digitalWrite(PIN_TRIG, LOW);
  unsigned long t0 = micros();
  while (digitalRead(PIN_ECHO) == LOW)  if (micros() - t0 > ECHO_TIMEOUT_US) return -1;
  unsigned long ini = micros();
  while (digitalRead(PIN_ECHO) == HIGH) if (micros() - ini > ECHO_TIMEOUT_US) return -1;
  return (micros() - ini) / 58.0f;   // µs -> cm
}

// Mediana de 3 para quitar lecturas sueltas
float medirDistancia() {
  float a = medirUnaVez(); delay(60);
  float b = medirUnaVez(); delay(60);
  float c = medirUnaVez();
  return max(min(a, b), min(max(a, b), c));
}

void setup() {
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_IR, INPUT);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  Bridge.begin();
}

void loop() {
  bool pir   = digitalRead(PIN_PIR) == HIGH;   // HIGH = movimiento
  bool ir    = digitalRead(PIN_IR)  == LOW;    // LOW  = obstáculo
  float dist = medirDistancia();
  // Mismo orden que el diccionario SENSORES de smartcampus.py
  Bridge.notify("on_sensores", pir, ir, dist);
  delay(PERIODO_MS);
}

// ============================================================
#elif defined(ARDUINO_ARCH_ESP32)  // ===== ESP32 =====
// ============================================================
// DHT11 DATA -> GPIO27 · Sonido DO -> GPIO33 · Sonido AO -> GPIO35
// 3V3 del ESP32 NO va a la protoboard; solo GND común.
#include <WiFi.h>
#include <PubSubClient.h>
#include <time.h>

// ---------- Configuración ----------
const char* WIFI_SSID   = "LAPTOPALE";          // zona de cobertura de la laptop (2.4 GHz)
const char* WIFI_PASS   = "TU_PASSWORD";      // contraseña del hotspot
const char* MQTT_HOST   = "192.168.137.1";
const uint16_t MQTT_PORT = 1883;
const char* UBICACION   = "ubicacion1";
const char* DISPOSITIVO = "esp32";

const uint8_t PIN_DHT = 27, PIN_SND_DO = 33, PIN_SND_AO = 35;

WiFiClient red;
PubSubClient mqtt(red);
char topicBase[48], topicEstado[64];

// Sonido: se muestrea siempre y se guarda el máximo del periodo
int sonidoMax = 0;
bool sonidoDet = false;

void muestrearSonido() {
  int mn = 4095, mx = 0;
  unsigned long t0 = millis();
  while (millis() - t0 < 50) {               // ventana de 50 ms
    int v = analogRead(PIN_SND_AO);
    mn = min(mn, v); mx = max(mx, v);
    if (digitalRead(PIN_SND_DO) == HIGH) sonidoDet = true;
  }
  sonidoMax = max(sonidoMax, mx - mn);       // amplitud pico a pico
}

// ---------- Funciones de lectura ----------
// ---------- DHT11: lectura propia con tiempos límite ----------
// Si el sensor no responde, regresa NAN (lectura inválida) en vez de trabar el ESP32.
float dhtTemp = NAN, dhtHum = NAN;
unsigned long dhtUltima = 0;

// Espera mientras el pin siga en 'nivel'; regresa los µs que duró o -1 si pasa 'limite'
long esperarNivel(int nivel, unsigned long limite) {
  unsigned long t0 = micros();
  while (digitalRead(PIN_DHT) == nivel) if (micros() - t0 > limite) return -1;
  return (long)(micros() - t0);
}

// Lee los 40 bits del DHT11 (máx. ~10 ms con interrupciones apagadas)
bool leerBitsDHT(uint8_t d[5]) {
  if (esperarNivel(HIGH, 200) < 0) return false;   // el sensor baja la línea
  if (esperarNivel(LOW, 120) < 0) return false;    // respuesta: ~80 µs abajo
  if (esperarNivel(HIGH, 120) < 0) return false;   // respuesta: ~80 µs arriba
  for (int i = 0; i < 40; i++) {
    if (esperarNivel(LOW, 100) < 0) return false;  // ~50 µs abajo antes de cada bit
    long alto = esperarNivel(HIGH, 120);            // ~27 µs = 0, ~70 µs = 1
    if (alto < 0) return false;
    d[i / 8] = (d[i / 8] << 1) | (alto > 45 ? 1 : 0);
  }
  return true;
}

void leerDHT11() {
  if (dhtUltima && millis() - dhtUltima < 2000) return;   // el DHT11 pide >= 1 s entre lecturas
  dhtUltima = millis();
  uint8_t d[5] = {0, 0, 0, 0, 0};
  pinMode(PIN_DHT, OUTPUT); digitalWrite(PIN_DHT, LOW); delay(20);  // señal de inicio
  pinMode(PIN_DHT, INPUT_PULLUP);
  noInterrupts();
  bool ok = leerBitsDHT(d);
  interrupts();
  if (!ok || ((d[0] + d[1] + d[2] + d[3]) & 0xFF) != d[4]) {   // sin respuesta o checksum malo
    dhtTemp = dhtHum = NAN;
    return;
  }
  dhtHum = d[0] + d[1] * 0.1f;
  dhtTemp = (d[2] & 0x7F) + d[3] * 0.1f;
}

float leerTemp()      { leerDHT11(); return dhtTemp; }
float leerHum()       { return dhtHum; }
float leerSonido()    { int v = sonidoMax; sonidoMax = 0; return v; }
float leerSonidoDet() { bool d = sonidoDet; sonidoDet = false; return d; }

// ---------- Diccionario de sensores ----------
struct Sensor { const char* clave; const char* nombre; const char* unidad;
                float (*leer)(); float min, max; int dec; };
Sensor SENSORES[] = {
  // clave        nombre              unidad  lectura        mín  máx   dec
  {"temp",       "Temperatura",      "C",    leerTemp,      0,   50,   1},  // rango DHT11
  {"hum",        "Humedad",          "%",    leerHum,       20,  90,   0},  // rango DHT11
  {"sonido",     "Nivel de sonido",  "adc",  leerSonido,    0,   4095, 0},  // amplitud 0-4095
  {"sonido_det", "Sonido detectado", "bool", leerSonidoDet, 0,   1,    0},
};

// Fecha UTC ISO 8601; false si NTP aún no sincroniza
bool fechaIso(char* buf, size_t n) {
  time_t t = time(nullptr);
  if (t < 1700000000) { snprintf(buf, n, "sin hora (NTP)"); return false; }
  struct tm u; gmtime_r(&t, &u);
  strftime(buf, n, "%Y-%m-%dT%H:%M:%SZ", &u);
  return true;
}

// ---------- Conexión (no bloqueante, reintenta cada 5 s) ----------
void asegurarConexion() {
  static unsigned long tWifi = 0, tMqtt = 0;
  static bool avisado = false;
  if (WiFi.status() != WL_CONNECTED) {
    avisado = false;
    // Espera 15 s antes de reintentar: conectar puede tardar varios segundos
    if (millis() - tWifi > 15000) {
      tWifi = millis();
      Serial.printf("[WiFi] Sin conexion (estado=%d), reintentando...\n", WiFi.status());
      WiFi.reconnect();
    }
    return;
  }
  if (!avisado) { Serial.print("[WiFi] IP: "); Serial.println(WiFi.localIP()); avisado = true; }
  if (!mqtt.connected() && millis() - tMqtt > 5000) {
    tMqtt = millis();
    String id = String(UBICACION) + "-" + DISPOSITIVO;
    // Last Will: si se pierde la conexión el broker publica "offline"
    if (mqtt.connect(id.c_str(), nullptr, nullptr, topicEstado, 1, true, "offline")) {
      mqtt.publish(topicEstado, "online", true);
      Serial.println("[MQTT] Conectado");
    } else Serial.printf("[MQTT] Falló, estado=%d\n", mqtt.state());
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_SND_DO, INPUT);
  analogReadResolution(12);
  pinMode(PIN_DHT, INPUT_PULLUP);
  snprintf(topicBase,   sizeof topicBase,   "smartcampus/%s/%s", UBICACION, DISPOSITIVO);
  snprintf(topicEstado, sizeof topicEstado, "smartcampus/%s/%s/estado",   UBICACION, DISPOSITIVO);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.printf("[WiFi] Conectando a \"%s\"...\n", WIFI_SSID);
  configTime(0, 0, "pool.ntp.org");          // hora UTC
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setBufferSize(512);
}

void loop() {
  static unsigned long tEnvio = 0;
  asegurarConexion();
  mqtt.loop();
  muestrearSonido();
  if (millis() - tEnvio < PERIODO_MS) return;
  tEnvio = millis();

  // Recorre el diccionario: publica cada sensor en su tópico (valor simple)
  char ts[32], topic[80], valor[16];
  fechaIso(ts, sizeof ts);
  bool conectado = mqtt.connected();
  Serial.println();
  Serial.printf("=========== ESP32 | %s | %s ===========\n", UBICACION, ts);
  for (Sensor& s : SENSORES) {
    float v = s.leer();
    if (isnan(v) || v < s.min || v > s.max) {
      Serial.printf("  %-18s --  (invalido, no se envia)\n", s.nombre);
      continue;
    }
    snprintf(topic, sizeof topic, "%s/%s", topicBase, s.clave);
    snprintf(valor, sizeof valor, "%.*f", s.dec, v);
    if (conectado) mqtt.publish(topic, valor);
    if (!strcmp(s.unidad, "bool")) Serial.printf("  %-18s %-10s -> %s\n", s.nombre, v ? "SI" : "NO", topic);
    else { char t[16]; snprintf(t, sizeof t, "%s %s", valor, s.unidad); Serial.printf("  %-18s %-10s -> %s\n", s.nombre, t, topic); }
  }
  Serial.printf("  %-18s %s\n", "MQTT", conectado ? "enviado" : "NO enviado (sin conexion)");
}

// ============================================================
#else
#error "Placa no soportada: compila con arduino:zephyr:unoq o esp32:esp32:esp32"
#endif
