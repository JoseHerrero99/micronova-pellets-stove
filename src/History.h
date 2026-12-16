/**
 * @file History.h
 * @brief Short-term history (last 6 h, one sample per minute) for analysis over the network
 */

#pragma once

#include <Arduino.h>

namespace History {

/** @brief Take a sample if a minute has passed since the last one (call often) */
void tick();

/** @brief Samples as JSON: {"intervalSec":60,"samples":[[ageSec,temp,state,power,flags],...]}
 *  flags: bit0 = serial link OK, bit1 = stove on. Oldest first. */
String json();

}  // namespace History
