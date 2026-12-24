#include "MqttBridge.h"
#include "AppGlobals.h"
#include "CaCert.h"
#include "History.h"
#include "RemoteCommands.h"
#include "Settings.h"
#include "Telemetry.h"
#include <WiFi.h>
#include <time.h>

MqttBridge gMqtt;

namespace {

bool clockValid() { return time(nullptr) > 1700000000; }

}  // namespace

void MqttBridge::begin() {
  _mqtt.setBufferSize(3072);
  _mqtt.setKeepAlive(30);
  _mqtt.setSocketTimeout(10);
  _mqtt.setCallback([this](char* t, uint8_t* payload, unsigned int len) {
    String body;
    body.reserve(len);
    for (unsigned int i = 0; i < len; i++) body += (char)payload[i];
    handleMessage(String(t), body);
  });
  reconfigure();
}

void MqttBridge::reconfigure() {
  if (_mqtt.connected()) _mqtt.disconnect();
  const DeviceSettings& s = gSettings.get();
  _configured = gSettings.mqttEnabled();
  _base = s.baseTopic;
  // Fixed id: a reconnecting device takes over its own old session, so the broker never keeps
  // a zombie whose last-will would later overwrite the "online" status.
  _clientId = String("micronova-") + gSettings.deviceId();
  _useTls = s.mqttPort != 1883;
  _backoffMs = 5000;
  _nextAttemptMs = 0;
  _lastStable = "";
  _lastSchedule = "";
  _discoveryDone = false;

  if (!_configured) {
    strlcpy(_status, "desactivado", sizeof(_status));
    return;
  }
  if (_useTls) {
    if (s.mqttInsecure) _tls.setInsecure();
    else _tls.setCACert(ISRG_ROOT_X1);
    _tls.setTimeout(10);
    _mqtt.setClient(_tls);
  } else {
    _mqtt.setClient(_plain);
  }
  _mqtt.setServer(s.mqttHost.c_str(), s.mqttPort);
  strlcpy(_status, "conectando", sizeof(_status));
}

void MqttBridge::tryConnect() {
  const DeviceSettings& s = gSettings.get();

  if (_useTls && !s.mqttInsecure && !clockValid()) {
    strlcpy(_status, "esperando la hora (NTP)", sizeof(_status));
    _nextAttemptMs = millis() + 2000;
    return;
  }

  String will = topic("availability");
  bool ok = _mqtt.connect(_clientId.c_str(),
                          s.mqttUser.length() ? s.mqttUser.c_str() : nullptr,
                          s.mqttUser.length() ? s.mqttPass.c_str() : nullptr,
                          will.c_str(), 1, true, "offline");
  if (ok) {
    _backoffMs = 5000;
    onConnected();
    return;
  }

  int rc = _mqtt.state();
  if (rc == 4 || rc == 5) {
    snprintf(_status, sizeof(_status), "credenciales rechazadas (rc=%d)", rc);
  } else {
    char err[80] = "";
    if (_useTls) _tls.lastError(err, sizeof(err));
    snprintf(_status, sizeof(_status), "sin conexion (rc=%d%s%s)", rc, err[0] ? ", " : "", err);
  }
  logf("[MQTT] %s", _status);
  _nextAttemptMs = millis() + _backoffMs;
  _backoffMs = min<uint32_t>(_backoffMs * 2, 60000);
}

void MqttBridge::onConnected() {
  strlcpy(_status, "conectado", sizeof(_status));
  logInfo("[MQTT] Conectado.");
  String setTopic = topic("set/#");
  bool sub = _mqtt.subscribe(setTopic.c_str(), 1);
  bool subHb = _mqtt.subscribe(topic("hb").c_str(), 0);
  _mqtt.subscribe("homeassistant/status", 0);
  logf("[MQTT] suscripcion %s", (sub && subHb) ? "ok" : "FALLO");
  _connectedAtMs = millis();
  _postConnectPending = true;
  _lastHbRxMs = 0;
  _lastHbTxMs = 0;
  // Retained messages arrive right after subscribing; never act on them.
  _ignoreCmdUntilMs = millis() + 1500;

  if (!_discoveryDone) {
    publishDiscovery();
    _discoveryDone = true;
    logf("[MQTT] discovery publicado (ok=%lu fallos=%lu)", (unsigned long)_pubOk, (unsigned long)_pubFail);
  }
  bool on = pub(topic("availability").c_str(), "online", true);
  logf("[MQTT] online %s", on ? "publicado" : "FALLO");
  _lastEventId = Telemetry::eventId();
  _lastStable = "";
  _lastSchedule = "";
  _forcePublish = true;
}

bool MqttBridge::pub(const char* t, const char* payload, bool retain) {
  bool ok = _mqtt.publish(t, payload, retain);
  if (ok) { _pubOk++; _lastPublishOkMs = millis(); }
  else { _pubFail++; if (_pubFail <= 5 || _pubFail % 50 == 0) logf("[MQTT] publish fallo en %s (len %u, conectado=%d)", t, (unsigned)strlen(payload), (int)_mqtt.connected()); }
  return ok;
}

