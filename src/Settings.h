/**
 * @file Settings.h
 * @brief Persistent runtime settings (MQTT, timezone, web password) stored in NVS
 */

#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include "Config.h"

struct DeviceSettings {
  String   mqttHost;      ///< MQTT broker host (empty = MQTT disabled)
  uint16_t mqttPort = MQTT_DEFAULT_PORT;
  String   mqttUser;
  String   mqttPass;
  bool     mqttInsecure = false;  ///< Skip TLS certificate verification (self-signed brokers)
  String   baseTopic;     ///< Topic prefix, e.g. "micronova/salon"
  String   timezone = DEFAULT_TIMEZONE;
  String   webPass;       ///< Password for the local web UI / OTA (empty = no auth)
};

class Settings {
public:
  /** @brief Load settings from NVS, filling defaults where needed */
  void begin();

  /** @brief Persist the given settings and make them current */
  void save(const DeviceSettings& s);

  const DeviceSettings& get() const { return _s; }

  /** @brief Unique device id derived from the MAC (e.g. "a1b2c3") */
  const String& deviceId() const { return _id; }

  bool mqttEnabled() const { return _s.mqttHost.length() > 0; }

private:
  DeviceSettings _s;
  String _id;
};

extern Settings gSettings;
