// Read 24 buttons from three CD4051 multiplexers sharing select pins.
// Wire each multiplexer common pin to one entry in inputPins.

#include "MultiControl.h"

const uint8_t NUM_BUTTONS = 24;
const uint8_t inputPins[] = {15, 16, 17};
MultiControl buttons[NUM_BUTTONS];

void setup() {
  Serial.begin(115200);
  delay(500);

  for (uint8_t i = 0; i < NUM_BUTTONS; i++) {
    buttons[i].setPin(inputPins[i / 8]);
    buttons[i].setMuxControlPins(12, 13, 14);
    buttons[i].setMuxChannel(i % 8);
  }

  Serial.println("MultiControl multiplexed buttons");
}

void loop() {
  for (uint8_t i = 0; i < NUM_BUTTONS; i++) {
    int state = buttons[i].readChanged();
    if (state >= 0) {
      Serial.print("Button ");
      Serial.print(i);
      Serial.println(state == 0 ? " pressed" : " released");
    }

    if (buttons[i].isDoubleClicked()) printGesture(i, "double-click");
    if (buttons[i].isHeld()) printGesture(i, "hold");
    if (buttons[i].wasLongPressed()) printGesture(i, "long-press released");
  }

  delay(3);
}

void printGesture(uint8_t button, const char* gesture) {
  Serial.print("Button ");
  Serial.print(button);
  Serial.print(": ");
  Serial.println(gesture);
}
