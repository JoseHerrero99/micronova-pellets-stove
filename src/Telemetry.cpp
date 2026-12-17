#include "Telemetry.h"
#include "AppGlobals.h"
#include "MqttBridge.h"
#include "Settings.h"
#include "TaskManager.h"
#include <ArduinoJson.h>
#include <WiFi.h>
#include <time.h>

namespace {

struct EventRec {
  uint32_t id;
  uint32_t ts;
  char level[8];
  char msg[100];
};

const size_t EVENT_RING = 16;
portMUX_TYPE gEventMux = portMUX_INITIALIZER_UNLOCKED;
uint32_t gEventId = 0;
EventRec gRing[EVENT_RING];

time_t nowEpoch() {
  time_t t = time(nullptr);
  return t > 1700000000 ? t : 0;  // 0 until NTP has synchronized the clock
}

}  // namespace

namespace Telemetry {

const char* stateName(StoveRunState s) {
  switch (s) {
    case STOVE_OFF: return "Apagada";
    case STOVE_STARTING: return "Encendiendo";
    case STOVE_LOADING_PELLET: return "Cargando pellet";
    case STOVE_FIRE_PRESENT: return "Llama presente";
    case STOVE_WORKING: return "Funcionando";
    case STOVE_BRAZIER_CLEAN: return "Limpiando brasero";
    case STOVE_FINAL_CLEAN: return "Limpieza final";
    case STOVE_STANDBY: return "En espera";
    case STOVE_ALARM_NO_PELLET: return "Alarma: sin pellets";
    case STOVE_ALARM_IGNITION_FAIL: return "Alarma: fallo de encendido";
    case STOVE_ALARM_OTHER: return "Alarma";
    default: return "Desconocido";
  }
}

void pushEvent(const char* level, const char* text) {
  uint32_t ts = (uint32_t)nowEpoch();
  portENTER_CRITICAL(&gEventMux);
  gEventId++;
  EventRec& r = gRing[gEventId % EVENT_RING];
  r.id = gEventId;
  r.ts = ts;
  strlcpy(r.level, level, sizeof(r.level));
  strlcpy(r.msg, text, sizeof(r.msg));
  portEXIT_CRITICAL(&gEventMux);
  logf("[EVENT/%s] %s", level, text);
}

uint32_t eventId() { return gEventId; }

static void fillRec(JsonObject o, const EventRec& r) {
  o["id"] = r.id;
  o["level"] = String(r.level);
  o["msg"] = String(r.msg);
  o["ts"] = r.ts;
}

static void fillEvent(JsonObject o) {
  EventRec r;
  portENTER_CRITICAL(&gEventMux);
  if (gEventId) r = gRing[gEventId % EVENT_RING];
  else { r.id = 0; r.ts = 0; r.level[0] = 0; r.msg[0] = 0; }
  portEXIT_CRITICAL(&gEventMux);
  fillRec(o, r);
}

String lastEventJson() {
  JsonDocument doc;
  fillEvent(doc.to<JsonObject>());
  String out;
  serializeJson(doc, out);
  return out;
}

String eventsJson(size_t maxItems) {
  if (maxItems > EVENT_RING) maxItems = EVENT_RING;
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  EventRec copy[EVENT_RING];
  uint32_t id;
  portENTER_CRITICAL(&gEventMux);
  id = gEventId;
  memcpy(copy, gRing, sizeof(copy));
  portEXIT_CRITICAL(&gEventMux);
  for (size_t k = 0; k < maxItems && k < id; k++) {
    const EventRec& r = copy[(id - k) % EVENT_RING];
    if (r.id != id - k) break;  // overwritten
    fillRec(arr.add<JsonObject>(), r);
  }
  String out;
  serializeJson(doc, out);
  return out;
}

String stateJson(bool stableOnly) {
  StoveStatus s = gController.getStatusSnapshot();
  uint32_t timerMs = gController.getAutoShutdownRemainingMs();

  JsonDocument doc;
  doc["state"] = (int)s.state;
  doc["raw"] = s.rawStateValue;
  if (s.state == STOVE_ALARM_OTHER) {
    doc["stateName"] = String("Alarma (código ") + s.rawStateValue + ")";
  } else {
    doc["stateName"] = stateName(s.state);
  }
  doc["alarm"] = stoveIsAlarm(s.state);
  doc["display"] = gController.displayText();
  doc["desiredPower"] = gController.desiredPower();
  doc["target"] = gController.targetTemp();
  doc["offAt"] = gController.offAtTemp();
  doc["comm"] = s.commOk;
  doc["on"] = gController.isOn();
  doc["power"] = s.powerLevel;
  doc["temp"] = serialized(String(s.ambientTemp, 1));
  doc["canShutdown"] = s.canShutdown;
  doc["safeOffInMin"] = (int)((s.msRemainingToAllowShutdown + 59999UL) / 60000UL);
  doc["timerMin"] = timerMs ? (int)((timerMs + 59999UL) / 60000UL) : 0;
  doc["adjusting"] = gController.isPowerAdjustInProgress();
  doc["schedEnabled"] = gScheduler.isGlobalEnabled();
  doc["fw"] = FW_VERSION;
  fillEvent(doc["event"].to<JsonObject>());

  if (!stableOnly) {
    doc["uptime"] = millis() / 1000UL;
    doc["rssi"] = WiFi.RSSI();
    doc["clock"] = (uint32_t)nowEpoch();
    doc["heap"] = ESP.getFreeHeap();
    doc["fan"] = gController.fanRpm();
    JsonArray lh = doc["lvlH"].to<JsonArray>();
    for (uint8_t i = 0; i < 5; i++) lh.add(serialized(String(gController.levelHours(i), 2)));
    doc["onHours"] = serialized(String(gController.onHours(), 1));
    doc["starts"] = gController.starts();
  }

  String out;
  serializeJson(doc, out);
  return out;
}

String diagJson() {
  JsonDocument doc;
  doc["build"] = String(__DATE__) + " " + __TIME__;
  doc["sketchMd5"] = ESP.getSketchMD5();
  doc["sketchSize"] = ESP.getSketchSize();
  doc["fw"] = FW_VERSION;
  doc["id"] = gSettings.deviceId();
  doc["resetReason"] = logResetReason();
  doc["uptime"] = millis() / 1000UL;
#ifdef SIMULATION_MODE
  doc["simulation"] = true;
#else
  doc["simulation"] = false;
#endif

  JsonObject mem = doc["memory"].to<JsonObject>();
  mem["heapFree"] = ESP.getFreeHeap();
  mem["heapMin"] = ESP.getMinFreeHeap();
  mem["heapMaxBlock"] = ESP.getMaxAllocHeap();
  fillTaskStackInfo(mem["stackFreeBytes"].to<JsonObject>());

  JsonObject wifi = doc["wifi"].to<JsonObject>();
  wifi["connected"] = WiFi.status() == WL_CONNECTED;
  wifi["ssid"] = WiFi.SSID();
  wifi["rssi"] = WiFi.RSSI();
  wifi["channel"] = WiFi.channel();
  wifi["ip"] = WiFi.localIP().toString();
  wifi["mac"] = WiFi.macAddress();

  const DeviceSettings& st = gSettings.get();
  JsonObject mq = doc["mqtt"].to<JsonObject>();
  mq["enabled"] = gSettings.mqttEnabled();
  mq["connected"] = gMqtt.connected();
  mq["status"] = gMqtt.statusText();
  mq["host"] = st.mqttHost;
  mq["user"] = st.mqttUser;
  mq["base"] = st.baseTopic;
  mq["loopStalledMs"] = gMqtt.stalledMs();
  mq["publishOk"] = gMqtt.publishOk();
  mq["publishFail"] = gMqtt.publishFail();
  mq["reconnects"] = gMqtt.reconnects();
  mq["echoAgoMs"] = gMqtt.echoAgoMs();
  mq["clientState"] = gMqtt.clientState();
  mq["lastPublishOkAgoMs"] = gMqtt.lastPublishOkAgoMs();
  doc["webPasswordSet"] = st.webPass.length() > 0;

  JsonObject tm = doc["time"].to<JsonObject>();
  tm["clock"] = (uint32_t)nowEpoch();
  tm["timezone"] = st.timezone;

  CommStats cs = gComm.stats();
  JsonObject comm = doc["comm"].to<JsonObject>();
  comm["reads"] = cs.reads;
  comm["ok"] = cs.ok;
  comm["retries"] = cs.retries;
  comm["timeouts"] = cs.timeouts;
  comm["badChecksum"] = cs.badChecksum;
  comm["extraBytes"] = cs.extraBytes;
  comm["writes"] = cs.writes;
  if (cs.lastOkMs) comm["lastOkAgoSec"] = (millis() - cs.lastOkMs) / 1000UL;

  StoveStatus s = gController.getStatusSnapshot();
  StoveController::DebugInfo d = gController.debugInfo();
  JsonObject c = doc["controller"].to<JsonObject>();
  c["state"] = (int)s.state;
  c["raw"] = s.rawStateValue;
  c["on"] = gController.isOn();
  c["power"] = s.powerLevel;
  c["temp"] = serialized(String(s.ambientTemp, 1));
  c["commOk"] = s.commOk;
  c["canShutdown"] = s.canShutdown;
  c["msSinceOn"] = s.msSinceOn;
  c["msSinceStateChange"] = d.msSinceStateChange;
  c["busy"] = gController.isBusy();
  c["commFails"] = d.commFails;
  c["pendingPower"] = d.pendingPower;
  c["displayAwakeWindowMs"] = d.awakeWindowMs;
  c["powerKeysInverted"] = d.keysInverted;
  c["autoShutdownRemainingMs"] = gController.getAutoShutdownRemainingMs();

  String out;
  serializeJson(doc, out);
  return out;
}

String scheduleJson() {
  JsonDocument doc;
  doc["enabled"] = gScheduler.isGlobalEnabled();
  JsonArray arr = doc["entries"].to<JsonArray>();
  for (size_t i = 0; i < MAX_SCHEDULE_ENTRIES; i++) {
    ScheduleEntry e = gScheduler.getEntry(i);
    JsonObject o = arr.add<JsonObject>();
    o["i"] = i;
    o["active"] = e.active;
    o["day"] = (uint8_t)e.day;
    o["hour"] = e.hour;
    o["minute"] = e.minute;
    o["power"] = e.targetPower;
    o["duration"] = e.duration;
  }
  String out;
  serializeJson(doc, out);
  return out;
}

}  // namespace Telemetry
