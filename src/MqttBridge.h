/**
 * @file MqttBridge.h
 * @brief MQTT connectivity: state publishing, command handling, Home Assistant discovery
 *
 * The ESP32 opens an OUTBOUND (TLS) connection to a broker, so no port needs to be
 * opened on the router. This works behind Starlink CGNAT.
 *
 * Topics (<base> is the configured base topic, e.g. "micronova/a1b2c3"):
 *   <base>/availability    retained "online"/"offline" (last will)
 *   <base>/state           retained JSON, see Telemetry::stateJson()
 *   <base>/schedule        retained JSON, see Telemetry::scheduleJson()
 *   <base>/event           JSON, notable events (shutdown denied, auto-off...)
 *   <base>/set/power       "ON" | "OFF"
 *   <base>/set/level       1..5
 *   <base>/set/timer       minutes (0 cancels the auto-shutdown)
 *   <base>/set/sched/enable  "ON" | "OFF"
 *   <base>/set/sched/entry JSON {"i":0,"active":true,"day":1,"hour":7,"minute":30,"power":3}
 */

#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>

class MqttBridge {
public:
  /** @brief Prepare the client from the current settings */
  void begin();

  /** @brief Service the connection; call often from the main loop */
  void loop();

  /** @brief Re-read settings and reconnect (after the user changed them) */
  void reconfigure();

  /** @brief Hold off connection attempts for up to 2 minutes (a TLS handshake can stall the
   *         network during a firmware upload); pass false to resume immediately */
  void setPaused(bool p) { _pausedUntilMs = p ? millis() + 120000UL : 0; }

  /** @brief Force a state + schedule publish on the next loop() */
  void requestPublish() { _forcePublish = true; }

  bool connected() { return _mqtt.connected(); }

  /** @brief Milliseconds since the MQTT task last started an iteration (a stuck task shows up as a large value) */
  uint32_t stalledMs() const { return _configured ? millis() - _loopStamp : 0; }

  uint32_t publishOk() const { return _pubOk; }
  uint32_t publishFail() const { return _pubFail; }
  uint32_t lastPublishOkAgoMs() const { return _lastPublishOkMs ? millis() - _lastPublishOkMs : 0; }
  uint32_t reconnects() const { return _reconnects; }
  uint32_t echoAgoMs() const { return _lastHbRxMs ? millis() - _lastHbRxMs : 0; }
  int clientState() { return _mqtt.state(); }

  /** @brief Short human-readable connection status */
  String statusText() const { return String(_status); }

private:
  WiFiClientSecure _tls;
  WiFiClient _plain;
  PubSubClient _mqtt;

  String _base;
  String _clientId;
  char _status[96] = "desactivado";  // plain buffer: read from the web task while the MQTT task writes it
  bool _useTls = true;
  bool _configured = false;
  volatile uint32_t _pausedUntilMs = 0;
  volatile uint32_t _loopStamp = 0;
  uint32_t _pubOk = 0;
  uint32_t _pubFail = 0;
  uint32_t _lastPublishOkMs = 0;
  uint32_t _connectedAtMs = 0;
  bool _postConnectPending = false;
  uint32_t _lastHbTxMs = 0;
  uint32_t _lastHistMs = 0;
  volatile uint32_t _lastHbRxMs = 0;
  uint32_t _reconnects = 0;
  bool pub(const char* t, const char* payload, bool retain);

  uint32_t _nextAttemptMs = 0;
  uint32_t _backoffMs = 5000;
  uint32_t _ignoreCmdUntilMs = 0;
  uint32_t _lastPublishMs = 0;
  uint32_t _lastCheckMs = 0;
  uint32_t _lastEventId = 0;
  bool _forcePublish = false;
  bool _discoveryDone = false;     // discovery is retained: publish it once per boot, not at every reconnect
  volatile bool _discoveryDue = false;  // Home Assistant announced it (re)started
  String _lastStable;
  String _lastSchedule;

  String topic(const char* suffix) const { return _base + "/" + suffix; }
  void tryConnect();
  void onConnected();
  void publishDiscovery();
  void publishDiscoveryEntity(const char* component, const char* objectId, JsonDocument& doc);
  void publishState();
  void handleMessage(const String& t, const String& payload);
};

extern MqttBridge gMqtt;
