/**
 * @file Config.h
 * @brief Global configuration parameters for Micronova pellet stove control system
 * 
 * This file contains all configuration constants including:
 * - Firmware identity and network defaults
 * - Hardware UART configuration
 * - Protocol addresses and commands
 * - Timing parameters
 * - Safety thresholds
 * - FreeRTOS task configuration
 *
 * WiFi, MQTT and web credentials are NOT stored here: they are configured at
 * runtime (setup portal / web UI / serial terminal) and kept in NVS.
 */

#pragma once

#include <Arduino.h>

// ============================================================================
// FIRMWARE / NETWORK DEFAULTS
// ============================================================================

/** @brief Firmware version shown in the UI and MQTT state */
#define FW_VERSION "2.4.2"

/** @brief Default POSIX timezone string (Europe/Madrid) used by the scheduler */
#define DEFAULT_TIMEZONE "CET-1CEST,M3.5.0,M10.5.0/3"

/** @brief Default mDNS host name (reachable as http://estufa.local) */
#define DEFAULT_HOSTNAME "estufa"

/** @brief SSID of the setup access point opened when no WiFi is available */
#define SETUP_AP_SSID_PREFIX "Estufa-Setup-"

/** @brief WPA2 password of the setup access point */
#define SETUP_AP_PASSWORD "pellets1234"

/** @brief Default MQTT port (TLS) */
#define MQTT_DEFAULT_PORT 8883

/** @brief Default MQTT base topic prefix */
#define MQTT_DEFAULT_BASE "micronova"

/** @brief Minimum interval between state publishes when something changed (ms) */
#define STATE_PUBLISH_MIN_INTERVAL_MS 1000

/** @brief Heartbeat: state is republished at least this often (ms) */
#define STATE_HEARTBEAT_MS 60000

// ============================================================================
// HARDWARE UART CONFIGURATION
// ============================================================================

/** @brief RX pin for stove serial communication */
#define HW_RX_PIN_DEFAULT    33

/** @brief TX pin for stove serial communication */
#define HW_TX_PIN_DEFAULT    32

/** @brief Enable RX pin (RS485 transceiver control) */
#define HW_EN_RX_PIN_DEFAULT 27

/** @brief Serial baud rate for stove communication */
#define STOVE_SERIAL_BAUD    1200

/** @brief Serial configuration: 8 data bits, no parity, 2 stop bits */
#define STOVE_SERIAL_CONFIG  SERIAL_8N2

// ============================================================================
// MICRONOVA PROTOCOL - MEMORY ACCESS OFFSETS
// ============================================================================

/** @brief Command offset for reading RAM addresses */
#define STOVE_OFFSET_RAM_READ 0x00

/** @brief Command offset for reading EEPROM addresses */
#define STOVE_OFFSET_EEPROM_READ 0x20

/** @brief Command offset for writing RAM addresses */
#define STOVE_OFFSET_RAM_WRITE 0x80

/** @brief Command offset for writing EEPROM addresses */
#define STOVE_OFFSET_EEPROM_WRITE 0xA0

// ============================================================================
// MICRONOVA PROTOCOL - RAM ADDRESSES AND COMMANDS
// ============================================================================
//
// IMPORTANT: These addresses are specific to this stove model and may differ
// from other Micronova implementations (e.g., philibertc/micronova_controller).
//
// WIRE PROTOCOL (1200 baud, 8N2):
// -------------------------------
// Read : master sends [0x00|0x20, addr]; the stove answers 2 bytes [checksum, value]
//        where checksum = (addr + value) & 0xFF for RAM reads. The first byte is
//        NOT data: the "0x21" that used to be treated as the OFF state is just the
//        checksum of reading address 0x21 with value 0.
// Write: master sends [0x80|0xA0, addr, value, checksum] with
//        checksum = (location + addr + value) & 0xFF. No answer.
//
// HOW THIS STOVE WORKS:
// ---------------------
// 1. Commands are sent by writing to RAM address 0x58 (RAM_ADDR_COMMAND). They
//    emulate the keys of the infrared remote.
// 2. Power level feedback is read from RAM address 0xB9 (RAM_ADDR_POWER_FEEDBACK)
// 3. State is read from RAM address 0x21 (RAM_ADDR_STATE)
// 4. Temperature is read from RAM address 0x01 (RAM_ADDR_AMBIENT_TEMP), value / 2
//
// COMMAND VALUES (written to address 0x58):
// -------------------------------------------------
// 0x50 - Power UP       (confirmed by eni23/micronova-controller and by this code)
// 0x54 - Power DOWN
// 0x52 - Temperature up   (not used)
// 0x58 - Temperature down (not used)
// 0x5A - Power ON/OFF   (must be "held": sent repeatedly for ~2 s to switch off)
//
// The first power key press only wakes the display up (it shows the current
// level without changing it); the following ones change the level.
//
// DIFFERENCES FROM ORIGINAL PROJECT (philibertc/micronova_controller):
// --------------------------------------------------------------------
// - Original uses RAM address 0x34 for power feedback
// - This stove uses RAM address 0xB9 for power feedback
// - Command address (0x58) remains the same
// - Command codes are identical
//
// NOTE: If you have a different Micronova stove model, you may need to adjust:
// - RAM_ADDR_POWER_FEEDBACK (try 0x34 if 0xB9 doesn't work)
// - RAM_ADDR_STATE (try different addresses if 0x21 doesn't work)
// - Use the terminal commands "ram <addr>", "ee <addr>" and "dump" to discover your values
//
// ============================================================================

