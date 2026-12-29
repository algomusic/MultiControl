/*
 * MultiControl.h
 *
 * Manage ESP32 GPIO pins for buttons, dials, touch, and switches.
 * by Andrew R. Brown 2023
 * 
 * Pot smoothing algorithms from the
 * ResponsiveAnalogRead library by Damien Clarke (2016)
 * https://github.com/dxinteractive/ResponsiveAnalogRead
 * 
 * Designed for use with the ESP32 microcontroller, the OnBoard sProject PCB, and the Arduino IDE.
 * Assumes value ranges for 0 to 1023 for continuous control values (dials, cap touch) and 0 or 1 for on/off states (buttons, switches).
 * 
 * MultiControl is licensed under a Creative Commons Attribution-NonCommercial-ShareAlike 4.0 International License.
 */

#ifndef MULTICONTROL_H_
#define MULTICONTROL_H_

int multiControlAnyTouchPressed = 0;
int multiControlAnyButtonPressed = 0;
int multiControlAnyPressed = 0;
float MAX_10_INV = 0.0009765625f;

class MultiControl {
  public:
    /** Constructor. */
    MultiControl() {
      initBanks(1);  // Start with 1 bank to save memory
    };

    /** Destructor - free dynamic memory */
    ~MultiControl() {
      if (_bankValues != nullptr) {
        delete[] _bankValues;
        _bankValues = nullptr;
      }
    };

    /** Constructor. 
    * @param pin The GPIO pin number to use for the control.
    */
    MultiControl(uint8_t pin): _pin(pin) {
      MultiControl(pin, 0);
    };

    /** Constructor.
    * @param pin The GPIO pin number to use for the control.
    * @param controlType The type of control: 0 = touch, 1 = potentiometer, 2 = button, 3 = switch, 4 = muxButton
    * Note that muxButton requires also setting the muxControlPins and muxChannel
    */
    MultiControl(uint8_t pin, uint8_t controlType): _pin(pin), _controlType(controlType) {
      setPin(pin);
      setControl(controlType);
      if (_controlType == _POT) analogSetPinAttenuation(pin, ADC_11db);
      initBanks(1);  // Start with 1 bank to save memory
    };

    /* Set the GPIO pin to use
    * @param pin The GPIO pin number to use for the control.
    */
    void setPin(uint8_t pin) {
      _pin = pin;
      if (_controlType == _MUX_BUTTON) {
        pinMode(_pin, INPUT_PULLUP);
      } else if (_controlType == _ENCODER) {
        pinMode(_pin, INPUT_PULLUP);  // Encoder pin A
      } else {
        pinMode(_pin, INPUT);  // Default to INPUT for pots/touch/other
      }
    }

    /* Return the GPIO pin in use */
    uint8_t getPin() { return _pin; }

    /* Set the GPIO pins to use to control the multiplex channel
    * Tested with CD4051
    * @param pin1 The GPIO pin number to use for the LSB.
    * @param pin2 The GPIO pin number to use for the middle bit.
    * @param pin3 The GPIO pin number to use for the MSB.
    */
    void setMuxControlPins(uint8_t pin1, uint8_t pin2, uint8_t pin3) {
      if (_controlType != _MUX_BUTTON) {
        setControl(_MUX_BUTTON);
      }
      _muxControlPins[0] = pin1;
      _muxControlPins[1] = pin2;
      _muxControlPins[2] = pin3;
      // Setup MUX control pins
      for (int i = 0; i < 3; i++) {
        pinMode(_muxControlPins[i], OUTPUT);
      }
    }

    /* Retrieve one of the GPIO pins used to control the multiplex channel 
    * @pinNumb The mux control pin (0, 1 or 2) to get.
    */
    uint8_t getMuxControlPin(int pinNumb) { 
      if (pinNumb == 0) return _muxControlPins[0];
      if (pinNumb == 1) return _muxControlPins[1];
      if (pinNumb == 2) return _muxControlPins[2];
      return -1;
    }

    /* Set the multiplex channel
    * @param chan The mux channel.
    */
    void setMuxChannel(uint8_t chan) {
      if (_controlType != _MUX_BUTTON) {
        setControl(_MUX_BUTTON);
      }
      _muxChannel = chan; 
    }

     /* Retrieve the multiplex channel in use */
    uint8_t getMuxChannel() { 
      return _muxChannel; 
    }

    // --- Encoder API ---

    /** Set encoder pins and configure as encoder control type.
    * @param pinA GPIO pin for encoder channel A (rotation)
    * @param pinB GPIO pin for encoder channel B (rotation)
    * @param buttonPin GPIO pin for encoder push button (0 = no button)
    */
    void setEncoderPins(uint8_t pinA, uint8_t pinB, uint8_t buttonPin = 0) {
      _controlType = _ENCODER;
      _pin = pinA;
      _encoderPinB = pinB;
      pinMode(_pin, INPUT_PULLUP);
      pinMode(_encoderPinB, INPUT_PULLUP);
      // Sync Gray code state to actual pin levels
      _encState = (digitalRead(_pin) << 1) | digitalRead(_encoderPinB);
      _encAccum = 0;
      _encHasLastDetent = false;
      if (buttonPin > 0) {
        _encoderButtonPin = buttonPin;
        _encoderHasButton = true;
        pinMode(_encoderButtonPin, INPUT_PULLUP);
        // Initialize button debounce state
        _lastButtonChangeTime = millis();
        _rawButtonState = digitalRead(_encoderButtonPin);
        _debouncedButtonState = _rawButtonState;
        _buttonValue = (_rawButtonState == 0);
      }
    }

    /** Set the encoder position range.
    * @param minVal Minimum position value
    * @param maxVal Maximum position value
    */
    void setEncoderRange(int minVal, int maxVal) {
      _encoderMin = minVal;
      _encoderMax = maxVal;
      _encoderPosition = constrain(_encoderPosition, _encoderMin, _encoderMax);
    }

    /** Set the encoder position directly.
    * @param pos The position value (clamped to min/max range)
    */
    void setEncoderPosition(int pos) {
      _encoderPosition = constrain(pos, _encoderMin, _encoderMax);
      _encoderPrevPosition = _encoderPosition;
    }

    /** Get the current encoder position. */
    int getEncoderPosition() { return _encoderPosition; }

    /** Set the number of Gray code state changes per physical detent.
    * Most encoders have 4 edges per detent (default). Some have 1 or 2.
    * @param steps Steps per detent (1, 2, or 4)
    */
    void setStepsPerDetent(int8_t steps) { _encStepsPerDetent = steps; }

    /** Enable encoder acceleration.
    * When turning fast, each detent advances by more than 1 step.
    * @param factor Max multiplier at full speed (e.g. 5.0 = up to 5x). 1.0 disables.
    * @param thresholdMs Detent interval below which acceleration kicks in (default 200ms).
    *   Smaller values require faster turning before acceleration starts.
    */
    void setEncoderAccel(float factor, unsigned long thresholdMs = 200) {
      _encAccelFactor = max(1.0f, factor);
      _encAccelThreshold = thresholdMs;
      _encAccelEnabled = (factor > 1.0f);
    }

    /** Enable encoder position wrapping.
     * When enabled, turning past max wraps to min, and past min wraps to max.
     * When disabled (default), position is clamped to min/max range.
     * @param enabled true to enable wrapping, false to clamp (default)
     */
    void setEncoderToWrap(bool enabled) { encoderToWrap = enabled; }

