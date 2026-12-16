/**
 * @file StoveComm.h
 * @brief Hardware communication layer for Micronova pellet stove controllers
 * 
 * Implements the IStoveComm interface for real hardware communication via UART.
 * Handles the Micronova protocol including checksums, timing, and RX/TX line switching.
 */

#pragma once

#include <Arduino.h>
#include "IStoveComm.h"
#include "Config.h"
#include "Logging.h"
#include <HardwareSerial.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

/**
 * @class StoveComm
 * @brief Hardware UART communication implementation for Micronova protocol
 * 
 * Wire format (1200 baud, 8N2):
 *  - read : TX [0x00|0x20, addr]            RX [checksum, value], checksum = addr + value
 *  - write: TX [0x80|0xA0, addr, value, checksum], checksum = sum of the first three
 *
 * Features:
 *  - Thread-safe operations via FreeRTOS mutex (a whole request/answer is atomic)
 *  - Answers are validated (length and checksum) and retried on failure
 *  - Input is flushed before each request so stale bytes never pollute an answer
 *  - Link statistics for diagnostics
 */
class StoveComm : public IStoveComm {
public:
  StoveComm();
  
  void begin(int rxPin, int txPin, int enPin) override;
  bool readRAM(uint8_t address, uint8_t& value) override;
  bool readEEPROM(uint8_t address, uint8_t& value) override;
  void writeRAM(uint8_t address, uint8_t data) override;
  void writeEEPROM(uint8_t address, uint8_t data) override;
  bool isRXEnabled() override { return _rxEnabled; }
  CommStats stats() override;
  void setDebug(bool on) override { _debug = on; }

private:
  /** @brief One request/answer exchange; retries until valid or out of attempts */
  bool readFromStove(uint8_t location, uint8_t addr, uint8_t& value);

  /** @brief Single attempt. Result: 0 ok, 1 timeout/short, 2 bad checksum */
  int readOnce(uint8_t location, uint8_t addr, uint8_t& value);

  void writeToStove(uint8_t location, uint8_t address, uint8_t data);
  static uint8_t checksum(uint8_t a, uint8_t b, uint8_t c) { return (uint8_t)(a + b + c); }
  void enableRx();
  void disableRx();

  int _rxPin;
  int _txPin;
  int _enPin;
  HardwareSerial* _serial;
  SemaphoreHandle_t _serialMutex;
  volatile bool _rxEnabled = false;
  volatile bool _debug = false;
  CommStats _stats;
};
