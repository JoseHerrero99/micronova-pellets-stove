/**
 * @file IStoveComm.h
 * @brief Interface for stove communication layer abstraction
 * 
 * Defines the abstract interface for communicating with Micronova pellet stoves.
 * This allows for multiple implementations (real hardware, simulation, testing mocks)
 * while maintaining a consistent API for the controller layer.
 */

#pragma once

#include <Arduino.h>

/**
 * @struct CommStats
 * @brief Counters describing the health of the serial link
 */
struct CommStats {
  uint32_t reads = 0;          ///< Read requests made
  uint32_t ok = 0;             ///< Reads that returned a valid frame
  uint32_t retries = 0;        ///< Extra attempts needed
  uint32_t timeouts = 0;       ///< Attempts with no (or a partial) answer
  uint32_t badChecksum = 0;    ///< Attempts with a corrupted answer
  uint32_t extraBytes = 0;     ///< Frames received with leading garbage bytes
  uint32_t writes = 0;         ///< Write frames sent
  uint32_t lastOkMs = 0;       ///< millis() of the last valid read (0 = never)
};

/**
 * @class IStoveComm
 * @brief Abstract interface for stove communication
 * 
 * Provides memory access methods for reading/writing RAM and EEPROM
 * on Micronova-based pellet stove controllers. Implementations handle
 * the low-level protocol details.
 */
class IStoveComm {
public:
  /**
   * @brief Virtual destructor for proper cleanup of derived classes
   */
  virtual ~IStoveComm() {}
  
  /**
   * @brief Initialize communication hardware
   * @param rxPin UART RX pin number
   * @param txPin UART TX pin number
   * @param enPin RS485 transceiver enable pin (for half-duplex control)
   */
  virtual void begin(int rxPin, int txPin, int enPin) = 0;
  
  /**
   * @brief Read one byte from stove RAM
   * @param address RAM address to read (0x00-0xFF)
   * @param value receives the data byte (checksum already stripped and verified)
   * @return true when a valid answer was received (after retries)
   */
  virtual bool readRAM(uint8_t address, uint8_t& value) = 0;
  
  /**
   * @brief Read one byte from stove EEPROM
   * @param address EEPROM address to read (0x00-0xFF)
   * @param value receives the data byte
   * @return true when a valid answer was received (after retries)
   */
  virtual bool readEEPROM(uint8_t address, uint8_t& value) = 0;
  
  /**
   * @brief Write a byte to stove RAM
   * @param address RAM address to write (0x00-0xFF)
   * @param data Byte value to write
   */
  virtual void writeRAM(uint8_t address, uint8_t data) = 0;
  
  /**
   * @brief Write a byte to stove EEPROM
   * @param address EEPROM address to write (0x00-0xFF)
   * @param data Byte value to write
   */
  virtual void writeEEPROM(uint8_t address, uint8_t data) = 0;
  
  /**
   * @brief Check if RX line is currently enabled
   * @return true if receiving is enabled, false otherwise
   */
  virtual bool isRXEnabled() = 0;

  /** @brief Snapshot of the link counters */
  virtual CommStats stats() = 0;

  /** @brief Print every frame sent/received on the debug serial */
  virtual void setDebug(bool on) = 0;
};
