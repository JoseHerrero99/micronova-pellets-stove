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
    bool on;
    if (!parseBool(payload, on)) return RemoteResult::Invalid;
    if (on == gController.isOn()) return RemoteResult::Noop;
    return fromQueue(on ? cmdStart() : cmdShutdown());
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
    if (i < 0 || i >= (int)MAX_SCHEDULE_ENTRIES || day < 1 || day > 7 ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59 || power < 1 || power > 5) {
      return RemoteResult::Invalid;
    }
    bool active = d["active"] | false;
    return fromQueue(cmdSchedApply(i, active, day, hour, minute, power));
  }

  return RemoteResult::Invalid;
}
