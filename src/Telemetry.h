/**
 * @file Telemetry.h
 * @brief Builds the JSON documents shared by MQTT and the local web API
 *
 * One state document and one schedule document describe the whole device, so
 * the remote dashboard, the local web UI and Home Assistant all see the same data.
 */

#pragma once

#include <Arduino.h>
#include "StoveController.h"

namespace Telemetry {

/** @brief Human-readable name of a stove state */
const char* stateName(StoveRunState s);

/** @brief Record a notable event (shown in the UI and published to MQTT) */
void pushEvent(const char* level, const char* text);

/** @brief Monotonic id of the last event (0 = none yet) */
uint32_t eventId();

/** @brief Last event as JSON ({"id":..,"level":..,"msg":..,"ts":..}) */
String lastEventJson();

/** @brief Up to maxItems most recent events, newest first, as a JSON array */
String eventsJson(size_t maxItems = 12);

/**
 * @brief Full device state as JSON
 * @param stableOnly when true, omit fast-changing fields (uptime, rssi, clock)
 *        so two consecutive calls can be compared to detect real changes
 */
String stateJson(bool stableOnly = false);

/** @brief Scheduler configuration as JSON */
String scheduleJson();

/** @brief Everything useful to analyse the device remotely (network, link, internals, memory) */
String diagJson();

}  // namespace Telemetry