    /** Read encoder rotation and optional button.
    * Updates encoder position via Gray code state machine.
    * If a button pin was configured, also runs the button state machine.
    * @return Current encoder position (clamped to min/max range)
    */
    int readEncoder() {
      // Gray code lookup table (local static avoids header-only class static issues)
      static const int8_t encTable[] = {0, 1, -1, 0, -1, 0, 0, 1, 1, 0, 0, -1, 0, -1, 1, 0};

      uint8_t pinA = digitalRead(_pin);
      uint8_t pinB = digitalRead(_encoderPinB);
      uint8_t newState = (pinA << 1) | pinB;
      uint8_t idx = (_encState << 2) | newState;
      int8_t dir = encTable[idx];
      _encState = newState;

      if (dir != 0) {
        _encAccum += dir;
        if (_encAccum >= _encStepsPerDetent || _encAccum <= -_encStepsPerDetent) {
          int step = (_encAccum > 0) ? 1 : -1;
          _encAccum = 0;

          // Acceleration: scale step size by turning speed
          if (_encAccelEnabled) {
            uint32_t now = (uint32_t)micros();
            if (_encHasLastDetent && _encAccelThreshold > 0) {
              uint32_t interval = now - _encLastDetentTime;
              const uint64_t thresholdUs = (uint64_t)_encAccelThreshold * 1000U;
              if ((uint64_t)interval < thresholdUs) {
                float speed = 1.0f + (_encAccelFactor - 1.0f) * (1.0f - (float)interval / (float)thresholdUs);
                int accelStep = (int)(speed + 0.5f);  // round instead of truncate
                if (accelStep < 1) accelStep = 1;
                step = (step > 0) ? accelStep : -accelStep;
              }
            }
            _encLastDetentTime = now;
            _encHasLastDetent = true;
          }

          _encoderPosition += step;
          if (encoderToWrap) {
            int range = _encoderMax - _encoderMin + 1;
            _encoderPosition = _encoderMin + ((_encoderPosition - _encoderMin) % range + range) % range;
          } else {
            _encoderPosition = constrain(_encoderPosition, _encoderMin, _encoderMax);
          }
        }
      }

      // Run button state machine if configured
      if (_encoderHasButton) {
        readEncoderButton();
      }

      return _encoderPosition;
    }

    /* Set the type of control.
    * @param controlType The type of control: 0 = touch, 1 = pot, 2 = button, 3 = switch, 4 = muxButton, 5 = encoder
    */
    void setControl(uint8_t controlType) {
      _controlType = controlType;
      if (controlType == _SWITCH || controlType == _BUTTON || controlType == _MUX_BUTTON) {
        pinMode(_pin, INPUT_PULLUP); // for buttons and switches
        // Initialize button debounce state to prevent false triggers on startup
        _lastButtonChangeTime = millis();
        _rawButtonState = digitalRead(_pin);
        _debouncedButtonState = _rawButtonState;
        _buttonValue = (_rawButtonState == 0);  // true if pressed
      } else if (controlType == _POT || controlType == _TOUCH) {
        pinMode(_pin, INPUT); // for touch or potentiometer
        digitalWrite(_pin, LOW); // disable internal pullup if set
      }
      // _ENCODER: no-op here, use setEncoderPins() instead
    }

      /* Retrieve the type of control in use */
    uint8_t getControl() { return _controlType; }

    /* Read the touch value (ESP32 only - returns 0 on unsupported platforms) */
    inline
    int readTouch() {
      #if defined(ESP32)
        if (_controlType != _TOUCH) {
          setControl(_TOUCH);
        }
        #if defined(CONFIG_IDF_TARGET_ESP32)
        // Classic ESP32: touchRead() returns ~20-80; value DECREASES when touched.
        // No >> 8 (that zeroes classic ESP32 values). Delta is baseline - raw so it
        // is positive when touched, matching the existing threshold comparisons.
        int rawValue = touchRead(_pin);
        if (_touchBaseline == 65535) {
          _touchBaseline = rawValue;
        } else if (!_touchState) {
          if (rawValue > _touchBaseline + 5) {
            _touchBaseline = rawValue;  // sudden rise - sync up
          }
          _baselineDriftCounter++;
          if (_baselineDriftCounter >= 50) {
            if (rawValue > _touchBaseline) _touchBaseline++;
            else if (rawValue < _touchBaseline - 1) _touchBaseline--;
            _baselineDriftCounter = 0;
          }
        } else {
          _baselineDriftCounter = 0;
        }
        int delta = _touchBaseline - rawValue;  // positive when touched (value drops)

        #else
        // ESP32-S3 and newer: touchRead() returns large values; value INCREASES when touched.
        _touchValue = touchRead(_pin) >> 8;
        if (_touchBaseline == 65535) {
          _touchBaseline = _touchValue;
        } else if (!_touchState) {
          if (_touchValue < _touchBaseline - 5) {
            _touchBaseline = _touchValue;
          }
          _baselineDriftCounter++;
          if (_baselineDriftCounter >= 50 && _touchValue > _touchBaseline) {
            _touchBaseline++;
            _baselineDriftCounter = 0;
          }
        } else {
          _baselineDriftCounter = 0;
        }
        int delta = _touchValue - _touchBaseline;
        #endif
        bool newState = _touchState;  // Start with current state

        // Hysteresis: use different thresholds for on vs off
        if (_touchState) {
          // Currently touched - use lower threshold to release (prevents stuck notes)
          if (delta < _touchOffThreshold) {
            newState = false;
          }
        } else {
          // Currently not touched - use higher threshold to engage (prevents false triggers)
          if (delta > _touchOnThreshold) {
            newState = true;
          }
        }

        // Minimum hold time: suppress OFF transitions shortly after ON
        // Prevents false releases caused by capacitive coupling when other pads are touched
        if (_touchState && !newState && _touchMinHoldMs > 0) {
          if ((millis() - _touchOnTime) < _touchMinHoldMs) {
            newState = true;  // Force state to remain ON during hold period
          }
        }

        // Debouncing: require consecutive consistent readings before changing state
        if (newState != _touchState) {
          _touchDebounceCount++;
          if (_touchDebounceCount >= _touchDebounceReads) {
            _touchState = newState;
            _touchDebounceCount = 0;
            if (_touchState) {
              _touchOnTime = millis();  // Record when touch went ON
            }
          }
        } else {
          _touchDebounceCount = 0;  // Reset counter when state matches
        }

        // Retrigger detection: requires a rapid DROP (dip) then a rapid RISE (recovery)
        // Both must exceed the threshold in a single read-to-read step.
        // This avoids false triggers on initial press (no preceding dip) and on
        // normal release (dip but no recovery), and on hold noise (neither exceeds threshold).
        // Suppress during minimum hold window — dip-rise patterns from coupling aren't real retriggers.
        bool inHoldWindow = _touchMinHoldMs > 0 && (millis() - _touchOnTime) < _touchMinHoldMs;
        if (_touchState && _retriggerThreshold > 0 && !inHoldWindow) {
          if (_prevTouchDelta > 0) {
            int16_t dropAmount = _prevTouchDelta - delta;
            if (dropAmount >= _retriggerThreshold) {
              _touchDipSeen = true;
            }
            if (_touchDipSeen) {
              int16_t riseAmount = delta - _prevTouchDelta;
              if (riseAmount >= _retriggerThreshold && delta > _touchOnThreshold) {
                _touchRetriggered = true;
                _touchDipSeen = false;
              }
            }
          }
          _prevTouchDelta = delta;
        } else {
          _prevTouchDelta = 0;
          _touchDipSeen = false;
        }

        _touchValue = min(1024, max(0, delta) * 2);  // Scale to 0-1024
        setValue(_touchValue);
        return _touchValue;
      #else
        // Touch not supported on this platform
        _touchValue = 0;
        _touchState = false;
        return 0;
      #endif
    }

