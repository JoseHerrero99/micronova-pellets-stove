/**
 * @file StoveController.h
 * @brief High-level pellet stove control and state management
 * 
 * Provides the main control logic for Micronova pellet stove operations including
 * power management, state monitoring, safety enforcement, and auto-shutdown features.
 * Acts as the primary interface between user commands and hardware communication.
 *
 * Threading model: everything that WRITES to the stove (startStove, requestShutdown,
 * setPowerLevel) must run in the communication task (see TaskManager) so key presses
 * never interleave. poll() only reads. Other tasks go through the command queue.
 */

#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "IStoveComm.h"
#include "Config.h"
#include "Logging.h"

// ============================================================================
// ENUMERATIONS
// ============================================================================

/**
 * @enum StoveRunState
 * @brief Operating states of the pellet stove
 *
 * Values 0-10 are exactly the raw state byte read from RAM 0x21 (see the
 * Micronova reverse-engineering projects). Anything above 10 is reported as
 * ALARM_OTHER, and unrecognised codes keep their raw value in StoveStatus.
 */
enum StoveRunState : uint8_t {
  STOVE_OFF = 0,                  ///< Stove is completely off
  STOVE_STARTING = 1,             ///< Ignition sequence in progress
  STOVE_LOADING_PELLET = 2,       ///< Loading pellets into burn chamber
  STOVE_FIRE_PRESENT = 3,         ///< Ignition / fire detected, warming up
  STOVE_WORKING = 4,              ///< Normal operating mode
  STOVE_BRAZIER_CLEAN = 5,        ///< Periodic brazier cleaning while working
  STOVE_FINAL_CLEAN = 6,          ///< Final cleaning cycle before shutdown
  STOVE_STANDBY = 7,              ///< Room temperature reached, waiting
  STOVE_ALARM_NO_PELLET = 8,      ///< Alarm: out of pellets
  STOVE_ALARM_IGNITION_FAIL = 9,  ///< Alarm: ignition failed
  STOVE_ALARM_OTHER = 10,         ///< Any other alarm (code in rawStateValue)
  STOVE_UNDEFINED = 255           ///< No valid reading yet
};

/** @brief True for the alarm states */
inline bool stoveIsAlarm(StoveRunState s) {
  return s == STOVE_ALARM_NO_PELLET || s == STOVE_ALARM_IGNITION_FAIL || s == STOVE_ALARM_OTHER;
}

/** @brief Outcome of a shutdown request */
enum class ShutdownResult : uint8_t {
  Ok,            ///< Stove entered final cleaning / is off
  DeniedSafety,  ///< Minimum on-time not elapsed (auto-shutdown scheduled instead)
  NotConfirmed,  ///< Command sent but the state did not change
  AlreadyOff     ///< Already off or already shutting down
};

/** @brief Outcome of a power level request */
enum class PowerResult : uint8_t {
  Ok,          ///< Level reached
  Deferred,    ///< Stove is igniting: level will be applied once it is working
  Failed,      ///< Could not reach the level (see event)
  NotRunning   ///< Stove is off / not in a state that accepts the request
};

// ============================================================================
// DATA STRUCTURES
// ============================================================================

/**
 * @struct StoveStatus
 * @brief Complete snapshot of stove operational status
 */
struct StoveStatus {
  StoveRunState state;                    ///< Current operating state
  uint8_t rawStateValue;                  ///< Raw state byte from the stove
  uint8_t powerLevel;                     ///< Current power level (1-5)
  float ambientTemp;                      ///< Ambient temperature in °C
  bool canShutdown;                       ///< Whether safe shutdown is allowed
  bool commOk;                            ///< Serial link to the stove is healthy
  uint32_t msSinceOn;                     ///< Milliseconds since stove turned on
  uint32_t msRemainingToAllowShutdown;    ///< Milliseconds until safe shutdown allowed
};

/** @brief Callback used to report notable events (level: "info" | "warn" | "error") */
typedef void (*StoveEventSink)(const char* level, const char* text);

// ============================================================================
// CONTROLLER CLASS
// ============================================================================

class StoveController {
public:
  StoveController();
  
  /**
   * @brief Initialize controller with communication interface
   * @param comm Pointer to IStoveComm implementation (hardware or simulation)
   */
  void begin(IStoveComm* comm);

  /** @brief Set the function that receives notable events (alarms, failures...) */
  void setEventSink(StoveEventSink sink) { _eventSink = sink; }
  
  /**
   * @brief Poll stove for current status (call periodically, read-only)
   *
   * Reads state, power and temperature, tracks link health and evaluates the
   * auto-shutdown deadline. Never writes to the stove.
   */
  void poll();
  