void MqttBridge::publishDiscoveryEntity(const char* component, const char* objectId, JsonDocument& doc) {
  String uid = String("micronova_") + gSettings.deviceId();
  doc["~"] = _base;
  doc["avty_t"] = "~/availability";
  doc["uniq_id"] = uid + "_" + objectId;
  doc["obj_id"] = uid + "_" + objectId;
  doc["has_entity_name"] = true;
  JsonObject dev = doc["dev"].to<JsonObject>();
  dev["ids"].to<JsonArray>().add(uid);
  dev["name"] = "Estufa de pellets";
  dev["mf"] = "Micronova";
  dev["mdl"] = "ESP32 controller";
  dev["sw"] = FW_VERSION;

  String payload;
  serializeJson(doc, payload);
  String t = String("homeassistant/") + component + "/" + uid + "/" + objectId + "/config";
  pub(t.c_str(), payload.c_str(), true);
}

void MqttBridge::publishDiscovery() {
  {
    JsonDocument d;
    d["name"] = "Estufa";
    d["icon"] = "mdi:fire";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ 'ON' if value_json.on else 'OFF' }}";
    d["cmd_t"] = "~/set/power";
    publishDiscoveryEntity("switch", "power", d);
  }
  {
    JsonDocument d;
    d["name"] = "Potencia";
    d["icon"] = "mdi:fire-circle";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ value_json.power }}";
    d["cmd_t"] = "~/set/level";
    d["min"] = 1;
    d["max"] = 5;
    d["step"] = 1;
    d["mode"] = "slider";
    publishDiscoveryEntity("number", "level", d);
  }
  {
    JsonDocument d;
    d["name"] = "Apagado automatico";
    d["icon"] = "mdi:timer-outline";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ value_json.timerMin }}";
    d["cmd_t"] = "~/set/timer";
    d["min"] = 0;
    d["max"] = AUTO_SHUTDOWN_MAX_MIN;
    d["step"] = 5;
    d["unit_of_meas"] = "min";
    d["mode"] = "box";
    publishDiscoveryEntity("number", "timer", d);
  }
  {
    JsonDocument d;
    d["name"] = "Programacion semanal";
    d["icon"] = "mdi:calendar-clock";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ 'ON' if value_json.schedEnabled else 'OFF' }}";
    d["cmd_t"] = "~/set/sched/enable";
    publishDiscoveryEntity("switch", "sched", d);
  }
  {
    JsonDocument d;
    d["name"] = "Temperatura";
    d["dev_cla"] = "temperature";
    d["stat_cla"] = "measurement";
    d["unit_of_meas"] = "°C";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ value_json.temp }}";
    publishDiscoveryEntity("sensor", "temp", d);
  }
  {
    JsonDocument d;
    d["name"] = "Estado";
    d["icon"] = "mdi:state-machine";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ value_json.stateName }}";
    publishDiscoveryEntity("sensor", "state", d);
  }
  {
    JsonDocument d;
    d["name"] = "Ultimo aviso";
    d["icon"] = "mdi:message-alert-outline";
    d["ent_cat"] = "diagnostic";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ value_json.event.msg }}";
    publishDiscoveryEntity("sensor", "event", d);
  }
  {
    JsonDocument d;
    d["name"] = "Temperatura objetivo";
    d["icon"] = "mdi:thermostat";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ value_json.target }}";
    d["cmd_t"] = "~/set/target";
    d["min"] = TARGET_TEMP_MIN_C;
    d["max"] = TARGET_TEMP_MAX_C;
    d["step"] = 1;
    d["unit_of_meas"] = "°C";
    d["mode"] = "box";
    publishDiscoveryEntity("number", "target", d);
  }
  // The flue-gas temperature address could not be confirmed on this stove: clear the entity
  // that firmware 2.3.0 published
  pub((String("homeassistant/sensor/micronova_") + gSettings.deviceId() + "/fumes/config").c_str(), "", true);
  {
    JsonDocument d;
    d["name"] = "Ventilador";
    d["icon"] = "mdi:fan";
    d["stat_cla"] = "measurement";
    d["unit_of_meas"] = "rpm";
    d["ent_cat"] = "diagnostic";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ value_json.fan }}";
    publishDiscoveryEntity("sensor", "fan", d);
  }
  {
    JsonDocument d;
    d["name"] = "Horas encendida";
    d["icon"] = "mdi:clock-outline";
    d["stat_cla"] = "total_increasing";
    d["unit_of_meas"] = "h";
    d["ent_cat"] = "diagnostic";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ value_json.onHours }}";
    publishDiscoveryEntity("sensor", "hours", d);
  }
  {
    JsonDocument d;
    d["name"] = "Encendidos";
    d["icon"] = "mdi:counter";
    d["stat_cla"] = "total_increasing";
    d["ent_cat"] = "diagnostic";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ value_json.starts }}";
    publishDiscoveryEntity("sensor", "starts", d);
  }
  {
    JsonDocument d;
    d["name"] = "Senal WiFi";
    d["dev_cla"] = "signal_strength";
    d["ent_cat"] = "diagnostic";
    d["unit_of_meas"] = "dBm";
    d["stat_t"] = "~/state";
    d["val_tpl"] = "{{ value_json.rssi }}";
    publishDiscoveryEntity("sensor", "rssi", d);
  }
}