    /* Check if the control is touched or not (ESP32 only - returns false on unsupported platforms) */
    inline
    bool isTouched() {
      readTouch();
      return _touchState;
    }

    void setButtonValue(bool value) { _buttonValue = value; } // 0 or false is off, 1 or true is on

    /* Read the button value
    * @return The button value: 0 or false is off, 1 or true is on
    */
    inline
    int readButton() {
      if (_controlType != _BUTTON) {
        setControl(_BUTTON);
      }
      int rawVal = digitalRead(_pin);
      unsigned long now = millis();

      // Debouncing: track raw state changes
      if (rawVal != _rawButtonState) {
        _lastButtonChangeTime = now;
        _rawButtonState = rawVal;
      }

      // Only update debounced state if stable for debounce period
      int val = _debouncedButtonState;
      if ((now - _lastButtonChangeTime) >= _debounceTime) {
        if (_rawButtonState != _debouncedButtonState) {
          _debouncedButtonState = _rawButtonState;
          val = _debouncedButtonState;
        }
      }

      if (val == 0 && _buttonValue == false) {
        _buttonValue = true;
        multiControlAnyButtonPressed += 1;
        _singleClicked = false;  // clear any unread single-click from previous press
        _wasDoubleClicked = false;  // clear persistent flag on new press
        _wasLongPressedOnRelease = false;  // clear previous long-press latch
        _lastPressDuration = 0;
        // Check for double-click using press-to-press timing (more forgiving)
        if (_prevPressTime > 0 && (now - _prevPressTime) < _doubleClickTime) {
          _doubleClicked = true;
          _wasDoubleClicked = true;  // set persistent flag
          _clickPending = false;
          _prevPressTime = 0;  // reset to prevent triple-click triggering another double
        } else {
          _clickPending = true;
          _prevPressTime = now;
        }
        // Record press time for hold detection
        _pressStartTime = now;
        _holdTriggered = false;
        _held = false;
        _wasHeldOnRelease = false;
        _holdActionOccurred = false;
        _hadHoldAction = false;
      }
      if (val == 1 && _buttonValue == true) {
        _buttonValue = false;
        multiControlAnyButtonPressed -= 1;
        // Record release time
        _lastReleaseTime = now;
        // Save hold and action state before reset (for release checks)
        _wasHeldOnRelease = _holdTriggered;
        _hadHoldAction = _holdActionOccurred;
        // Calculate press duration from debounced timestamps
        _lastPressDuration = now - _pressStartTime;
        _wasLongPressedOnRelease = _lastPressDuration >= _longPressTime;
        // Reset hold and long-press state on release
        _holdTriggered = false;
        _held = false;
        _holdActionOccurred = false;
        _longPressed = false;
      }
      // Check for hold while pressed
      if (_buttonValue && !_holdTriggered && (now - _pressStartTime >= _holdTime)) {
        _held = true;
        _holdTriggered = true;
      }
      // Check for long-press (continuous state while held past threshold)
      if (_buttonValue && (now - _pressStartTime >= _longPressTime)) {
        _longPressed = true;
      }
      // Check for confirmed single-click (pending + released + window expired)
      if (_clickPending && !_buttonValue && (now - _prevPressTime) >= _doubleClickTime) {
        _singleClicked = true;
        _clickPending = false;
        _prevPressTime = 0;
      }
      setValue(val);
      return val;
    }

    bool isPressed() {
      uint8_t val = 1;
      if (_controlType == _BUTTON) val = readButton();
      if (_controlType == _MUX_BUTTON) val = readMuxButton();
      if (_controlType == _ENCODER) return _buttonValue;
      bool returnVal = false;
      if (val == 0) returnVal = true;
      return returnVal;
    }

    /** Check if the button was double-clicked
     * Uses press-to-press timing for reliable detection.
     * Returns true only once per double-click event (on the second press).
     * @return true if double-click detected, false otherwise
     */
    bool isDoubleClicked() {
      bool result = _doubleClicked;
      _doubleClicked = false;  // Clear after reading
      return result;
    }

    /** Check if a double-click occurred (persistent until next button press)
     * Unlike isDoubleClicked() which clears immediately when read,
     * this flag persists until the next button press event.
     * Use this when you need to check double-click status multiple times
     * or when timing makes isDoubleClicked() unreliable.
     * @return true if double-click detected since last press, false otherwise
     */
    bool wasDoubleClicked() {
      bool result = _wasDoubleClicked;
      _wasDoubleClicked = false;  // Clear after reading
      return result;
    }

    /** Check if a single click was confirmed (double-click window expired)
     * Use this to defer single-click actions until you're sure it's not a double-click.
     * Returns true only once per confirmed single click (after release + window expiry).
     * Call readButton() or isPressed() regularly for this to update.
     * @return true if confirmed single click, false otherwise
     */
    bool wasSingleClicked() {
      bool result = _singleClicked;
      _singleClicked = false;  // Clear after reading
      return result;
    }

    /** Check if a click is pending (waiting to confirm single vs double)
     * @return true if waiting for double-click window to expire
     */
    bool isClickPending() {
      return _clickPending;
    }

    /** Set the double-click detection time window
     * @param ms Time window in milliseconds (default 350)
     */
    void setDoubleClickTime(unsigned long ms) {
      _doubleClickTime = ms;
    }

    /** Get the current double-click time window */
    unsigned long getDoubleClickTime() {
      return _doubleClickTime;
    }

    /** Check if the button is being held
     * Returns true only once per hold event (when hold time threshold is reached).
     * @return true if hold detected, false otherwise
     */
    bool isHeld() {
      bool result = _held;
      _held = false;  // Clear after reading
      return result;
    }

    /** Set the hold detection time threshold
     * @param ms Time in milliseconds to trigger hold (default 500)
     */
    void setHoldTime(unsigned long ms) {
      _holdTime = ms;
    }

    /** Get the current hold time threshold */
    unsigned long getHoldTime() {
      return _holdTime;
    }

    /** Check if button is being long-pressed (held past long-press threshold)
     * Unlike isHeld(), this returns true continuously while held.
     * Clears automatically on button release.
     * @return true if long-pressed, false otherwise
     */
    bool isLongPressed() {
      return _longPressed;
    }

    /** Check if button was long-pressed (for use on release)
     * Returns the long-press state captured at the moment of release.
     * Cleared after reading.
     * @return true if long-press was detected on last release, false otherwise
     */
    bool wasLongPressed() {
      bool result = _wasLongPressedOnRelease;
      _wasLongPressedOnRelease = false;
      return result;
    }

    /** Get duration of the last button press (ms), measured on release */
    unsigned long getLastPressDuration() {
      return _lastPressDuration;
    }