/** @brief RAM address containing stove state byte */
#define RAM_ADDR_STATE          0x21

/** @brief RAM address for ambient temperature reading */
#define RAM_ADDR_AMBIENT_TEMP   0x01

/** 
 * @brief RAM address for power level feedback
 * 
 * IMPORTANT: This is 0xB9 for this specific stove model.
 * Other Micronova stoves may use 0x34 (original project) or other addresses.
 * The power level returned is typically 1-5 representing the current flame intensity.
 */
#define RAM_ADDR_POWER_FEEDBACK 0xB9

/** @brief RAM address of the first character of the stove's own display text ("APAGADO", "ESPERA  WAIT"...) */
#define RAM_ADDR_DISPLAY        0xBA

/** @brief Number of characters of the display text (addresses 0xBA..0xC9) */
#define DISPLAY_TEXT_LEN        16

/** 
 * @brief RAM address for sending commands to the stove
 * 
 * Commands are written to this address to control the stove.
 * This address appears to be standard across Micronova controllers.
 */
#define RAM_ADDR_COMMAND        0x58

// ============================================================================
// CONTROL COMMAND BYTES
// ============================================================================
// These command bytes are written to RAM_ADDR_COMMAND (0x58) to control the stove

/** 
 * @brief Increase power level command
 * 
 * Write 0x50 to address 0x58 to increase power by one level (max 5).
 * The stove will acknowledge by updating RAM_ADDR_POWER_FEEDBACK (0xB9).
 */
#define COMMAND_POWER_UP        0x50

/** 
 * @brief Decrease power level command
 * 
 * Write 0x54 to address 0x58 to decrease power by one level (min 1).
 * The stove will acknowledge by updating RAM_ADDR_POWER_FEEDBACK (0xB9).
 */
#define COMMAND_POWER_DOWN      0x54

/** 
 * @brief Shutdown/Power ON-OFF toggle command
 * 
 * Write 0x5A to address 0x58 to toggle stove power state.
 * For reliable shutdown, this command should be sent multiple times
 * (see REPEAT_TIMES_FOR_POWER_OFF).
 */
#define COMMAND_SHUTDOWN_STEP   0x5A

/** @brief Temperature up key: raises the thermostat setpoint by 1 C once the menu is open */
#define COMMAND_TEMP_UP         0x52

/** @brief Temperature down key: lowers the thermostat setpoint by 1 C once the menu is open */
#define COMMAND_TEMP_DOWN       0x58

/** @brief EEPROM address of the thermostat setpoint, in whole degrees C. Measured on the real stove:
 *  it wraps from 40 to 7, and the EEPROM is only updated ~9 s after the last key (menu closing). */
#define EEPROM_ADDR_TARGET_TEMP 0x7D

/** @brief RAM addresses of extra sensors (values from other Micronova projects, confirmed to change on this stove) */
#define RAM_ADDR_FAN_SPEED      0x37   ///< flue fan, value * 10 = rpm

/** @brief Range of the thermostat setpoint (degrees C), as enforced by the stove's own menu */
#define TARGET_TEMP_MIN_C       7
#define TARGET_TEMP_MAX_C       40

/** @brief Value written to RAM_ADDR_STATE to start the stove */
#define STOVE_STATE_TURN_ON     0x01

// ============================================================================
// SERIAL LINK QUALITY
// ============================================================================

/** @brief Maximum time to wait for the 2-byte answer of a read (ms) */
#define STOVE_READ_TIMEOUT_MS    300

/** @brief Attempts per read before giving up (noise / missed frames) */
#define STOVE_READ_RETRIES       3

/** @brief Validate the checksum of every answer (1 = yes). Disable only for debugging */
#define STOVE_VERIFY_CHECKSUM    1

