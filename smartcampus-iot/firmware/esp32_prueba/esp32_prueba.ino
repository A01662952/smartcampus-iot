// ============================================================
// esp32_prueba.ino — Prueba de sensores del ESP32 (sin Wi-Fi ni MQTT)
// Smart Campus · ubicacion1
//
// Conexiones (todo a 3.3 V):
//   DHT11  DATA -> GPIO27
//   Sonido DO   -> GPIO33
//   Sonido AO   -> GPIO35
//
// Arduino IDE:
//   Placa: "ESP32 Dev Module"
//   Librería: "DHT sensor library" (Adafruit) + "Adafruit Unified Sensor"
//   Monitor serie: 115200 baudios
// ============================================================

#include <DHT.h>

const uint8_t PIN_DHT    = 27;
const uint8_t PIN_SND_DO = 33;
const uint8_t PIN_SND_AO = 35;

DHT dht(PIN_DHT, DHT11);

unsigned long tUltimoDHT = 0;

// Amplitud pico a pico del micrófono en 50 ms (0–4095).
// En silencio debe ser baja; al aplaudir debe subir.
int leerAmplitudSonido() {
  int minV = 4095, maxV = 0;
  unsigned long t0 = millis();
  while (millis() - t0 < 50) {
    int v = analogRead(PIN_SND_AO);
    if (v < minV) minV = v;
    if (v > maxV) maxV = v;
  }
  return maxV - minV;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PIN_SND_DO, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_SND_AO, ADC_11db);
  dht.begin();
  Serial.println("\n=== Prueba de sensores ESP32 ===");
}

void loop() {
  // Sonido: cada ~0.5 s
  int amp = leerAmplitudSonido();
  int crudo = analogRead(PIN_SND_AO);
  int dig = digitalRead(PIN_SND_DO);
  Serial.printf("[SONIDO] AO crudo=%4d  amplitud=%4d  DO=%d\n", crudo, amp, dig);

  // DHT11: cada 2 s (no se puede leer más rápido)
  if (millis() - tUltimoDHT >= 2000) {
    tUltimoDHT = millis();
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (isnan(t) || isnan(h)) {
      Serial.println("[DHT11] ERROR de lectura: revisar DATA en GPIO27, VCC y GND");
    } else {
      Serial.printf("[DHT11] Temperatura=%.1f C  Humedad=%.0f %%\n", t, h);
    }
  }

  delay(450);
}