  /**
   * @brief Start the stove and wait for confirmation
   * @return true if the stove is (now) running, false if it did not react
   *
   * Does nothing if the stove is already on. Retries the command up to 3 times,
   * checking the state in between. Blocks for up to ~20 s.
   */
  bool startStove();
  
  /**
   * @brief Request stove shutdown
   * @return see ShutdownResult
   *
   * Denied while the minimum on-time has not elapsed. Otherwise holds the
   * ON/OFF key and verifies that the stove enters its final cleaning cycle.
   * Not retried automatically: the key is a toggle, so a second press after a
   * slow reaction could switch the stove back on.
   */
  ShutdownResult requestShutdown();
  
  /**
   * @brief Set target power level (1-5), whether the stove is on or off
   * @return see PowerResult
   *
   * The level is remembered (non-volatile) and used at every start. Working: closed loop
   * (press, wait, read back, correct up to POWER_MAX_ROUNDS times). Igniting: kept and applied
   * once WORKING (see takePendingPower()). Off: one verified attempt right away; if the stove
   * ignores keys while off, the level is applied at the next start (Deferred).
   */
  PowerResult setPowerLevel(uint8_t level);

  /** @brief Options for the next start: power level (0 = remembered one) and auto-off minutes (0 = none) */
  void setStartOptions(uint8_t power, uint32_t minutes);

  /** @brief Level that will be used at the next start (remembered) */
  uint8_t desiredPower() const { return _desiredPower; }

  /** @brief Text currently shown on the stove's own display (empty if never read) */
  String displayText();

  /**
   * @brief Set the thermostat setpoint, whether the stove is on or off
   * @param degrees whole degrees C (e.g. 21), clamped to TARGET_TEMP_MIN_C..MAX
   * @return true when the stove confirms the new value (read back from its EEPROM)
   *
   * Same menu behaviour as the power keys: the first press opens "SET TEMPERATURA", every further
   * press moves the setpoint by 1 C (wrapping 40 -> 7), so it sends |difference| + 1 presses, waits
   * for the menu to close (the EEPROM is only updated then) and verifies.
   */
  bool setTargetTemp(uint8_t degrees);

  /** @brief Thermostat setpoint in degrees C (0 = not read yet) */
  uint8_t targetTemp() const { return _targetRaw; }
  uint16_t fanRpm() const { return _fanRpm; }

  /** @brief Lifetime statistics (persisted): hours with the stove on and number of starts */
  float onHours() const { return (_onSeconds + _onMs / 1000UL) / 3600.0f; }
  uint32_t starts() const { return _starts; }

  /** @brief Hours spent in each power level (index 0 = level 1) while burning, for a pellet estimate */
  float levelHours(uint8_t idx) const { return idx < 5 ? (_lvlSec[idx] + (idx == _lvlCur ? _lvlMs / 1000UL : 0)) / 3600.0f : 0.0f; }

  /** @brief "Switch off when the room reaches X C" (0 = disabled). RAM only, cleared once it fires. */
  void setOffAtTemp(uint8_t c){ _offAtTemp = c; }
  uint8_t offAtTemp() const { return _offAtTemp; }
  /** @brief true once when the room temperature reached the "switch off at" value and a shutdown is allowed */
  bool takeOffAtDue();

  /** @brief Things the stove's own remote cannot do */
  enum class StoveAction : uint8_t { CleanNow = 1, Restart = 3 };
  /**
   * @brief Jump to final cleaning at any time (CleanNow) or light again during the final
   *        cleaning (Restart), by writing the state register and verifying it. Measured on the
   *        real stove: both work, but the final cleaning cannot be cut short (writing 0 or
   *        holding ON/OFF is ignored / restarts), it ends when the stove has cooled down.
   * @return true when the stove reached the requested state
   */
  bool stoveAction(StoveAction a);

  /**
   * @brief Get a power request that was deferred until the stove is working
   * @return level to apply now, or 0 if none (poll task calls this and queues it)
   */
  uint8_t takePendingPower();
  
  /** @brief true while a start, shutdown or power adjustment is running (do not reboot/OTA) */
  bool isBusy() const { return _powerAdjustInProgress || _shutdownInProgress || _startInProgress; }

  /** @brief Internal values useful for remote analysis */
  struct DebugInfo {
    uint32_t awakeWindowMs;
    bool keysInverted;
    uint8_t pendingPower;
    bool startRequested;
    uint8_t commFails;
    bool shutdownInProgress;
    bool startInProgress;
    bool powerAdjustInProgress;
    uint32_t msSinceStateChange;
  };
  DebugInfo debugInfo() const;

