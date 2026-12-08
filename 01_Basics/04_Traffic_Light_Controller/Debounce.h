// Debounce.h
// Polled input debouncer for buttons and digital sensors.
//
// A mechanical contact bounces for a few milliseconds when it changes state.
// The input is only accepted as changed once the raw reading has stayed the
// same for debounceMs. Call update() on every pass of loop().
//
// Copied into each sketch that uses it. Canonical copy: docs/shared/Debounce.h

#pragma once
#include <Arduino.h>

class Debounced {
 public:
  // activeLow = true: the input reads LOW when "active" (button to GND with
  // the internal pull-up, or a sensor module that pulls its output low).
  Debounced(uint8_t pin, bool activeLow = true, uint16_t debounceMs = 30)
      : pin_(pin), activeLow_(activeLow), debounceMs_(debounceMs) {}

  void begin() {
    pinMode(pin_, activeLow_ ? INPUT_PULLUP : INPUT);
    stable_ = lastRaw_ = readActive();
    lastChange_ = millis();
  }

  void update() {
    bool raw = readActive();
    uint32_t now = millis();
    if (raw != lastRaw_) {
      lastRaw_ = raw;
      lastChange_ = now;
    }
    if (raw != stable_ && (uint32_t)(now - lastChange_) >= debounceMs_) {
      stable_ = raw;
      if (stable_) pressedFlag_ = true;
      else releasedFlag_ = true;
    }
  }

  bool active() const { return stable_; }

  // Each of these returns true once per event, then clears itself.
  bool pressed() {
    bool p = pressedFlag_;
    pressedFlag_ = false;
    return p;
  }
  bool released() {
    bool r = releasedFlag_;
    releasedFlag_ = false;
    return r;
  }

 private:
  bool readActive() const {
    bool level = digitalRead(pin_) == HIGH;
    return activeLow_ ? !level : level;
  }

  uint8_t pin_;
  bool activeLow_;
  uint16_t debounceMs_;
  bool stable_ = false;
  bool lastRaw_ = false;
  bool pressedFlag_ = false;
  bool releasedFlag_ = false;
  uint32_t lastChange_ = 0;
};
