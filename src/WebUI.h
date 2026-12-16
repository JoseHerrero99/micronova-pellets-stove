/**
 * @file WebUI.h
 * @brief Local web server: dashboard, JSON API, setup portal and OTA updates
 *
 * Routes:
 *   GET  /                 dashboard (same page used remotely, talks to /api here)
 *   GET  /api/state        device state (see Telemetry::stateJson)
 *   GET  /api/schedule     scheduler (see Telemetry::scheduleJson)
 *   GET  /api/info         network / MQTT info
 *   POST /api/set/<cmd>    same commands as MQTT (see RemoteCommands.h)
 *   GET  /setup            WiFi / MQTT / general configuration
 *   GET  /update           firmware upload (OTA)
 */

#pragma once

#include <Arduino.h>
#include <WebServer.h>
#include <DNSServer.h>

class WebUI {
public:
  void begin();
  void loop();

  /** @brief true while a chunked firmware update is in progress (do not reboot) */
  bool updating() const { return _chunkActive; }

private:
  WebServer _srv{80};
  DNSServer _dns;
  bool _dnsRunning = false;
  uint32_t _restartAtMs = 0;
  bool _otaOk = false;
  bool _otaRefused = false;
  uint32_t _otaBytes = 0;

  // Chunked, resumable firmware update (for weak WiFi): see /api/ota/*
  bool _chunkActive = false;
  uint32_t _chunkSize = 0;      ///< total firmware size announced by begin
  uint32_t _chunkOffset = 0;    ///< bytes already written to flash
  uint32_t _chunkLastMs = 0;
  bool _chunkBadOffset = false;
  void chunkAbort(const char* why);
  void handleChunkBegin();
  void handleChunkStatus();
  void handleChunkDone();
  void handleChunkUpload();
  void handleChunkFinish();

  bool authorized();
  void sendJson(int code, const String& body);
  void sendDashboard();
  void sendSetupPage(const String& notice = "");
  void handleSetupSave();
  void handleCommand(const String& name);
  void handleScan();
  void handleInfo();
  void handleUpdatePage();
  void handleUpdateDone();
  void handleUpdateUpload();
  void scheduleRestart(uint32_t delayMs = 1200) { _restartAtMs = millis() + delayMs; }
};

extern WebUI gWeb;