    /** Set the long-press detection time threshold
     * @param ms Time in milliseconds to trigger long-press (default 1000)
     */
    void setLongPressTime(unsigned long ms) {
      _longPressTime = ms;
    }

    /** Get the current long-press time threshold */
    unsigned long getLongPressTime() {
      return _longPressTime;
    }

    /** Set the debounce time for button readings
     * @param ms Time in milliseconds to debounce (default 20)
     */
    void setDebounceTime(unsigned long ms) {
      _debounceTime = ms;
    }

    /** Get the current debounce time */
    unsigned long getDebounceTime() {
      return _debounceTime;
    }

    /** Set touch detection thresholds for hysteresis
     * @param onThreshold Value above baseline to trigger touch ON (default 22)
     * @param offThreshold Value above baseline to trigger touch OFF (default 16)
     * The gap between these values prevents oscillation near the threshold.
     */
    void setTouchThresholds(int16_t onThreshold, int16_t offThreshold) {
      _touchOnThreshold = onThreshold;
      _touchOffThreshold = offThreshold;
    }

    /** Get touch ON threshold */
    int16_t getTouchOnThreshold() { return _touchOnThreshold; }

    /** Get touch OFF threshold */
    int16_t getTouchOffThreshold() { return _touchOffThreshold; }

    /** Set retrigger detection threshold
     * Detects rapid lift-and-retouch by monitoring per-read delta drops.
     * When the delta drops by more than this threshold between consecutive reads
     * while touched, a release is forced to enable retrigger detection.
     * @param threshold Min drop per read to detect retrigger (default 15, 0 = disabled)
     */
    void setRetriggerThreshold(int16_t threshold) {
      _retriggerThreshold = threshold;
    }

    /** Get retrigger threshold */
    int16_t getRetriggerThreshold() { return _retriggerThreshold; }

    /** Reset the retrigger state machine — clears any pending dip/rise detection.
     * Call this when retrigger events should be discarded (e.g., when other pads
     * are active and coupling noise is expected).
     */
    void resetRetriggerState() {
      _touchRetriggered = false;
      _touchDipSeen = false;
      _prevTouchDelta = 0;
    }

    /** Check if a rapid retrigger was detected (reads and clears the flag).
     * Call after isTouched() to detect quick lift-and-retouch while pad remains touched.
     * Returns true once per retrigger event.
     * Note: unreliable in multi-pad environments due to capacitive coupling.
     * Consider setRetriggerThreshold(0) to disable for multi-pad use.
     */
    bool wasRetriggered() {
      if (_touchRetriggered) {
        _touchRetriggered = false;
        return true;
      }
      return false;
    }

    /** Set pot hysteresis (minimum change required to report new value)
     * Higher values reduce jitter but decrease sensitivity
     * @param hysteresis Threshold value (default 3, try 8-15 for less jitter)
     */
    void setPotHysteresis(int hysteresis) {
      _potHysteresis = max(1, hysteresis);
    }

    /** Get pot hysteresis threshold */
    int getPotHysteresis() { return _potHysteresis; }

    /** Set pot activity threshold for sleep mode
     * When the error moving average falls below this threshold, the pot "sleeps"
     * and stops updating, which reduces jitter when stationary.
     * Higher values = more aggressive sleep (less jitter but may miss small movements)
     * @param threshold Activity threshold (default 4.0, try 6.0-10.0 for less jitter)
     */
    void setActivityThreshold(float threshold) {
      activityThreshold = max(0.0f, threshold);
    }

    /** Get pot activity threshold */
    float getActivityThreshold() { return activityThreshold; }

    /** Set pot snap multiplier for smoothing
     * Controls how quickly the smoothed value snaps to the raw value.
     * Lower values = more smoothing (less jitter but slower response)
     * @param multiplier Snap multiplier (default 0.05, try 0.02-0.04 for smoother)
     */
    void setSnapMultiplier(float multiplier) {
      if (multiplier > 1.0f) multiplier = 1.0f;
      if (multiplier < 0.0f) multiplier = 0.0f;
      snapMultiplier = multiplier;
    }

    /** Get pot snap multiplier */
    float getSnapMultiplier() { return snapMultiplier; }

    /** Enable or disable pot sleep mode
     * When enabled, pots stop updating when activity falls below threshold.
     * @param enabled true to enable sleep mode (default), false to disable
     */
    void setSleepEnable(bool enabled) {
      sleepEnable = enabled;
    }

    /** Check if pot sleep mode is enabled */
    bool isSleepEnabled() { return sleepEnable; }

    /** Set touch debounce read count
     * @param reads Number of consecutive consistent readings required (default 4)
     * At 4ms polling interval, 4 reads = ~16ms debounce
     */
    void setTouchDebounceReads(uint8_t reads) {
      _touchDebounceReads = reads;
    }

    /** Get touch debounce read count */
    uint8_t getTouchDebounceReads() { return _touchDebounceReads; }

    /** Set minimum hold time after touch ON (ms)
     * Suppresses false OFF transitions caused by capacitive coupling when
     * multiple pads are touched simultaneously. The touch state cannot
     * transition to OFF within this period after going ON.
     * @param ms Minimum hold time in milliseconds (default 30, 0 = disabled)
     */
    void setTouchMinHold(uint16_t ms) {
      _touchMinHoldMs = ms;
    }

    /** Get minimum hold time (ms) */
    uint16_t getTouchMinHold() { return _touchMinHoldMs; }

    /** Reset touch baseline to allow recalibration
     * Call this if touch behavior becomes erratic after environmental changes
     */
    void resetTouchBaseline() {
      _touchBaseline = 65535;
      _baselineDriftCounter = 0;
      _touchDebounceCount = 0;
      _prevTouchDelta = 0;
      _touchRetriggered = false;
      _touchDipSeen = false;
    }

    /** Calibrate touch baseline at startup
     * Call this in setup() after setControl(0) to prevent false triggers.
     * Performs multiple readings over ~200ms to stabilize the baseline.
     * @param readings Number of calibration readings (default 50, ~200ms at 4ms intervals)
     */
    void calibrateTouch(int readings = 50) {
      resetTouchBaseline();
      for (int i = 0; i < readings; i++) {
        readTouch();  // Each read updates the baseline
        delay(4);
      }
      // Clear any false touch state from calibration period
      _touchState = false;
      _touchDebounceCount = 0;
    }

    /** Check if button was held (for use on release - returns state from before reset) */
    bool wasHeld() {
      return _wasHeldOnRelease;
    }

    /** Notify that an external action occurred while button is pressed/held
     * Call this when another control is moved while this button is pressed.
     * Use isHeldAndActioned() to check, or hadHoldAction() on release.
     */
    void notifyHoldAction() {
      if (_buttonValue) {  // Track from press, not just hold
        _holdActionOccurred = true;
      }
    }

    /** Check if button is currently held AND an action has occurred
     * @return true if held and action notified, false otherwise
     */
    bool isHeldAndActioned() {
      return _holdTriggered && _holdActionOccurred;
    }

    /** Check if action occurred during hold (for use on release)
     * @return true if hold had an associated action, false otherwise
     */
    bool hadHoldAction() {
      return _hadHoldAction;
    }

