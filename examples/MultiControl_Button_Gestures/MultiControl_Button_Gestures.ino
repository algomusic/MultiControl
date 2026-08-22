// MultiControl button gestures
// Wire a momentary button between BUTTON_PIN and GND.

#include "MultiControl.h"

const uint8_t BUTTON_PIN = 13;
MultiControl button(BUTTON_PIN, 2);

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("Click, double-click, or hold the button");
}

void loop() {
  // Poll every pass so debounce and gesture timers keep updating.
  button.readButton();

  if (button.wasSingleClicked()) Serial.println("Single click");
  if (button.isDoubleClicked()) Serial.println("Double click");
  if (button.isHeld()) Serial.println("Hold started");
  if (button.wasHeld()) Serial.println("Released after hold");
  if (button.wasLongPressed()) {
    Serial.print("Long press: ");
    Serial.print(button.getLastPressDuration());
    Serial.println(" ms");
  }

  delay(3);
}