  uint8_t getPowerLevel() const;
  
  /** @brief Thread-safe snapshot of everything */
  StoveStatus getStatusSnapshot();
  
  /** @brief true if the stove is in any state other than OFF */
  bool isOn() const;
  
  /** @brief true while a power adjustment is running */
  bool isPowerAdjustInProgress() const;

  /** @brief true while the serial link answers */
  bool isCommOk() const { return _commOk; }
  
  // ========================================================================
  // Auto-Shutdown Timer
  // ========================================================================
  
  /**
   * @brief Set automatic shutdown timer
   * @param minutes Number of minutes until auto-shutdown (from now)
   * @return Actual minutes set (may be adjusted for safety), or 0 if rejected
   */
  uint32_t setAutoShutdown(uint32_t minutes);
  
  void disableAutoShutdown();
  bool isAutoShutdownEnabled() const;
  uint32_t getAutoShutdownRemainingMs() const;

  /**
   * @brief Check (and clear) whether the auto-shutdown deadline has been reached
   * @return true once; the poll task then queues a SHUTDOWN command
   */
  bool takeAutoShutdownDue();

private:
  IStoveComm* _comm;
  SemaphoreHandle_t _stateMutex;
  StoveEventSink _eventSink = nullptr;
  
  // Power and State Tracking
  bool _isOn;
  StoveRunState _currentState;
  uint8_t _rawState = 0;
  bool _haveState = false;
  uint32_t _onStartMillis;
  uint32_t _lastStateChangeMillis;
  
  // Sensor Data
  float _ambientTemp;
  uint8_t _physicalPower;
  
  // Link health
  volatile bool _commOk = true;
  uint8_t _commFails = 0;
  
  // Activity flags (written by the comm task, read by the poll task)
  volatile bool _powerAdjustInProgress;
  volatile bool _shutdownInProgress;
  volatile bool _startInProgress;
  
  // Sensors beyond the room temperature
  uint8_t _targetRaw = 0;
  uint16_t _fanRpm = 0;
  uint8_t _pollCount = 0;

  // Lifetime statistics
  uint32_t _onSeconds = 0;
  uint32_t _onMs = 0;
  uint32_t _starts = 0;
  uint32_t _lastStatsTickMs = 0;
  uint32_t _lastStatsSaveMs = 0;
  bool _statsDirty = false;
  uint32_t _lvlSec[5] = {0, 0, 0, 0, 0};
  uint32_t _lvlMs = 0;
  uint8_t _lvlCur = 0;
  uint8_t _offAtTemp = 0;

  // Power handling
  uint8_t _pendingPower = 0;
  uint32_t _pendingSince = 0;
  uint8_t _desiredPower = 0;        ///< remembered level for the next start (persisted)
  uint8_t _startPower = 0;          ///< one-shot options for the next start
  uint32_t _startTimerMin = 0;
  char _display[DISPLAY_TEXT_LEN + 1] = "";
  uint8_t _displayForRaw = 0xFF;
  uint32_t _lastDisplayMs = 0;
  uint8_t _alarmAnnouncedRaw = 0xFF;
  uint32_t _lastPowerKeyMs = 0;
  bool _powerKeyUsed = false;
  uint32_t _awakeWindowMs = 3000;   ///< Learned: how long the display stays awake after a key press
  bool _powerKeysInverted = false;
  bool _startRequested = false;
  uint32_t _startRequestedMs = 0;
  
  // Auto-Shutdown
  bool _autoShutdownEnabled;
  uint32_t _autoShutdownMinutes;
  uint32_t _autoShutdownDeadlineMs;
  bool _autoShutdownDue = false;
  
  void emit(const char* level, const char* text);
  static StoveRunState decodeState(uint8_t raw);

  /** @brief Read the state byte and update internal tracking; false if the read failed */
  bool refreshState();
  void applyRawState(uint8_t raw);
  bool readPower(uint8_t& level);
  bool waitPowerValid(uint8_t& level, uint32_t timeoutMs);
  void updateAmbientTemp();
  void noteComm(bool ok);
  bool applyTargetPower(uint8_t target, int maxRounds = POWER_MAX_ROUNDS, bool quiet = false);
  void saveDesiredPower(uint8_t level);
  void refreshDisplay();
  void waitMenuClosed();
  bool readTargetRaw(uint8_t& raw);
  void tickStats();
  void saveStats();
  void internalUpdateShutdown(StoveStatus& s);
  void evaluateAutoShutdown();
  bool scheduleEarliestSafeShutdown(uint32_t remainingMs);
};
