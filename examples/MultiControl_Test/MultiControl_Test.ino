// MultiControl basic inputs
// Change these GPIO pins to suit your ESP32 board and wiring.

#include "MultiControl.h"

MultiControl pot(1, 1);       // type 1: potentiometer
MultiControl button(13, 2);   // type 2: momentary button to GND
MultiControl toggle(12, 3);   // type 3: switch to GND
MultiControl touchPad(8, 0);  // type 0: ESP32 touch-capable pin

void setup() {
  Serial.begin(115200);
  delay(500);

  // Keep the touch pad untouched during calibration.
  touchPad.calibrateTouch();
  Serial.println("MultiControl basic inputs");
}

void loop() {
  int value = pot.readPotChanged();
  if (value >= 0) {
    Serial.print("Pot: ");
    Serial.println(value);
  }

  value = button.readChanged();
  if (value >= 0) {
    Serial.println(value == 0 ? "Button pressed" : "Button released");
  }

  value = toggle.readChanged();
  if (value >= 0) {
    Serial.println(value == 0 ? "Switch on" : "Switch off");
  }

  static bool wasTouched = false;
  bool touched = touchPad.isTouched();
  if (touched != wasTouched) {
    wasTouched = touched;
    Serial.println(touched ? "Touch on" : "Touch off");
  }

  delay(3);
}
