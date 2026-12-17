/**
 * @file AppGlobals.h
 * @brief Global application instances and command queue
 * 
 * This module provides centralized access to all major application components
 * including stove communication, controller, scheduler and terminal. It also
 * defines the command structure used for inter-task communication via FreeRTOS
 * queues. Every stove mutation coming from MQTT, the web UI or the scheduler
 * goes through this queue so they are serialized in a single task.
 */

#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "Config.h"
#include "IStoveComm.h"

#ifdef SIMULATION_MODE
  #include "SimStoveComm.h"
#else
  #include "StoveComm.h"
#endif

#include "StoveController.h"
#include "Scheduler.h"
#include "Terminal.h"

/**
 * @struct Command
 * @brief Command structure for task communication via FreeRTOS queue
 * 
 * Commands are sent between tasks to perform stove operations such as
 * starting, stopping, power adjustment, timer setting, and schedule updates.
 */
struct Command {
  /** @brief Command type enumeration */
  enum Type { START, SHUTDOWN, SET_POWER, SET_TIMER, SCHED_APPLY, SCHED_ENABLE, SET_TARGET, STOVE_ACT, SET_OFFAT } type = START;
  
  uint8_t action = 0;       ///< StoveController::StoveAction for STOVE_ACT
  uint8_t power = 0;        ///< Power level (1-5) for SET_POWER command
  uint32_t minutes = 0;     ///< Timer duration in minutes for SET_TIMER command
  size_t schedIndex = 0;    ///< Schedule entry index for SCHED_APPLY command
  bool schedActive = false; ///< Entry active flag (SCHED_APPLY) / enable flag (SCHED_ENABLE)
  uint8_t schedDay = 1;     ///< Day of week (1-7) for SCHED_APPLY command
  uint8_t schedHour = 0;    ///< Hour (0-23) for SCHED_APPLY command
  uint8_t schedMinute = 0;  ///< Minute (0-59) for SCHED_APPLY command
  uint8_t schedPower = 1;   ///< Target power level for SCHED_APPLY command
  uint16_t schedDuration = 0; ///< Auto-off minutes for SCHED_APPLY command (0 = none)
  uint8_t targetRaw = 0;    ///< Thermostat target in whole degrees C for SET_TARGET
};

// ============================================================================
// GLOBAL INSTANCES
// ============================================================================

#ifdef SIMULATION_MODE
/** @brief Simulated stove communication instance (simulation mode only) */
extern SimStoveComm gComm;
#else
/** @brief Real stove communication instance via UART */
extern StoveComm gComm;
#endif

/** @brief Main stove controller instance */
extern StoveController gController;

/** @brief Schedule manager for automated stove operations */
extern Scheduler gScheduler;

/** @brief Serial terminal interface for debugging and configuration */
extern Terminal gTerminal;

/** @brief FreeRTOS queue handle for inter-task command passing */
extern QueueHandle_t gCommandQueue;

/**
 * @brief Initialize global instances and command queue
 * 
 * Creates the FreeRTOS command queue and initializes any global state.
 * Must be called during application setup before using global instances.
 */
void initGlobals();

/**
 * @brief Enqueue a command for the communication task
 * @return true if queued, false if the queue is full or not initialized
 */
bool sendCommand(const Command& c);

// Convenience wrappers used by MQTT / web / scheduler
bool cmdStart(uint8_t power = 0, uint32_t minutes = 0);
bool cmdShutdown();
bool cmdSetPower(uint8_t level);
bool cmdSetTimer(uint32_t minutes);
bool cmdSchedEnable(bool enabled);
bool cmdSchedApply(size_t idx, bool active, uint8_t day, uint8_t hour, uint8_t minute, uint8_t power, uint16_t duration = 0);
bool cmdSetTarget(uint8_t degrees);
bool cmdStoveAction(uint8_t action);
bool cmdSetOffAt(uint8_t degrees);
