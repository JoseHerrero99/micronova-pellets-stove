#include "Settings.h"
#include <WiFi.h>

Settings gSettings;

static const char* NS = "stovecfg";

void Settings::begin() {
  uint64_t mac = ESP.getEfuseMac();
  char id[8];
  snprintf(id, sizeof(id), "%02x%02x%02x", (unsigned)((mac >> 24) & 0xFF), (unsigned)((mac >> 32) & 0xFF), (unsigned)((mac >> 40) & 0xFF));
  _id = id;

  Preferences p;
  if (p.begin(NS, true)) {
    _s.mqttHost = p.getString("mqHost", "");
    _s.mqttPort = p.getUShort("mqPort", MQTT_DEFAULT_PORT);
    _s.mqttUser = p.getString("mqUser", "");
    _s.mqttPass = p.getString("mqPass", "");
    _s.mqttInsecure = p.getBool("mqInsec", false);
    _s.baseTopic = p.getString("base", "");
    _s.timezone = p.getString("tz", DEFAULT_TIMEZONE);
    _s.webPass = p.getString("webPass", "");
    p.end();
  }
  if (_s.baseTopic.length() == 0) _s.baseTopic = String(MQTT_DEFAULT_BASE) + "/" + _id;
  if (_s.timezone.length() == 0) _s.timezone = DEFAULT_TIMEZONE;
}

void Settings::save(const DeviceSettings& s) {
  _s = s;
  if (_s.baseTopic.length() == 0) _s.baseTopic = String(MQTT_DEFAULT_BASE) + "/" + _id;
  while (_s.baseTopic.endsWith("/")) _s.baseTopic.remove(_s.baseTopic.length() - 1);
  if (_s.timezone.length() == 0) _s.timezone = DEFAULT_TIMEZONE;

  Preferences p;
  if (!p.begin(NS, false)) return;
  p.putString("mqHost", _s.mqttHost);
  p.putUShort("mqPort", _s.mqttPort);
  p.putString("mqUser", _s.mqttUser);
  p.putString("mqPass", _s.mqttPass);
  p.putBool("mqInsec", _s.mqttInsecure);
  p.putString("base", _s.baseTopic);
  p.putString("tz", _s.timezone);
  p.putString("webPass", _s.webPass);
  p.end();
}
