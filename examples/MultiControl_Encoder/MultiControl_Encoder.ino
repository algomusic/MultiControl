// MultiControl rotary encoder with optional push-button gestures

#include "MultiControl.h"

MultiControl encoder;

void setup() {
  Serial.begin(115200);
  delay(500);

  encoder.setEncoderPins(15, 16, 17);  // pin A, pin B, button pin
  encoder.setEncoderRange(0, 100);
  encoder.setEncoderPosition(50);
  encoder.setEncoderAccel(5.0);         // 1.0 disables acceleration
  // encoder.setEncoderToWrap(true);    // wrap at the range limits
  // encoder.setStepsPerDetent(2);      // use if one detent reports two edges

  Serial.println("Rotate or press the encoder");
}

void loop() {
  // This polls both rotation and the optional push button.
  int position = encoder.readChanged();
  if (position >= 0) {
    Serial.print("Position: ");
    Serial.println(position);
  }

  if (encoder.wasSingleClicked()) Serial.println("Single click");
  if (encoder.isDoubleClicked()) Serial.println("Double click");
  if (encoder.isHeld()) Serial.println("Hold");

  delay(1);
}
