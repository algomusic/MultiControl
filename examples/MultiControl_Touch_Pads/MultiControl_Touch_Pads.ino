// MultiControl capacitive touch pads
// Use touch-capable GPIO pins and keep every pad untouched during calibration.

#include "MultiControl.h"

const uint8_t NUM_PADS = 7;
const uint8_t padPins[NUM_PADS] = {1, 2, 3, 4, 5, 6, 7};
MultiControl pads[NUM_PADS];
bool previousState[NUM_PADS] = {};

void setup() {
  Serial.begin(115200);
  delay(500);

  for (uint8_t i = 0; i < NUM_PADS; i++) {
    pads[i].setPin(padPins[i]);
    pads[i].setControl(0);
    pads[i].setRetriggerThreshold(0);  // avoids coupling-related retriggers
    pads[i].calibrateTouch();
  }

  Serial.println("Touch a pad");
}

void loop() {
  // Read every pad each pass; touch debounce counts consecutive reads.
  for (uint8_t i = 0; i < NUM_PADS; i++) {
    bool touched = pads[i].isTouched();
    if (touched != previousState[i]) {
      previousState[i] = touched;
      Serial.print("Pad ");
      Serial.print(i);
      Serial.println(touched ? " touched" : " released");
    }
  }

  delay(3);
}
