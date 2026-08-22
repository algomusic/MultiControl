// MultiControl potentiometer banks (presets)
// Press the button to change bank. After a bank change, each pot remains
// unlatched until its physical position crosses that bank's stored value.

#include "MultiControl.h"

const uint8_t NUM_POTS = 4;
const uint8_t NUM_BANKS = 4;
const uint8_t potPins[NUM_POTS] = {1, 2, 3, 4};

MultiControl pots[NUM_POTS];
MultiControl bankButton(13, 2);

void setup() {
  Serial.begin(115200);
  delay(500);

  for (uint8_t i = 0; i < NUM_POTS; i++) {
    pots[i].setPin(potPins[i]);
    pots[i].setControl(1);
    pots[i].initBanks(NUM_BANKS);
  }

  Serial.println("Bank 0");
}

void loop() {
  // readChanged() returns 0 on press and 1 on release.
  if (bankButton.readChanged() == 0) {
    uint8_t nextBank = (pots[0].getBank() + 1) % NUM_BANKS;
    for (uint8_t i = 0; i < NUM_POTS; i++) pots[i].setBank(nextBank);

    Serial.print("Bank ");
    Serial.println(nextBank);
  }

  for (uint8_t i = 0; i < NUM_POTS; i++) {
    int value = pots[i].readPotChanged();
    if (value >= 0) {
      Serial.print("Pot ");
      Serial.print(i);
      Serial.print(": ");
      Serial.println(value);
    }
  }

  delay(3);
}
