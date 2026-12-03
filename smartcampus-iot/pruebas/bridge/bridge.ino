#include <Arduino.h>
#include <Arduino_RouterBridge.h>

unsigned long counter = 0;

void setup() {
  Bridge.begin();
}

void loop() {
  String msg = "Hello from STM32U585! Count: " + String(counter++);
  Bridge.notify("on_message", msg);
  delay(1000);
}
