/**
 * @file SimStoveComm.h
 * @brief Simulated stove for development without hardware
 *
 * Behaves like the real Micronova board, including its quirks, so the control
 * logic can be exercised realistically:
 *  - Answers use the real [checksum, value] frame (the checksum is validated upstream).
 *  - The first power key press only wakes the display; later ones change the level,
 *    and the new level is reflected in RAM a couple of seconds after the last press.
 *  - Switching off needs the ON/OFF key to be held (many consecutive presses).
 *  - Any state code can be forced (including alarms) with simstate.
 */

#pragma once

#include <Arduino.h>
#include "IStoveComm.h"
#include "Config.h"
#include "Logging.h"

class SimStoveComm : public IStoveComm {
public:
  SimStoveComm();

  void begin(int rxPin, int txPin, int enPin) override;
  bool readRAM(uint8_t address, uint8_t& value) override;
  bool readEEPROM(uint8_t address, uint8_t& value) override;
  void writeRAM(uint8_t address, uint8_t data) override;
  void writeEEPROM(uint8_t address, uint8_t data) override;
  bool isRXEnabled() override { return true; }
  CommStats stats() override { return _stats; }
  void setDebug(bool on) override { _debug = on; }

  /** @brief Advance state transitions (call periodically) */
  void simulateLoop();

  /** @brief Force a raw state code (0-10 known, anything else = unknown code) */
  void forceState(uint8_t st);
  /** @brief Force the power level (1-5) */
  void forcePower(uint8_t p);
  /** @brief Set the base ambient temperature */
  void forceTempBase(int t);
  /** @brief When enabled every read fails (as if the cable was unplugged) */
  void enableFailureMode(bool en);

private:
  float ambientTempCalc() const;
  void advance();

  uint32_t _lastStateChangeMs = 0;
  uint32_t _startMs = 0;
  uint8_t _state = 0;
  uint8_t _power = 1;
  uint8_t _powerPending = 1;
  uint32_t _powerApplyAt = 0;
  uint32_t _displayAwakeUntil = 0;
  uint32_t _lastOffPressMs = 0;
  uint8_t _offPresses = 0;
  float _ambientBase = 20.0f;
  bool _failureMode = false;
  bool _debug = false;
  CommStats _stats;

  uint32_t _tStarting = 10000;
  uint32_t _tLoading = 10000;
  uint32_t _tFire = 15000;
};