    /* Read the mutiplexed button value
    * @return The button value: 0 or false is off, 1 or true is on
    */
    inline int readMuxButton() {
      if (_controlType != _MUX_BUTTON) {
        setControl(_MUX_BUTTON);
      }
      muxWrite();
      delayMicroseconds(10); // Allow MUX to settle
      int rawVal = digitalRead(_pin);
      unsigned long now = millis();

      // Debouncing: track raw state changes
      if (rawVal != _rawButtonState) {
        _lastButtonChangeTime = now;
        _rawButtonState = rawVal;
      }

      // Only update debounced state if stable for debounce period
      int val = _debouncedButtonState;
      if ((now - _lastButtonChangeTime) >= _debounceTime) {
        if (_rawButtonState != _debouncedButtonState) {
          _debouncedButtonState = _rawButtonState;
          val = _debouncedButtonState;
        }
      }

      if (val == 0 && _buttonValue == false) {
        _buttonValue = true;
        multiControlAnyButtonPressed += 1;
        _singleClicked = false;  // clear any unread single-click from previous press
        _wasDoubleClicked = false;  // clear persistent flag on new press
        _wasLongPressedOnRelease = false;  // clear previous long-press latch
        _lastPressDuration = 0;
        // Check for double-click using press-to-press timing (more forgiving)
        if (_prevPressTime > 0 && (now - _prevPressTime) < _doubleClickTime) {
          _doubleClicked = true;
          _wasDoubleClicked = true;  // set persistent flag
          _clickPending = false;
          _prevPressTime = 0;  // reset to prevent triple-click triggering another double
        } else {
          _clickPending = true;
          _prevPressTime = now;
        }
        // Record press time for hold detection
        _pressStartTime = now;
        _holdTriggered = false;
        _held = false;
        _wasHeldOnRelease = false;
        _holdActionOccurred = false;
        _hadHoldAction = false;
      }
      if (val == 1 && _buttonValue == true) {
        _buttonValue = false;
        multiControlAnyButtonPressed -= 1;
        // Record release time
        _lastReleaseTime = now;
        // Save hold and action state before reset (for release checks)
        _wasHeldOnRelease = _holdTriggered;
        _hadHoldAction = _holdActionOccurred;
        // Calculate press duration from debounced timestamps
        _lastPressDuration = now - _pressStartTime;
        _wasLongPressedOnRelease = _lastPressDuration >= _longPressTime;
        // Reset hold and long-press state on release
        _holdTriggered = false;
        _held = false;
        _holdActionOccurred = false;
        _longPressed = false;
      }
      // Check for hold while pressed
      if (_buttonValue && !_holdTriggered && (now - _pressStartTime >= _holdTime)) {
        _held = true;
        _holdTriggered = true;
      }
      // Check for long-press (continuous state while held past threshold)
      if (_buttonValue && (now - _pressStartTime >= _longPressTime)) {
        _longPressed = true;
      }
      // Check for confirmed single-click (pending + released + window expired)
      if (_clickPending && !_buttonValue && (now - _prevPressTime) >= _doubleClickTime) {
        _singleClicked = true;
        _clickPending = false;
        _prevPressTime = 0;
      }
      setValue(val);
      return val;
    }

    /** Slow-turn reduction from 0 (absolute, default) to 1 (99% reduction).
     * Fast sweeps recover full speed. Set before selecting the pickup bank.
     */
    void setPotSensitivity(float amount) {
      amount = constrain(amount, 0.0f, 0.99f);
      if (amount == _potSensitivity) return;
      _potSensitivity = amount;
      _physicalPot = -1;
      _finePot = _potValue;
    }

    /** Restore a fractional pickup target in the selected bank (0 to 1). */
    void setPotPickupFloat(float value) {
      const float target = constrain(value, 0.0f, 1.0f) * 1022.0f;
      setCurrentBankValue((int)(target + 0.5f));
      setBank(_bank);
      _finePot = target;
    }

    /** Normalised reading including fractional movement. Negative codes pass through. */
    float readPotFloat() {
      const int value = readPot();
      if (value < 0) return value;
      return min(1.0f, (_potSensitivity ? _finePot : (float)value) / 1022.0f);
    }

    /** Same as readPotFloat(), returning -1 when unchanged. */
    float readPotFloatChanged() {
      const float previous = _potSensitivity ? _finePot : (float)_potValue;
      const float value = readPotFloat();
      if (value < 0) return value;
      return previous == (_potSensitivity ? _finePot : (float)_potValue) ? -1.0f : value;
    }

    /** Relative movement scale of the last accepted step, for optional detents. */
    float getPotMovementScale() const { return _potSensitivity ? _potScale : 1.0f; }

    /* Read the potentiometer value
    * @return The potentiometer value: 0 to 1023, or -1 if bank has been changed
    */
    inline
    int readPot() {
      if (_controlType != _POT) {
        setControl(_POT);
      }

      // Take 4 samples with settling time
      int samples[4];
      for (int s = 0; s < 4; s++) {
        samples[s] = analogRead(_pin);
        if (s < 3) delayMicroseconds(10);
      }
      // Optimal 4-element sort using comparison network (5 swaps vs 6 for bubble)
      #define SORT_SWAP(a,b) if(samples[a]>samples[b]){int t=samples[a];samples[a]=samples[b];samples[b]=t;}
      SORT_SWAP(0,1); SORT_SWAP(2,3); SORT_SWAP(0,2); SORT_SWAP(1,3); SORT_SWAP(1,2);
      #undef SORT_SWAP

      // Detect floating/disconnected pin - samples too erratic
      int sampleSpread = samples[3] - samples[0];  // max - min (sorted)
      if (sampleSpread > _maxSampleSpread) {
        return -3;  // unstable reading, likely floating pin
      }

      // Sticky edges - lock to 0 or 1023 when all samples are near extremes
      if (samples[3] < 30) {  // all samples below 30 (sorted, so [3] is max)
        responsiveValue = 0;
        smoothValue = 0;
        int retVal = 0;
        if (_potSensitivity) return adaptivePot(retVal);
        retVal = checkBank(retVal);
        if (retVal >= 0) setValue(retVal);
        return retVal;
      }
      if (samples[0] > 4065) {  // all samples above 4065 (sorted, so [0] is min)
        responsiveValue = 511;
        smoothValue = 511;
        int retVal = 1022;
        if (_potSensitivity) return adaptivePot(retVal);
        retVal = checkBank(retVal);
        if (retVal >= 0) setValue(retVal);
        return retVal;
      }

      int readValue = samples[1] + samples[2];  // middle two values
      responsiveUpdate(readValue >> 4);
      int retVal = responsiveValue * 2;

      // Capture actual pot position for bank/latch tracking (before slew distorts it)
      // Snap edges to ensure consistent values despite ADC noise at extremes
      int bankVal = retVal;
      if (retVal < 20) bankVal = 0;
      else if (retVal > 1003) bankVal = 1022;

      // Retain fine steps near the ends. The sticky ADC branches handle the stops.
      if (_potSensitivity) return adaptivePot(retVal);

      // Output hysteresis - suppress small fluctuations except near edges
      if (abs(retVal - _potValue) < _potHysteresis && retVal > 2 && retVal < 1020) {
        retVal = _potValue;
      }

      // slew reading to smooth out rapid changes and increase reported resolution
      float slewVal = slew((float)_potValue, (float)retVal, 0.5f);
      retVal = (int)(slewVal + 0.5f);

      if (readValue == 0) {
        retVal = min(checkBank(bankVal), retVal);
      } else retVal = checkBank(bankVal);
      if (retVal >= 0) setValue(retVal);
      return retVal;
    }

