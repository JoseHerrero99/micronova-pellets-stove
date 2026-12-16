#include "Telemetry.h"
#include "AppGlobals.h"
#include "MqttBridge.h"
#include "Settings.h"
#include "TaskManager.h"
#include <ArduinoJson.h>
#include <WiFi.h>
#include <time.h>

namespace {

portMUX_TYPE gEventMux = portMUX_INITIALIZER_UNLOCKED;
uint32_t gEventId = 0;
char gEventLevel[8] = "";
char gEventMsg[112] = "";
uint32_t gEventTs = 0;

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
  portENTER_CRITICAL(&gEventMux);
  gEventId++;
  strlcpy(gEventLevel, level, sizeof(gEventLevel));
  strlcpy(gEventMsg, text, sizeof(gEventMsg));
  gEventTs = (uint32_t)nowEpoch();
  portEXIT_CRITICAL(&gEventMux);
  logf("[EVENT/%s] %s", level, text);
}

uint32_t eventId() { return gEventId; }

static void fillEvent(JsonObject o) {
  char level[sizeof(gEventLevel)];
  char msg[sizeof(gEventMsg)];
  uint32_t id, ts;
  portENTER_CRITICAL(&gEventMux);
  id = gEventId;
  ts = gEventTs;
  memcpy(level, gEventLevel, sizeof(level));
  memcpy(msg, gEventMsg, sizeof(msg));
  portEXIT_CRITICAL(&gEventMux);
  o["id"] = id;
  o["level"] = String(level);
  o["msg"] = String(msg);
  o["ts"] = ts;
}

String lastEventJson() {
  JsonDocument doc;
  fillEvent(doc.to<JsonObject>());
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
  }
  String out;
  serializeJson(doc, out);
  return out;
}

}  // namespace Telemetry
