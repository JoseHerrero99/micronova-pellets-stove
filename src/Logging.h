/**
 * @file Logging.h
 * @brief Logging to the serial port AND to a ring buffer readable over the network
 *
 * Every line is timestamped and kept in a ring buffer that lives in RTC memory, so it
 * survives software resets and panics: after a crash the log of the previous boot is
 * still there (served by /api/log). A power cycle clears it.
 */

#pragma once

#include <Arduino.h>

/** @brief Initialise the ring (keeps the previous content after a soft reset) and log the boot reason */
void logBegin();

/** @brief Text describing why the chip last reset (power-on, software, PANIC, WDT...) */
const char* logResetReason();

/** @brief Log an informational message */
void logInfo(const char* msg);

/** @brief Log a formatted message (printf-style, max ~190 characters) */
void logf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

/**
 * @brief Copy the log from byte offset @p since
 * @param since offset returned as @p next by a previous call (0 = from the oldest line)
 * @param next  receives the offset to pass next time
 * @param truncated true when lines were overwritten before they could be read
 * @param maxBytes upper bound for the returned text
 */
String logSnapshot(uint32_t since, uint32_t& next, bool& truncated, size_t maxBytes = 6144);