    /* Read the potentiometer value only if it has changed
     * Combines readPot() with change detection for cleaner code
     * @return The potentiometer value (0-1023) if changed, -1 if unchanged,
     *         or negative error codes from readPot() (-2 latched, -3 unstable)
     */
    inline
    int readPotChanged() {
      int prevVal = _potValue;
      int newVal = readPot();
      if (newVal < 0) return newVal;  // Pass through error codes (-1, -2, -3)
      if (newVal == prevVal) return -1;  // No change
      return newVal;
    }

    /* Read the switch value */
    inline
    int readSwitch() {
      if (_controlType != _SWITCH) {
        setControl(_SWITCH);
      }
      int val = digitalRead(_pin);
      val = checkBank(val);
      if (val >= 0) setValue(val);
      return val;
    }

    /* Is switch in the On position? */
    bool isSwitchedOn() {
      readSwitch();
      return _switchValue;
    }

    /* Read the control based on the set type */
    int read() {
      if (_controlType == 0) return readTouch();
      if (_controlType == 1) return readPot();
      if (_controlType == 2) return readButton();
      if (_controlType == 3) return readSwitch();
      if (_controlType == 4) return readMuxButton();
      if (_controlType == _ENCODER) return readEncoder();
      return 0; // just in case
    }

    /* Return the read value if changed, otherwise return -1 */
    int readChanged() {
      // Serial.println("readChanged");
      int returnVal = -1;
      if (_controlType == 0) {
        int prevVal = _prevTouchValue;
        int newVal = readTouch();
        if (newVal != prevVal) returnVal = newVal;
      }
      if (_controlType == 1) {
        int prevVal = _potValue;
        int newVal = readPot();
        if (newVal != prevVal) returnVal = newVal;
      }
      if (_controlType == 2) {
        int newVal = readButton();
        if (newVal != _prevButtonValue) {
          returnVal = newVal;
          _prevButtonValue = newVal;
        }
      }
      if (_controlType == 3) {
        int8_t prevVal = _switchValue;
        int8_t newVal = readSwitch();
        if (newVal != prevVal) returnVal = newVal;
      }
      if (_controlType == 4) {
        int newVal = readMuxButton();
        if (newVal != _prevButtonValue) {
          returnVal = newVal;
          _prevButtonValue = newVal;
        }
      }
      if (_controlType == _ENCODER) {
        _encoderPrevPosition = _encoderPosition;
        readEncoder();
        if (_encoderPosition != _encoderPrevPosition) returnVal = _encoderPosition;
      }
      return returnVal;
    }

    /* Return the control value on the controller type */
    int getValue() {
      return _bankValues[_bank]; 
    }

    /* Sepcify the control value on the controller type */
    void setValue(int type, int val) {
      val = max(0, min(1024, val));
      _bankValues[_bank] = val;
      _controlType = type;
      if (_controlType == 0) _touchValue = val;
      if (_controlType == 1) _potValue = val;
      // Note: _buttonValue for types 2 and 4 is managed by readButton/readMuxButton
      // state machine (press/release blocks). Don't overwrite it here.
      if (_controlType == 3) _switchValue = val;
      if (_controlType == _ENCODER) _encoderPosition = constrain(val, _encoderMin, _encoderMax);
    }

    /* Sepcify the control value on the controller type */
    void setValue(int val) {
      setValue(_controlType, val);
    }

    // banks
    /* Ensure bank array has capacity for the required number of banks.
    *  Dynamically grows the array if needed, preserving existing values.
    */
    void ensureBankCapacity(int requiredBanks) {
      if (requiredBanks <= _numBanks) return;

      // Allocate new array
      int* newValues = new int[requiredBanks];

      // Copy existing values
      for (int i = 0; i < _numBanks; i++) {
        newValues[i] = _bankValues[i];
      }
      // Initialize new slots to 0
      for (int i = _numBanks; i < requiredBanks; i++) {
        newValues[i] = 0;
      }

      // Free old array and use new one
      if (_bankValues != nullptr) {
        delete[] _bankValues;
      }
      _bankValues = newValues;
      _numBanks = requiredBanks;
    }

    /* Setup the number of banks.
    *  Grows array if needed, resets all bank values to 0.
    */
    void initBanks(int numBanks) {
      ensureBankCapacity(numBanks);
      for (int i = 0; i < _numBanks; i++) {
        _bankValues[i] = 0;
      }
      _bank = 0;
    }

    /* Choose the current bank - grows array if needed */
    void setBank(uint8_t bank) {
      if (bank >= _numBanks) {
        ensureBankCapacity(bank + 1);
      }
      _bank = bank;
      _bankChanged = true;
      _latchAbove = false;
      _latchBelow = false;
      _prevLatchedValue = -1;  // reset movement tracking
      // Sync _potValue with new bank's value to ensure hysteresis works correctly
      _potValue = _bankValues[_bank];
      _finePot = _potValue;
      _physicalPot = -1;
      if (_potSensitivity) {
        _firstLatchValue = -1;
        _firstLatchChanged = false;
      }
      // Serial.println("Bank changed. Current bank: " + String(_bank) + " Value: " + String(getValue()));
    }

    /* Get the current bank */
    int getBank() {
      return _bank;
    }

    /* Set the current bank's value */
    void setCurrentBankValue(int val) {
      setBankValue(_bank, val);
    }

    /* Set a particular bank's value - grows array if needed */
    void setBankValue(int bank, int val) {
      if (bank >= _numBanks) {
        ensureBankCapacity(bank + 1);
      }
      _bankValues[bank] = val;
    }

    /* Get the current bank's value */
    int getCurrentBankValue() {
      return getValue();
    }

    /* Get a particular bank's value (returns 0 if bank not yet allocated) */
    int getBankValue(int bank) {
      if (bank >= _numBanks) return 0;
      return _bankValues[bank];
    }

    /* Set the changed status of a bank */
    void setBankChanged(bool val) {
      _bankChanged = val;
    }

    // Latching API

    /** Enable or disable latching when changing banks.
     * When enabled (default), pot values are ignored after bank change until
     * the physical pot position crosses the stored bank value.
     * When disabled, pot values update immediately on bank change.
     * @param enabled true to enable latching, false to disable
     */
    void setLatchEnabled(bool enabled) {
      _latchEnabled = enabled;
      if (!enabled) {
        releaseLatch();
      }
    }

    /** Check if latching is enabled */
    bool isLatchEnabled() {
      return _latchEnabled;
    }

    /** Manually release the current latch.
     * Allows pot values to update immediately without needing to
     * cross the stored bank value threshold.
     */
    void releaseLatch() {
      _bankChanged = false;
      _latchAbove = true;
      _latchBelow = true;
      _firstLatchValue = -1;
      _firstLatchChanged = false;
      _prevLatchedValue = -1;
    }

    /** Check if currently latched (waiting for pot to cross threshold).
     * @return true if latched and ignoring pot movements, false if updating normally
     */
    bool isLatched() {
      return _bankChanged && !(_latchAbove && _latchBelow && _firstLatchChanged);
    }

  private:

