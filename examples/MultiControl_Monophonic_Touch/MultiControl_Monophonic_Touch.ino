// MultiControl Monophonic Touch Example
//
// Demonstrates reliable multi-pad polling with last-touch priority. If the
// active pad is released while an older pad remains held, the older pad resumes.
// A push button or MIDI note can temporarily own the monophonic voice; releasing
// that external trigger restores the newest pad that is still held.
//
// Hardware: ESP32 or ESP32-S3 with touch-capable GPIO pins.
// Keep all touch pads untouched during startup calibration.

#include "MultiControl.h"

const int NUM_PADS = 4;
const int padPins[NUM_PADS] = {1, 2, 3, 4};
const int padNotes[NUM_PADS] = {60, 62, 64, 67};
const int buttonPin = 8;
const int MIDI_TRIGGER = NUM_PADS + 1;

MultiControl pads[NUM_PADS];
MultiControl triggerButton(buttonPin, 2);

bool padHeld[NUM_PADS] = {false, false, false, false};
uint32_t padPressOrder[NUM_PADS] = {0, 0, 0, 0};
uint32_t nextPadPressOrder = 1;

// -1 = none, 0 = button, 1..NUM_PADS = touch pad, MIDI_TRIGGER = MIDI.
int activeTrigger = -1;

void startNote(int note, const char* source) {
  Serial.print(source);
  Serial.print(" note on: ");
  Serial.println(note);
  // Start the instrument voice here.
}

void stopNote() {
  Serial.println("note off");
  // Release the instrument voice here.
}

int newestHeldPad() {
  int selectedPad = -1;
  uint32_t newestOrder = 0;
  for (int i = 0; i < NUM_PADS; i++) {
    if (padHeld[i] && padPressOrder[i] >= newestOrder) {
      newestOrder = padPressOrder[i];
      selectedPad = i;
    }
  }
  return selectedPad;
}

void resumeHeldPadOrRelease() {
  int selectedPad = newestHeldPad();
  if (selectedPad >= 0) {
    startNote(padNotes[selectedPad], "pad");
    activeTrigger = selectedPad + 1;
  } else {
    stopNote();
    activeTrigger = -1;
  }
}

void handleButton(int value) {
  if (value == 0) {
    startNote(72, "button");
    activeTrigger = 0;
  } else if (activeTrigger == 0) {
    resumeHeldPadOrRelease();
  }
}

// Call these functions from the MIDI parser in a real project.
void handleMidiNoteOn(int note) {
  startNote(note, "MIDI");
  activeTrigger = MIDI_TRIGGER;
}

void handleMidiNoteOff() {
  if (activeTrigger == MIDI_TRIGGER) resumeHeldPadOrRelease();
}

void readTouchPads() {
  bool currentState[NUM_PADS];
  bool padPressed = false;

  // Read every pad in the same polling pass. Do not round-robin touch pads with
  // slower controls because debounce is measured in consecutive reads.
  for (int i = 0; i < NUM_PADS; i++) {
    currentState[i] = pads[i].isTouched();
    if (currentState[i] && !padHeld[i]) {
      padPressOrder[i] = nextPadPressOrder++;
      padPressed = true;
    }
  }

  int selectedPad = -1;
  uint32_t newestOrder = 0;
  for (int i = 0; i < NUM_PADS; i++) {
    if (currentState[i] && padPressOrder[i] >= newestOrder) {
      newestOrder = padPressOrder[i];
      selectedPad = i;
    }
  }

  bool activePadReleased = activeTrigger >= 1 && activeTrigger <= NUM_PADS &&
                           !currentState[activeTrigger - 1];
  if (padPressed || activePadReleased) {
    if (selectedPad >= 0) {
      startNote(padNotes[selectedPad], "pad");
      activeTrigger = selectedPad + 1;
    } else if (activePadReleased) {
      stopNote();
      activeTrigger = -1;
    }
  }

  for (int i = 0; i < NUM_PADS; i++) padHeld[i] = currentState[i];
}

void setup() {
  Serial.begin(115200);
  delay(500);

  for (int i = 0; i < NUM_PADS; i++) {
    pads[i].setPin(padPins[i]);
    pads[i].setControl(0);
    pads[i].setRetriggerThreshold(0);
    pads[i].calibrateTouch();
  }

  Serial.println("Touch pads or press the button.");
  Serial.println("Send 'n' for simulated MIDI note-on and 'f' for note-off.");
}

void loop() {
  static unsigned long touchTime = 0;
  unsigned long now = millis();

  if ((unsigned long)(now - touchTime) >= 3) {
    touchTime = now;
    readTouchPads();
  }

  int buttonValue = triggerButton.readChanged();
  if (buttonValue >= 0) handleButton(buttonValue);

  // Serial input keeps this example standalone while demonstrating where MIDI
  // ownership hooks into the same restoration policy.
  if (Serial.available()) {
    char command = Serial.read();
    if (command == 'n') handleMidiNoteOn(76);
    else if (command == 'f') handleMidiNoteOff();
  }
}
