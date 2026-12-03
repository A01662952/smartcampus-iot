#include <Arduino.h>
#include <Arduino_RouterBridge.h>

const int SWITCH_0_PIN = 2;  // D2 (PB3) -> switch0 to GND
const int SWITCH_1_PIN = 3;  // D3 (PB0) -> switch1 to GND

bool lastSw0 = false;
bool lastSw1 = false;
bool initialized = false;

void setup() {
  pinMode(SWITCH_0_PIN, INPUT_PULLUP);
  pinMode(SWITCH_1_PIN, INPUT_PULLUP);
  Bridge.begin();
}

void loop() {
  // With INPUT_PULLUP, LOW means the switch is closed/pressed
  bool sw0 = (digitalRead(SWITCH_0_PIN) == LOW);
  bool sw1 = (digitalRead(SWITCH_1_PIN) == LOW);

  if (!initialized || sw0 != lastSw0 || sw1 != lastSw1) {
    lastSw0 = sw0;
    lastSw1 = sw1;
    initialized = true;
    Bridge.notify("on_switches", sw0, sw1);
  }

  delay(50);  // Simple software debounce
}