void MqttBridge::publishState() {
  String full = Telemetry::stateJson(false);
  // Availability is re-asserted with every state: the broker may publish the previous session's
  // last-will ("offline") a moment after our "online" when a rebooted device takes its session over
  pub(topic("availability").c_str(), "online", true);
  pub(topic("state").c_str(), full.c_str(), true);
  _lastPublishMs = millis();
}

void MqttBridge::loop() {
  _loopStamp = millis();
  if (!_configured) return;

  if (WiFi.status() != WL_CONNECTED) {
    strlcpy(_status, "sin WiFi", sizeof(_status));
    return;
  }

  uint32_t now = millis();
  if (!_mqtt.connected()) {
    if (_pausedUntilMs && (int32_t)(_pausedUntilMs - now) > 0) return;
    if ((int32_t)(now - _nextAttemptMs) >= 0) tryConnect();
    return;
  }

  _mqtt.loop();
  if (!_mqtt.connected()) return;

  // Loopback heartbeat: the device publishes to a topic it is subscribed to. If the echo does not
  // come back, the connection is a zombie (looks connected, carries nothing) and is rebuilt.
  if (now - _lastHbTxMs > 20000UL) {
    _lastHbTxMs = now;
    _mqtt.publish(topic("hb").c_str(), "1", false);
  }
  uint32_t ref = _lastHbRxMs ? _lastHbRxMs : _connectedAtMs;
  now = millis();  // the echo callback runs inside loop(), after `now` was first read
  if (_postConnectPending && (int32_t)(now - _connectedAtMs) > 5000) {
    _postConnectPending = false;
    _forcePublish = true;  // second "online" + state, after the old session's last-will has landed
  }
  if ((int32_t)(now - ref) > 45000) {
    _reconnects++;
    logf("[MQTT] sin eco del broker en %lu s: reconecto (n=%lu, estado=%d)", (unsigned long)((now - ref) / 1000),
         (unsigned long)_reconnects, _mqtt.state());
    _mqtt.disconnect();
    _tls.stop();
    _plain.stop();
    strlcpy(_status, "reconectando (sin eco)", sizeof(_status));
    _nextAttemptMs = now + 2000;
    return;
  }

  if (now - _lastCheckMs < 500) return;
  _lastCheckMs = now;

  if (_discoveryDue) {
    _discoveryDue = false;
    publishDiscovery();
    logInfo("[MQTT] Home Assistant reiniciado: discovery republicado");
  }
  uint32_t evId = Telemetry::eventId();
  bool evChanged = evId != _lastEventId;
  if (evChanged) {
    _lastEventId = evId;
    String ev = Telemetry::lastEventJson();
    pub(topic("event").c_str(), ev.c_str(), false);
  }
  if (evChanged || _forcePublish) {
    String evs = Telemetry::eventsJson(12);
    pub(topic("events").c_str(), evs.c_str(), true);  // recent notices, so a freshly opened dashboard has them
  }

  String stable = Telemetry::stateJson(true);
  bool changed = stable != _lastStable;
  bool heartbeat = (now - _lastPublishMs) >= STATE_HEARTBEAT_MS;
  if (_forcePublish || heartbeat || (changed && (now - _lastPublishMs) >= STATE_PUBLISH_MIN_INTERVAL_MS)) {
    publishState();
    _lastStable = stable;
  }

  if (_forcePublish || (now - _lastHistMs) >= 300000UL) {
    _lastHistMs = now;
    String h = History::compactJson();
    pub(topic("hist").c_str(), h.c_str(), true);  // temperature of the last 6 h in 5 min steps
  }

  String sch = Telemetry::scheduleJson();
  if (_forcePublish || sch != _lastSchedule) {
    pub(topic("schedule").c_str(), sch.c_str(), true);
    _lastSchedule = sch;
  }
  _forcePublish = false;
}

void MqttBridge::handleMessage(const String& t, const String& payload) {
  if (t == topic("hb")) { _lastHbRxMs = millis(); return; }
  if (t == "homeassistant/status") {
    // The retained birth message that arrives right after subscribing is not a restart
    if (payload == "online" && (int32_t)(millis() - _ignoreCmdUntilMs) >= 0) _discoveryDue = true;
    return;
  }
  String prefix = _base + "/set/";
  if (!t.startsWith(prefix)) return;
  if ((int32_t)(millis() - _ignoreCmdUntilMs) < 0) {
    logf("[MQTT] Ignorado (mensaje retenido): %s", t.c_str());
    return;
  }
  String sub = t.substring(prefix.length());
  logf("[MQTT] cmd %s = %s", sub.c_str(), payload.c_str());

  RemoteResult r = handleRemoteCommand(sub, payload);
  if (r == RemoteResult::QueueFull) Telemetry::pushEvent("warn", "Cola de comandos llena, comando descartado");
  if (r != RemoteResult::Invalid) _forcePublish = true;
}
