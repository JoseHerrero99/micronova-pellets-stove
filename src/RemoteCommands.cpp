#include "RemoteCommands.h"
#include "AppGlobals.h"
#include <ArduinoJson.h>

namespace {

bool parseBool(const String& p, bool& out) {
  String s = p;
  s.trim();
  s.toLowerCase();
  if (s == "on" || s == "1" || s == "true") { out = true; return true; }
  if (s == "off" || s == "0" || s == "false") { out = false; return true; }
  return false;
}

bool parseNumber(const String& p, long& out) {
  String s = p;
  s.trim();
  if (s.length() == 0 || !isDigit(s[0])) return false;
  out = lroundf(s.toFloat());
  return true;
}

RemoteResult fromQueue(bool ok) { return ok ? RemoteResult::Ok : RemoteResult::QueueFull; }

}  // namespace

RemoteResult handleRemoteCommand(const String& name, const String& payload) {
  if (name == "power") {
    String p = payload;
    p.trim();
    bool on;
    uint8_t level = 0;
    uint32_t timer = 0;
    if (p.startsWith("{")) {
      // {"on":true,"level":3,"timer":120}: start with a power level and an auto-off timer
      JsonDocument d;
      if (deserializeJson(d, p)) return RemoteResult::Invalid;
      on = d["on"] | true;
      int l = d["level"] | 0;
      int t = d["timer"] | 0;
      if (l < 0 || l > 5 || t < 0 || t > AUTO_SHUTDOWN_MAX_MIN) return RemoteResult::Invalid;
      level = (uint8_t)l;
      timer = (uint32_t)t;
    } else if (!parseBool(p, on)) {
      return RemoteResult::Invalid;
    }
    if (on == gController.isOn()) {
      // Light again while the stove is still in its final cleaning cycle
      if (on && gController.getStatusSnapshot().state == STOVE_FINAL_CLEAN) return fromQueue(cmdStoveAction(3));
      return RemoteResult::Noop;
    }
    return fromQueue(on ? cmdStart(level, timer) : cmdShutdown());
  }

  if (name == "stove") {
    // Advanced: clean = jump to final cleaning now, restart = light again during final cleaning
    String s = payload;
    s.trim();
    s.toLowerCase();
    if (s == "clean") return fromQueue(cmdStoveAction(1));
    if (s == "restart") return fromQueue(cmdStoveAction(3));
    return RemoteResult::Invalid;
  }

  if (name == "offat") {
    // Switch off when the room reaches this temperature (whole degrees), 0 cancels
    long t;
    if (!parseNumber(payload, t) || t < 0 || t > 40 || (t > 0 && t < 7)) return RemoteResult::Invalid;
    return fromQueue(cmdSetOffAt((uint8_t)t));
  }

  if (name == "level") {
    long l;
    if (!parseNumber(payload, l) || l < 1 || l > 5) return RemoteResult::Invalid;
    return fromQueue(cmdSetPower((uint8_t)l));
  }

  if (name == "timer") {
    long m;
    if (!parseNumber(payload, m) || m < 0 || m > AUTO_SHUTDOWN_MAX_MIN) return RemoteResult::Invalid;
    return fromQueue(cmdSetTimer((uint32_t)m));
  }

  if (name == "target") {
    // Thermostat setpoint in whole degrees (7 - 40)
    String s = payload;
    s.trim();
    if (s.length() == 0 || !isDigit(s[0])) return RemoteResult::Invalid;
    float t = s.toFloat();
    if (t < TARGET_TEMP_MIN_C || t > TARGET_TEMP_MAX_C) return RemoteResult::Invalid;
    return fromQueue(cmdSetTarget((uint8_t)lroundf(t)));
  }

  if (name == "sched/enable") {
    bool en;
    if (!parseBool(payload, en)) return RemoteResult::Invalid;
    return fromQueue(cmdSchedEnable(en));
  }

  if (name == "sched/entry") {
    JsonDocument d;
    if (deserializeJson(d, payload)) return RemoteResult::Invalid;
    int i = d["i"] | -1;
    int day = d["day"] | 0;
    int hour = d["hour"] | -1;
    int minute = d["minute"] | -1;
    int power = d["power"] | 0;
    int duration = d["duration"] | 0;
    if (i < 0 || i >= (int)MAX_SCHEDULE_ENTRIES || day < 1 || day > 7 ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59 || power < 1 || power > 5 ||
        duration < 0 || duration > AUTO_SHUTDOWN_MAX_MIN) {
      return RemoteResult::Invalid;
    }
    bool active = d["active"] | false;
    return fromQueue(cmdSchedApply(i, active, day, hour, minute, power, (uint16_t)duration));
  }

  return RemoteResult::Invalid;
}
