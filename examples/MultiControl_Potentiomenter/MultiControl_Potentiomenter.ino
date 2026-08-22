// Read a potentiometer and print its value when it changes.
// Connect the potentiometer's output to POT_PIN.

#include "MultiControl.h"

const uint8_t POT_PIN = 1;
MultiControl pot(POT_PIN, 1);  // type 1: potentiometer

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("MultiControl potentiometer");
}

void loop() {
  int value = pot.readPotChanged();
  if (value >= 0) {
    Serial.println(value);
  }

  delay(20);
}