    uint8_t _pin = 0;
    int _touchValue = 0; // 0 - 1023
    int8_t _touchState = false; // 0 or 1, true is touched
    int8_t _buttonValue = 0; // 0 or 1, true (1) is pressed
    int8_t _prevButtonValue = 0;
    // Double-click detection (uses press-to-press timing for reliability)
    unsigned long _prevPressTime = 0;  // timestamp of previous button press
    unsigned long _lastReleaseTime = 0;  // timestamp of last button release
    unsigned long _doubleClickTime = 350;  // ms window for double-click detection
    bool _doubleClicked = false;  // flag set when double-click detected (cleared on isDoubleClicked())
    bool _wasDoubleClicked = false;  // persistent flag (cleared on next button read, not on check)
    bool _singleClicked = false;  // flag set when single-click confirmed
    bool _clickPending = false;  // true if waiting to confirm single vs double click
    unsigned long _lastPressDuration = 0;  // duration of last press (ms)
    // Hold detection
    unsigned long _pressStartTime = 0;  // timestamp when button was pressed
    unsigned long _holdTime = 500;  // ms to trigger hold
    bool _held = false;  // flag set when hold detected
    bool _holdTriggered = false;  // ensures hold only triggers once per press
    bool _wasHeldOnRelease = false;  // preserved hold state for release detection
    bool _wasLongPressedOnRelease = false;  // preserved long-press state for release detection
    bool _holdActionOccurred = false;  // external action during hold
    bool _hadHoldAction = false;  // preserved action state for release detection
    // Long-press detection (continuous state while held past threshold)
    unsigned long _longPressTime = 1000;  // ms to trigger long-press
    bool _longPressed = false;  // true while button held past long-press threshold
    // Button debouncing
    unsigned long _debounceTime = 20;  // ms debounce window
    unsigned long _lastButtonChangeTime = 0;  // when raw state last changed
    int8_t _rawButtonState = 1;  // raw (undebounced) button reading
    int8_t _debouncedButtonState = 1;  // stable debounced state (1 = released)
    int _minTouchValue = 1024; 
    int _maxTouchValue = 0; 
    int _prevTouchValue = 0;
    uint8_t _controlType = 0; // 0 = touch, 1 = pot, 2 = button, 3 = switch, 4 = muxButton
    float _potSensitivity = 0, _finePot = 0, _potScale = 1;
    int _physicalPot = -1;
    uint32_t _potMovedAt = 0;

    int adaptivePot(int physical) {
      const bool pickup = _bankChanged && _latchEnabled;
      const int accepted = checkBank(physical);
      if (accepted < 0) return accepted;
      const uint32_t now = micros();
      if (_physicalPot < 0 || pickup) {
        _potScale = 1;
        if (!pickup) _finePot = physical;
      } else {
        const int delta = physical - _physicalPot;
        if (!delta || (abs(delta) < _potHysteresis && physical != 0 && physical != 1022))
          return _potValue;
        // Measure between accepted movements. Ignore idle time beyond 120 ms.
        uint32_t elapsed = now - _potMovedAt;
        if (elapsed > 120000) elapsed = 120000;
        const float speed = abs(delta) * 1000000.0f / (elapsed + 1);
        float fast = constrain((speed - 120.0f) / 880.0f, 0.0f, 1.0f);
        fast *= fast * (3.0f - 2.0f);
        _potScale = 1.0f - _potSensitivity * (1.0f - fast);
        _finePot += delta * _potScale;
        // Close accumulated offset on a sweep, never moving against the turn.
        const float gap = physical - _finePot;
        if (gap * delta > 0)
          _finePot += fast * constrain(gap, -(float)abs(delta), (float)abs(delta));
      }
      if (physical == 0 || physical == 1022) _finePot = physical;
      _finePot = constrain(_finePot, 0.0f, 1022.0f);
      _physicalPot = physical;
      _potMovedAt = now;
      const int result = (int)(_finePot + 0.5f);
      setValue(result);
      return result;
    }

    int _potValue = 0; // 0 - 1023
    int _potHysteresis = 3; // Minimum change required to report new value (default 3, increase for less jitter)
    int8_t _switchValue = 0; // 0 - 1
    const static uint8_t _TOUCH = 0;
    const static uint8_t _POT = 1;
    const static uint8_t _BUTTON = 2;
    const static uint8_t _SWITCH = 3;
    const static uint8_t _MUX_BUTTON = 4;
    const static uint8_t _ENCODER = 5;
    int _numBanks = 0;
    int* _bankValues = nullptr;  // Dynamic allocation - grows as needed
    uint8_t _bank = 0;
    bool _bankChanged = true;
    bool _latchEnabled = true;  // Enable/disable latching on bank change
    bool _latchBelow = false;
    bool _latchAbove = false;
    int _firstLatchValue = -1;
    bool _firstLatchChanged = false;
    int _prevLatchedValue = -1;  // Track previous value while latched for movement detection
    // responsive read variables
    int analogResolution = 512; // 0-511 input range from readPot() >>4 shift
    float snapMultiplier = 0.05; // 0.01
    bool sleepEnable = true;
    float activityThreshold = 4.0;
    bool edgeSnapEnable = true;
    int _maxSampleSpread = 50;  // max allowed spread between min/max samples (detects floating pins)
    float smoothValue = 0.0;
    unsigned long lastActivityMS = 0;
    float errorEMA = 0.0;
    bool sleeping = false;
    int rawValue = 0;
    int responsiveValue = 0;
    int prevResponsiveValue = 0;
    bool responsiveValueHasChanged = false;
    bool _firstRead = true;
    uint8_t _muxControlPins[3] = {0};  // Static allocation (was dynamic new uint8_t[])
    uint8_t _muxChannel = 0;
    // Encoder
    uint8_t _encoderPinB = 0;
    uint8_t _encoderButtonPin = 0;
    bool _encoderHasButton = false;
    uint8_t _encState = 0;          // Previous 2-bit Gray code state
    int8_t _encAccum = 0;           // Sub-detent step accumulator
    int8_t _encStepsPerDetent = 4;  // Configurable (most encoders = 4)
    int _encoderPosition = 0;
    int _encoderPrevPosition = 0;   // For readChanged()
    int _encoderMin = 0;
    int _encoderMax = 100;          // Sensible default
    // Acceleration
    bool _encAccelEnabled = false;
    float _encAccelFactor = 5.0;    // Max multiplier at full speed
    unsigned long _encAccelThreshold = 200; // ms — detent intervals below this trigger acceleration
    uint32_t _encLastDetentTime = 0;        // microseconds; unsigned subtraction handles rollover
    bool _encHasLastDetent = false;
    bool encoderToWrap = false;              // Wrap encoder position at range boundaries
    uint16_t _touchBaseline = 65535;  // Start high, will be reduced by actual readings
    // Touch hysteresis and debouncing
    int16_t _touchOnThreshold = 22;    // Higher threshold to turn ON (prevents false triggers)
    int16_t _touchOffThreshold = 16;   // Threshold to turn OFF - raised from 8 to handle capacitive coupling when multiple pads touched
    uint8_t _touchDebounceCount = 0;   // Counter for consecutive consistent readings
    uint8_t _touchDebounceReads = 4;   // Required consecutive reads (4 reads × 4ms = ~16ms debounce)
    uint16_t _baselineDriftCounter = 0;      // Counter for slow baseline adaptation
    int16_t _prevTouchDelta = 0;             // Previous delta for retrigger detection
    int16_t _retriggerThreshold = 15;        // Min per-read drop to detect rapid lift (0 = disabled)
    bool _touchRetriggered = false;          // Flag set when rapid retrigger detected
    bool _touchDipSeen = false;              // Dip detected, waiting for recovery
    unsigned long _touchOnTime = 0;          // millis() when touch state last went ON
    uint16_t _touchMinHoldMs = 30;           // Minimum hold time (ms) - suppresses coupling-induced false releases