/** @brief Consecutive failed polls before the link is reported as lost */
#define STOVE_COMM_FAIL_THRESHOLD 3

// ============================================================================
// SAFETY AND TIMING PARAMETERS
// ============================================================================

/** @brief Minimum safe on-time before allowing shutdown (10 minutes in milliseconds) */
#define SAFETY_MIN_ON_TIME_MS        (10UL * 60UL * 1000UL)

/** @brief Enable enforcement of minimum on-time (1 = enabled, 0 = disabled) */
#define ENFORCE_MIN_ON_TIME          1

/** @brief Enable auto-shutdown feature (0 = disabled by default) */
#define AUTO_SHUTDOWN_ENABLED        0

/** @brief Default auto-shutdown timer duration (minutes) */
#define AUTO_SHUTDOWN_DEFAULT_MIN    60

/** @brief Maximum auto-shutdown timer duration (minutes) */
#define AUTO_SHUTDOWN_MAX_MIN        480

// ============================================================================
// POLLING INTERVALS
// ============================================================================

/** @brief Polling interval when stove is off (milliseconds) */
#define POLL_INTERVAL_OFF_MS    6000

/** @brief Polling interval when stove is on (milliseconds) */
#define POLL_INTERVAL_ON_MS     6000

// ============================================================================
// POWER ADJUSTMENT PARAMETERS
// ============================================================================

/** @brief Delay between two key presses of a power adjustment (milliseconds) */
#define POWER_PRESS_GAP_MS      600

/** @brief Wait after the last key press before reading the level back (milliseconds) */
#define POWER_SETTLE_MS         4000

/** @brief Press/verify rounds before giving up on a power change */
#define POWER_MAX_ROUNDS        3

/** @brief A power request made while the stove is igniting is applied once it is working,
 *         and dropped after this time (milliseconds) */
#define POWER_PENDING_MAX_MS    (40UL * 60UL * 1000UL)

/** @brief Time after START during which a power request is kept for later (milliseconds) */
#define START_GRACE_MS          90000UL

/** @brief Timeout for power adjustment completion (milliseconds) */
#define POWER_ADJUST_TIMEOUT_MS 8000

/** @brief Max time to wait for the power register to hold a real level again after key presses (ms).
 *  While the stove shows its "SET POTENCIA" text (~9 s after the last press) RAM 0xB9 reads 32, not a level. */
#define POWER_VALID_TIMEOUT_MS  20000

// ============================================================================
// SHUTDOWN PROCEDURE PARAMETERS
// ============================================================================

/** @brief Number of shutdown command repetitions for safe power-off */
#define REPEAT_TIMES_FOR_POWER_OFF  22

/** @brief Delay between repeated shutdown commands (milliseconds) */
#define MS_FOR_POWER_OFF            100

// ============================================================================
// SCHEDULER CONFIGURATION
// ============================================================================

/** @brief Maximum number of schedule entries */
#define MAX_SCHEDULE_ENTRIES 8

// ============================================================================
// FREERTOS TASK CONFIGURATION
// ============================================================================

/** @brief Command queue length for inter-task communication */
#define COMMAND_QUEUE_LEN 16

// Task Stack Sizes (bytes)
#define TASK_STACK_COMM     6144  ///< Communication task stack size
#define TASK_STACK_POLL     4096  ///< Polling task stack size
#define TASK_STACK_SCHED    4096  ///< Scheduler task stack size
#define TASK_STACK_CTRL     6144  ///< Terminal task stack size

// Task Priorities (higher number = higher priority)
#define TASK_PRIO_COMM      3  ///< Communication task priority
#define TASK_PRIO_POLL      2  ///< Polling task priority
#define TASK_PRIO_SCHED     2  ///< Scheduler task priority
#define TASK_PRIO_CTRL      1  ///< Controller task priority

// ============================================================================
// STATE TRANSITION TIMEOUTS
// ============================================================================

/** @brief Maximum time to wait for stove start confirmation (milliseconds) */
#define STOVE_START_CONFIRM_TIMEOUT_MS    15000

/** @brief Maximum time to wait for stove shutdown confirmation (milliseconds) */
#define STOVE_SHUTDOWN_CONFIRM_TIMEOUT_MS 20000

/** @brief Failsafe timeout for re-enabling UI after state change (milliseconds) */
#define UI_REENABLE_FAILSAFE_MS           30000

// ============================================================================
// SIMULATION MODE
// ============================================================================

/**
 * @def SIMULATION_MODE
 * @brief Enable simulation mode for testing without physical stove
 * 
 * Define this in platformio.ini build flags: -DSIMULATION_MODE
 * When enabled, uses SimStoveComm instead of real hardware communication
 */