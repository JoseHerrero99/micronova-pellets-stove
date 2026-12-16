/**
 * @file RemoteCommands.h
 * @brief Validation and dispatch of commands coming from MQTT and the local web API
 *
 * Both transports use the same command names, so behaviour is identical:
 *   power (ON|OFF), level (1-5), timer (minutes, 0 = cancel),
 *   sched/enable (ON|OFF), sched/entry (JSON)
 */

#pragma once

#include <Arduino.h>

enum class RemoteResult : uint8_t {
  Ok,         ///< Command accepted and queued
  Noop,       ///< Already in the requested state
  Invalid,    ///< Unknown command or out-of-range payload
  QueueFull   ///< Internal command queue is full
};

/**
 * @brief Validate and queue a remote command
 * @param name command name without prefix (e.g. "power", "sched/entry")
 * @param payload raw payload
 */
RemoteResult handleRemoteCommand(const String& name, const String& payload);