    /** Read encoder push button using the same debounce + gesture state machine as readButton().
    * Updates _buttonValue, _held, _doubleClicked, _singleClicked, etc.
    */
    void readEncoderButton() {
      int rawVal = digitalRead(_encoderButtonPin);
      unsigned long now = millis();

      // Debouncing
      if (rawVal != _rawButtonState) {
        _lastButtonChangeTime = now;
        _rawButtonState = rawVal;
      }

      int val = _debouncedButtonState;
      if ((now - _lastButtonChangeTime) >= _debounceTime) {
        if (_rawButtonState != _debouncedButtonState) {
          _debouncedButtonState = _rawButtonState;
          val = _debouncedButtonState;
        }
      }

      if (val == 0 && _buttonValue == false) {
        _buttonValue = true;
        multiControlAnyButtonPressed += 1;
        _singleClicked = false;
        _wasDoubleClicked = false;
        _wasLongPressedOnRelease = false;
        _lastPressDuration = 0;
        if (_prevPressTime > 0 && (now - _prevPressTime) < _doubleClickTime) {
          _doubleClicked = true;
          _wasDoubleClicked = true;
          _clickPending = false;
          _prevPressTime = 0;
        } else {
          _clickPending = true;
          _prevPressTime = now;
        }
        _pressStartTime = now;
        _holdTriggered = false;
        _held = false;
        _wasHeldOnRelease = false;
        _holdActionOccurred = false;
        _hadHoldAction = false;
      }
      if (val == 1 && _buttonValue == true) {
        _buttonValue = false;
        multiControlAnyButtonPressed -= 1;
        _lastReleaseTime = now;
        _wasHeldOnRelease = _holdTriggered;
        _hadHoldAction = _holdActionOccurred;
        _lastPressDuration = now - _pressStartTime;
        _wasLongPressedOnRelease = _lastPressDuration >= _longPressTime;
        _holdTriggered = false;
        _held = false;
        _holdActionOccurred = false;
        _longPressed = false;
      }
      if (_buttonValue && !_holdTriggered && (now - _pressStartTime >= _holdTime)) {
        _held = true;
        _holdTriggered = true;
      }
      if (_buttonValue && (now - _pressStartTime >= _longPressTime)) {
        _longPressed = true;
      }
      if (_clickPending && !_buttonValue && (now - _prevPressTime) >= _doubleClickTime) {
        _singleClicked = true;
        _clickPending = false;
        _prevPressTime = 0;
      }
    }

    /** Return a partial increment toward target from current value
    * @curr The curent value
    * @target The desired final value
    * @amt The percentage toward target (0.0 - 1.0)
    */
    inline
    float slew(float curr, float target, float amt) {
      float dist = target - curr;
      return curr + dist * amt;
    }

    /* Check if the bank has changed and if so, set the pot and switch to latch
    * so as not to update until the value passes the previous value of that bank.
    * Return negative values when the bank has changed and the value should not be updated:
    * -1 = below target, stationary
    * -2 = above target, stationary
    * -4 = below target, moved since last read
    * -5 = above target, moved since last read
    */
    int checkBank(int val) {
      // Skip latching logic if disabled
      if (!_latchEnabled) {
        _bankChanged = false;
        _prevLatchedValue = -1;
        return min(1023, val);
      }

      if (_bankChanged) {
        if(_firstLatchValue == -1) _firstLatchValue = val;
        if (val != _firstLatchValue) {
          _firstLatchChanged = true;
        }
        if (!_latchAbove) {
          if (val >= getCurrentBankValue() || (val > 1000 && getCurrentBankValue() > 1000)) {
            _latchAbove = true;
          }
        }
        if (!_latchBelow) {
          if (val <= getCurrentBankValue() || (getCurrentBankValue() == 0 && val < 10)) {
            _latchBelow = true;
          }
        }
        if (_latchAbove && _latchBelow && _firstLatchChanged) {
          _bankChanged = false;
          _firstLatchValue = -1; // reset
          _firstLatchChanged = false;
          _prevLatchedValue = -1; // reset movement tracking
        } else { // don't return anything until the bank has changed
          // Use hysteresis for movement detection to ignore jitter near edges (0 and 1023)
          bool moved = (_prevLatchedValue != -1) && (abs(val - _prevLatchedValue) > _potHysteresis);
          _prevLatchedValue = val;
          if (val < getCurrentBankValue()) {
            val = moved ? -4 : -1; // below target, moved or stationary
          } else {
            val = moved ? -5 : -2; // above target, moved or stationary
          }
        }
      } else {
        _prevLatchedValue = -1; // reset when not latched
      }
      return min(1023, val);
    }

    /* responive read functions */
    void responsiveUpdate(int rawValueRead) {
      rawValue = rawValueRead;
      if (_firstRead) {
        smoothValue = rawValue;  // sync to actual pot position on first read
        _firstRead = false;
      }
      prevResponsiveValue = responsiveValue;
      responsiveValue = getResponsiveValue(rawValue);
      responsiveValueHasChanged = responsiveValue != prevResponsiveValue;
    }

    int getResponsiveValue(int newValue) {
      if(sleepEnable && edgeSnapEnable) {
        if(newValue < activityThreshold) {
          newValue = (newValue * 2) - activityThreshold;
        } else if(newValue > analogResolution - activityThreshold) {
          newValue = (newValue * 2) - analogResolution + activityThreshold;
        }
        if(newValue < 0) newValue = 0;  // prevent negative values from edge snap
      }
      unsigned int diff = abs(newValue - smoothValue);
      errorEMA += ((newValue - smoothValue) - errorEMA) * 0.4;
      if(sleepEnable) {
        sleeping = abs(errorEMA) < activityThreshold;
      }
      if(sleepEnable && sleeping) {
        return (int)smoothValue;
      }
      float snap = snapCurve(diff * snapMultiplier);
      smoothValue += (newValue - smoothValue) * snap;
      if(smoothValue < 0.0) {
        smoothValue = 0.0;
      } else if(smoothValue > analogResolution - 1) {
        smoothValue = analogResolution - 1;
      }
      return (int)smoothValue;
    }

    float snapCurve(float x) {
      float y = 1.0 / (x + 1.0);
      y = (1.0 - y) * 2.0;
      if(y > 1.0) {
        return 1.0;
      }
      return y;
    }

    /** Set max allowed sample spread for floating pin detection
     * @param spread Max difference between min/max of 4 samples (default 150)
     *               Set to 4096 to disable floating pin detection
     */
    void setMaxSampleSpread(int spread) {
      _maxSampleSpread = spread;
    }

    // Set to MUX control pins for the current channel
    void muxWrite() {
      for (int i = 0; i < 3; i++) {
        int pinState = bitRead(_muxChannel, i);
        digitalWrite(_muxControlPins[i], pinState);
      }
    }

};

#endif /* MULTICONTROL_H_ */
