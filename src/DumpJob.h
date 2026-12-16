/**
 * @file DumpJob.h
 * @brief Background read of a RAM/EEPROM range of the stove (used to map an unknown model)
 *
 * Reading 256 addresses takes ~40 s, so it runs in its own task and the result is polled
 * over HTTP (see WebUI: /api/dump/start and /api/dump). Read-only: it never writes.
 */

#pragma once

#include <Arduino.h>

namespace DumpJob {

/** @brief Start a dump; false if one is already running */
bool start(bool ram, uint8_t from, uint8_t to);

/** @brief Progress and values as JSON ("values" holds -1 for addresses that did not answer) */
String json();

}  // namespace DumpJob
