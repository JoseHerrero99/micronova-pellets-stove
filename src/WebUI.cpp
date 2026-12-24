#include "WebUI.h"
#include "AppGlobals.h"
#include "DumpJob.h"
#include "History.h"
#include "MqttBridge.h"
#include "RemoteCommands.h"
#include "Settings.h"
#include "Telemetry.h"
#include "WiFiManager.h"
#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_task_wdt.h>

WebUI gWeb;

// Dashboard embedded from web/index.html (see board_build.embed_txtfiles)
extern const char dashboardStart[] asm("_binary_web_index_html_start");
extern const char dashboardEnd[] asm("_binary_web_index_html_end");

namespace {

String esc(const String& in) {
  String o;
  o.reserve(in.length() + 8);
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      default: o += c;
    }
  }
  return o;
}

const char PAGE_HEAD[] PROGMEM = R"HTML(<!doctype html><html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Estufa</title>
<style>
:root{color-scheme:dark}
body{margin:0;font:16px system-ui,sans-serif;background:#12100e;color:#f1e9e2;padding:16px;display:flex;justify-content:center}
main{width:100%;max-width:520px}
h1{font-size:1.4rem;margin:.2em 0 1em}
fieldset{border:1px solid #3a322c;border-radius:14px;margin:0 0 16px;padding:12px 16px 16px;background:#1b1714}
legend{padding:0 8px;color:#ff9a4d;font-weight:600}
label{display:block;margin:12px 0 4px;font-size:.85rem;color:#c9bcb1}
input,select{width:100%;box-sizing:border-box;padding:10px 12px;border-radius:10px;border:1px solid #4a3f37;background:#12100e;color:inherit;font:inherit}
input[type=checkbox]{width:auto;margin-right:8px}
button,a.btn{display:inline-block;padding:12px 18px;border:0;border-radius:12px;background:#ff7a1a;color:#1b0f05;font-weight:700;font-size:1rem;text-decoration:none;cursor:pointer}
a.btn.alt{background:#3a322c;color:#f1e9e2}
.note{background:#2a2118;border:1px solid #ff7a1a55;padding:10px 14px;border-radius:12px;margin-bottom:16px}
small{color:#8f8276}
.row{display:flex;gap:10px;flex-wrap:wrap;margin-top:8px}
</style></head><body><main>)HTML";

}  // namespace

void WebUI::begin() {
  if (MDNS.begin(DEFAULT_HOSTNAME)) MDNS.addService("http", "tcp", 80);

  ArduinoOTA.setHostname(DEFAULT_HOSTNAME);
  if (gSettings.get().webPass.length()) ArduinoOTA.setPassword(gSettings.get().webPass.c_str());
  ArduinoOTA.begin();

  _srv.on("/", HTTP_GET, [this]() { sendDashboard(); });
  _srv.on("/api/state", HTTP_GET, [this]() {
    if (!authorized()) return;
    sendJson(200, Telemetry::stateJson(false));
  });
  _srv.on("/api/schedule", HTTP_GET, [this]() {
    if (!authorized()) return;
    sendJson(200, Telemetry::scheduleJson());
  });
  _srv.on("/api/info", HTTP_GET, [this]() { handleInfo(); });
  _srv.on("/api/scan", HTTP_GET, [this]() { handleScan(); });

  // ---- Remote monitoring / maintenance (used by tools/stovemon.py and tools/ota.py) ----
  _srv.on("/api/diag", HTTP_GET, [this]() {
    if (!authorized()) return;
    sendJson(200, Telemetry::diagJson());
  });
  _srv.on("/api/history", HTTP_GET, [this]() {
    if (!authorized()) return;
    sendJson(200, History::json());
  });
  _srv.on("/api/events", HTTP_GET, [this]() {
    if (!authorized()) return;
    sendJson(200, Telemetry::eventsJson(16));
  });
  _srv.on("/api/log", HTTP_GET, [this]() {
    if (!authorized()) return;
    uint32_t next = 0;
    bool truncated = false;
    String body = logSnapshot(strtoul(_srv.arg("since").c_str(), nullptr, 10), next, truncated);
    _srv.sendHeader("Cache-Control", "no-store");
    _srv.sendHeader("X-Next", String(next));
    _srv.sendHeader("X-Truncated", truncated ? "1" : "0");
    _srv.send(200, "text/plain; charset=utf-8", body);
  });
  _srv.on("/api/debug", HTTP_POST, [this]() {
    if (!authorized()) return;
    bool on = _srv.arg("on") == "1";
    gComm.setDebug(on);
    logf("[debug] tramas del enlace %s", on ? "ON" : "OFF");
    sendJson(200, "{\"ok\":true}");
  });
  _srv.on("/api/dump/start", HTTP_POST, [this]() {
    if (!authorized()) return;
    bool ram = _srv.arg("space") != "ee";
    long from = _srv.hasArg("from") ? strtol(_srv.arg("from").c_str(), nullptr, 0) : 0;
    long to = _srv.hasArg("to") ? strtol(_srv.arg("to").c_str(), nullptr, 0) : 255;
    if (from < 0 || to > 255 || to < from) { sendJson(400, "{\"ok\":false,\"error\":\"range\"}"); return; }
    bool ok = DumpJob::start(ram, (uint8_t)from, (uint8_t)to);
    sendJson(ok ? 200 : 409, ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"busy\"}");
  });
  _srv.on("/api/dump", HTTP_GET, [this]() {
    if (!authorized()) return;
    sendJson(200, DumpJob::json());
  });
  // Research aid: send N presses of a remote key (power/temperature keys only, never ON/OFF)
  // to learn how a given stove reacts. Read the effect with /api/dump?from=0xB9.
  _srv.on("/api/debug/key", HTTP_POST, [this]() {
    if (!authorized()) return;
    long code = strtol(_srv.arg("code").c_str(), nullptr, 0);
    long n = _srv.hasArg("n") ? strtol(_srv.arg("n").c_str(), nullptr, 10) : 1;
    long gap = _srv.hasArg("gap") ? strtol(_srv.arg("gap").c_str(), nullptr, 10) : 600;
    bool allowed = code == COMMAND_POWER_UP || code == COMMAND_POWER_DOWN || code == 0x52 || code == 0x58;
    if (!allowed || n < 1 || n > 8 || gap < 100 || gap > 1500) { sendJson(400, "{\"ok\":false,\"error\":\"args\"}"); return; }
    if (gController.isBusy()) { sendJson(409, "{\"ok\":false,\"error\":\"busy\"}"); return; }
    for (long i = 0; i < n; i++) {
      gComm.writeRAM(RAM_ADDR_COMMAND, (uint8_t)code);
      if (i + 1 < n) delay(gap);
    }
    logf("[debug] tecla 0x%02lX x%ld (cada %ld ms)", code, n, gap);
    sendJson(200, "{\"ok\":true}");
  });
  _srv.on("/api/reboot", HTTP_POST, [this]() {
    if (!authorized()) return;
    if (gController.isBusy()) { sendJson(409, "{\"ok\":false,\"error\":\"busy\"}"); return; }
    logInfo("[web] reinicio solicitado");
    sendJson(200, "{\"ok\":true}");
    scheduleRestart(500);
  });

  static const char* const cmds[] = {"power", "level", "timer", "target", "stove", "offat", "sched/enable", "sched/entry"};
  for (const char* name : cmds) {
    String n(name);
    _srv.on(String("/api/set/") + n, HTTP_POST, [this, n]() { handleCommand(n); });
  }

  _srv.on("/setup", HTTP_GET, [this]() { sendSetupPage(); });
  _srv.on("/setup", HTTP_POST, [this]() { handleSetupSave(); });
  _srv.on("/update", HTTP_GET, [this]() { handleUpdatePage(); });
  _srv.on("/update", HTTP_POST, [this]() { handleUpdateDone(); }, [this]() { handleUpdateUpload(); });

  // Chunked, resumable update: begin -> many small chunks (each retried independently) -> finish
  _srv.on("/api/ota/status", HTTP_GET, [this]() { handleChunkStatus(); });
  _srv.on("/api/ota/begin", HTTP_POST, [this]() { handleChunkBegin(); });
  _srv.on("/api/ota/chunk", HTTP_POST, [this]() { handleChunkDone(); }, [this]() { handleChunkUpload(); });
  _srv.on("/api/ota/finish", HTTP_POST, [this]() { handleChunkFinish(); });

  _srv.onNotFound([this]() {
    if (gWiFiMgr.inSetupAp() && WiFi.status() != WL_CONNECTED) {
      // Captive portal: send everything to the setup page
      _srv.sendHeader("Location", "http://192.168.4.1/setup");
      _srv.send(302, "text/plain", "");
      return;
    }
    _srv.send(404, "text/plain", "Not found");
  });

  _srv.begin();
  logInfo("[WEB] Servidor HTTP en puerto 80");
}

void WebUI::loop() {
  ArduinoOTA.handle();
  _srv.handleClient();

  if (gWiFiMgr.inSetupAp() && !_dnsRunning) {
    _dns.start(53, "*", WiFi.softAPIP());
    _dnsRunning = true;
  } else if (!gWiFiMgr.inSetupAp() && _dnsRunning) {
    _dns.stop();
    _dnsRunning = false;
  }
  if (_dnsRunning) _dns.processNextRequest();

  // A chunked update that went quiet must not keep MQTT paused and flash half-written forever
  if (_chunkActive && millis() - _chunkLastMs > 180000UL) chunkAbort("sin datos durante 3 min");

  if (_restartAtMs && (int32_t)(millis() - _restartAtMs) >= 0) ESP.restart();
}

// ---------------------------------------------------------------------------
// Chunked firmware update
// ---------------------------------------------------------------------------

void WebUI::chunkAbort(const char* why) {
  if (_chunkActive) {
    Update.abort();
    logf("[OTA] por trozos cancelada: %s", why);
  }
  _chunkActive = false;
  _chunkOffset = 0;
  gMqtt.setPaused(false);
}

void WebUI::handleChunkStatus() {
  if (!authorized()) return;
  String b = String("{\"active\":") + (_chunkActive ? "true" : "false") + ",\"offset\":" + _chunkOffset +
             ",\"size\":" + _chunkSize + ",\"busy\":" + (gController.isBusy() ? "true" : "false") + "}";
  sendJson(200, b);
}

void WebUI::handleChunkBegin() {
  if (!authorized()) return;
  uint32_t size = strtoul(_srv.arg("size").c_str(), nullptr, 10);
  String md5 = _srv.arg("md5");
  if (size < 100000 || size > 1900000 || md5.length() != 32) { sendJson(400, "{\"ok\":false,\"error\":\"args\"}"); return; }
  if (gController.isBusy()) { sendJson(409, "{\"ok\":false,\"error\":\"busy\"}"); return; }
  if (_chunkActive) chunkAbort("nueva actualizacion");
  if (!Update.begin(size)) {
    logf("[OTA] begin fallo: %s", Update.errorString());
    sendJson(500, "{\"ok\":false,\"error\":\"begin\"}");
    return;
  }
  Update.setMD5(md5.c_str());
  _chunkActive = true;
  _chunkSize = size;
  _chunkOffset = 0;
  _chunkLastMs = millis();
  gMqtt.setPaused(true);
  logf("[OTA] por trozos: %u bytes", (unsigned)size);
  sendJson(200, "{\"ok\":true,\"offset\":0}");
}

void WebUI::handleChunkUpload() {
  const String& pw = gSettings.get().webPass;
  bool open = pw.length() == 0 || (gWiFiMgr.inSetupAp() && WiFi.status() != WL_CONNECTED);
  if (!open && !_srv.authenticate("admin", pw.c_str())) return;
  HTTPUpload& up = _srv.upload();
  switch (up.status) {
    case UPLOAD_FILE_START:
      // Only accept data that continues exactly where the flash write pointer is
      _chunkBadOffset = !_chunkActive || strtoul(_srv.arg("offset").c_str(), nullptr, 10) != _chunkOffset;
      break;
    case UPLOAD_FILE_WRITE:
      if (_chunkBadOffset || !_chunkActive) break;
      if (Update.write(up.buf, up.currentSize) != up.currentSize) {
        logf("[OTA] write fallo: %s", Update.errorString());
        chunkAbort("error de escritura");
        break;
      }
      _chunkOffset += up.currentSize;
      _chunkLastMs = millis();
      gMqtt.setPaused(true);  // renews the pause window
      vTaskDelay(1);
      esp_task_wdt_reset();
      break;
    default:
      break;
  }
}

void WebUI::handleChunkDone() {
  if (!authorized()) return;
  String b = String("{\"ok\":") + (_chunkBadOffset ? "false" : "true") + ",\"active\":" + (_chunkActive ? "true" : "false") +
             ",\"offset\":" + _chunkOffset + "}";
  sendJson(_chunkBadOffset || !_chunkActive ? 409 : 200, b);
  if (_chunkOffset / 131072 != (_chunkOffset - 1) / 131072 && _chunkOffset > 0) logf("[OTA] %u KB", (unsigned)(_chunkOffset / 1024));
}

void WebUI::handleChunkFinish() {
  if (!authorized()) return;
  if (!_chunkActive || _chunkOffset != _chunkSize) {
    sendJson(409, String("{\"ok\":false,\"error\":\"incomplete\",\"offset\":") + _chunkOffset + "}");
    return;
  }
  bool ok = Update.end(true);  // verifies the MD5 given at begin
  _chunkActive = false;
  if (!ok) {
    logf("[OTA] end fallo: %s", Update.errorString());
    gMqtt.setPaused(false);
    sendJson(500, String("{\"ok\":false,\"error\":\"") + Update.errorString() + "\"}");
    return;
  }
  logf("[OTA] por trozos OK, %u bytes", (unsigned)_chunkSize);
  sendJson(200, "{\"ok\":true}");
  scheduleRestart(1500);
}

bool WebUI::authorized() {
  const String& pw = gSettings.get().webPass;
  if (pw.length() == 0) return true;
  // While provisioning through the setup AP the WPA2 password is the credential
  if (gWiFiMgr.inSetupAp() && WiFi.status() != WL_CONNECTED) return true;
  if (_srv.authenticate("admin", pw.c_str())) return true;
  _srv.requestAuthentication(BASIC_AUTH, "Estufa");
  return false;
}

void WebUI::sendJson(int code, const String& body) {
  _srv.sendHeader("Cache-Control", "no-store");
  _srv.send(code, "application/json", body);
}

void WebUI::sendDashboard() {
  if (!authorized()) return;
  _srv.sendHeader("Cache-Control", "no-cache");
  _srv.setContentLength(dashboardEnd - dashboardStart - 1);  // embedded text ends with a NUL
  _srv.send(200, "text/html", "");
  _srv.sendContent(dashboardStart, dashboardEnd - dashboardStart - 1);
}

void WebUI::handleCommand(const String& name) {
  if (!authorized()) return;
  RemoteResult r = handleRemoteCommand(name, _srv.arg("plain"));
  switch (r) {
    case RemoteResult::Ok:
      gMqtt.requestPublish();
      sendJson(200, "{\"ok\":true}");
      break;
    case RemoteResult::Noop:
      sendJson(200, "{\"ok\":true,\"noop\":true}");
      break;
    case RemoteResult::QueueFull:
      sendJson(503, "{\"ok\":false,\"error\":\"busy\"}");
      break;
    default:
      sendJson(400, "{\"ok\":false,\"error\":\"invalid\"}");
  }
}

void WebUI::handleInfo() {
  if (!authorized()) return;
  const DeviceSettings& s = gSettings.get();
  JsonDocument d;
  d["id"] = gSettings.deviceId();
  d["fw"] = FW_VERSION;
  d["ip"] = WiFi.localIP().toString();
  d["ssid"] = WiFi.SSID();
  d["rssi"] = WiFi.RSSI();
  d["host"] = String(DEFAULT_HOSTNAME) + ".local";
  d["mqttEnabled"] = gSettings.mqttEnabled();
  d["mqttConnected"] = gMqtt.connected();
  d["mqttStatus"] = gMqtt.statusText();
  d["mqttHost"] = s.mqttHost;
  d["base"] = s.baseTopic;
  d["tz"] = s.timezone;
  String out;
  serializeJson(d, out);
  sendJson(200, out);
}

void WebUI::handleScan() {
  if (!authorized()) return;
  int n = WiFi.scanNetworks(false, false);
  JsonDocument d;
  JsonArray arr = d.to<JsonArray>();
  for (int i = 0; i < n; i++) arr.add(WiFi.SSID(i));
  WiFi.scanDelete();
  String out;
  serializeJson(d, out);
  sendJson(200, out);
}

void WebUI::sendSetupPage(const String& notice) {
  if (!authorized()) return;
  const DeviceSettings& s = gSettings.get();

  String h;
  h.reserve(5000);
  h += FPSTR(PAGE_HEAD);
  h += F("<h1>&#128293; Configuraci&oacute;n de la estufa</h1>");
  if (notice.length()) h += "<div class=note>" + notice + "</div>";
  h += F("<form method=post action=/setup>");

  h += F("<fieldset><legend>WiFi</legend><label>Red (SSID)</label><input name=ssid list=nets value=\"");
  h += esc(gWiFiMgr.getSsid());
  h += F("\" autocomplete=off><datalist id=nets></datalist><label>Contrase&ntilde;a</label>"
         "<input name=wpass type=password placeholder=\"(sin cambios)\" autocomplete=new-password></fieldset>");

  h += F("<fieldset><legend>Acceso remoto (MQTT)</legend>"
         "<small>Broker en la nube, p. ej. HiveMQ Cloud. Dejar el servidor vac&iacute;o desactiva MQTT.</small>"
         "<label>Servidor</label><input name=mhost placeholder=\"xxxx.s1.eu.hivemq.cloud\" value=\"");
  h += esc(s.mqttHost);
  h += F("\"><label>Puerto (8883 = TLS, 1883 = sin cifrar)</label><input name=mport type=number value=\"");
  h += s.mqttPort;
  h += F("\"><label>Usuario</label><input name=muser autocomplete=off value=\"");
  h += esc(s.mqttUser);
  h += F("\"><label>Contrase&ntilde;a</label><input name=mpass type=password placeholder=\"(sin cambios)\" autocomplete=new-password>"
         "<label>Topic base</label><input name=base value=\"");
  h += esc(s.baseTopic);
  h += F("\"><label style=\"margin-top:14px\"><input type=checkbox name=insecure value=1");
  if (s.mqttInsecure) h += F(" checked");
  h += F(">No verificar el certificado TLS (solo para brokers con certificado propio)</label></fieldset>");

  h += F("<fieldset><legend>General</legend><label>Zona horaria (formato POSIX)</label><input name=tz value=\"");
  h += esc(s.timezone);
  h += F("\"><small>Espa&ntilde;a: CET-1CEST,M3.5.0,M10.5.0/3</small>"
         "<label>Contrase&ntilde;a de la web y OTA (usuario: admin; &laquo;-&raquo; para quitarla)</label>"
         "<input name=webpass type=password placeholder=\"");
  h += s.webPass.length() ? F("(sin cambios)") : F("(sin contrase&ntilde;a)");
  h += F("\" autocomplete=new-password></fieldset>"
         "<div class=row><button type=submit>Guardar y reiniciar</button>"
         "<a class=\"btn alt\" href=/>Panel</a><a class=\"btn alt\" href=/update>Actualizar firmware</a></div></form>"
         "<script>fetch('/api/scan').then(r=>r.json()).then(l=>{"
         "document.getElementById('nets').innerHTML=l.map(s=>'<option value=\"'+s.replace(/\"/g,'&quot;')+'\">').join('')}).catch(()=>{})</script>"
         "</main></body></html>");

  _srv.sendHeader("Cache-Control", "no-store");
  _srv.send(200, "text/html", h);
}

void WebUI::handleSetupSave() {
  if (!authorized()) return;

  String ssid = _srv.arg("ssid");
  ssid.trim();
  if (ssid.length() > 32) {
    sendSetupPage("El nombre de la red WiFi es demasiado largo.");
    return;
  }
  String wpass = _srv.arg("wpass");
  if (ssid != gWiFiMgr.getSsid() || wpass.length()) {
    gWiFiMgr.saveCredentials(ssid, wpass.length() ? wpass : gWiFiMgr.getPassword());
  }

  DeviceSettings n = gSettings.get();
  n.mqttHost = _srv.arg("mhost");
  n.mqttHost.trim();
  long port = _srv.arg("mport").toInt();
  n.mqttPort = (port > 0 && port < 65536) ? (uint16_t)port : MQTT_DEFAULT_PORT;
  n.mqttUser = _srv.arg("muser");
  if (_srv.arg("mpass").length()) n.mqttPass = _srv.arg("mpass");
  n.baseTopic = _srv.arg("base");
  n.baseTopic.trim();
  n.mqttInsecure = _srv.hasArg("insecure");
  n.timezone = _srv.arg("tz");
  n.timezone.trim();
  String wp = _srv.arg("webpass");
  if (wp == "-") n.webPass = "";
  else if (wp.length()) n.webPass = wp;
  gSettings.save(n);

  scheduleRestart();
  _srv.send(200, "text/html",
            String(FPSTR(PAGE_HEAD)) +
            F("<h1>&#9989; Guardado</h1><div class=note>La estufa se est&aacute; reiniciando con la nueva configuraci&oacute;n. "
              "Reconecta tu m&oacute;vil a tu WiFi y abre <b>http://estufa.local</b>.</div></main></body></html>"));
}

void WebUI::handleUpdatePage() {
  if (!authorized()) return;
  String h = FPSTR(PAGE_HEAD);
  h += F("<h1>&#128190; Actualizar firmware</h1><fieldset><legend>Fichero .bin</legend>"
         "<form method=post action=/update enctype=multipart/form-data>"
         "<input type=file name=fw accept=.bin required><div class=row><button type=submit>Subir</button>"
         "<a class=\"btn alt\" href=/setup>Volver</a></div></form>"
         "<small>Genera el fichero con <code>pio run</code>: .pio/build/esp32dev/firmware.bin</small></fieldset>"
         "</main></body></html>");
  _srv.send(200, "text/html", h);
}

void WebUI::handleUpdateDone() {
  if (!authorized()) return;
  if (_otaRefused) {
    _srv.send(409, "text/plain", "busy: la estufa esta encendiendo, apagando o ajustando potencia; reintenta en un minuto");
    return;
  }
  String h = FPSTR(PAGE_HEAD);
  h += _otaOk ? F("<h1>&#9989; Firmware actualizado</h1><div class=note>Reiniciando&hellip;</div>")
              : F("<h1>&#10060; Error</h1><div class=note>La actualizaci&oacute;n ha fallado. El firmware anterior sigue activo.</div>");
  h += F("</main></body></html>");
  _srv.send(_otaOk ? 200 : 500, "text/html", h);
  if (_otaOk) scheduleRestart(1500);
}

void WebUI::handleUpdateUpload() {
  const String& pw = gSettings.get().webPass;
  bool open = pw.length() == 0 || (gWiFiMgr.inSetupAp() && WiFi.status() != WL_CONNECTED);
  if (!open && !_srv.authenticate("admin", pw.c_str())) return;  // 401 is sent by handleUpdateDone()
  HTTPUpload& up = _srv.upload();
  switch (up.status) {
    case UPLOAD_FILE_START:
      _otaOk = false;
      _otaBytes = 0;
      // A reboot in the middle of a start / held shutdown / power change would leave the stove half-way
      _otaRefused = gController.isBusy();
      if (_otaRefused) { logInfo("[OTA] rechazado: la estufa esta ocupada"); break; }
      logf("[OTA] Recibiendo %s", up.filename.c_str());
      gMqtt.setPaused(true);
      if (!Update.begin(UPDATE_SIZE_UNKNOWN)) logf("[OTA] begin fallo: %s", Update.errorString());
      break;
    case UPLOAD_FILE_WRITE:
      if (_otaRefused) break;
      if (Update.write(up.buf, up.currentSize) != up.currentSize) logf("[OTA] write fallo: %s", Update.errorString());
      vTaskDelay(1);  // the upload loop never blocks: without this the idle task starves and the task watchdog resets the chip
      esp_task_wdt_reset();
      if ((_otaBytes / 131072) != ((_otaBytes + up.currentSize) / 131072)) logf("[OTA] %u KB", (unsigned)((_otaBytes + up.currentSize) / 1024));
      _otaBytes += up.currentSize;
      break;
    case UPLOAD_FILE_END:
      if (_otaRefused) break;
      _otaOk = Update.end(true);
      if (!_otaOk) { logf("[OTA] end fallo: %s", Update.errorString()); gMqtt.setPaused(false); }
      else logf("[OTA] OK, %u bytes", (unsigned)up.totalSize);
      break;
    case UPLOAD_FILE_ABORTED:
      logf("[OTA] abortado tras %u KB", (unsigned)(_otaBytes / 1024));
      gMqtt.setPaused(false);
      if (!_otaRefused) Update.abort();
      break;
  }
}
