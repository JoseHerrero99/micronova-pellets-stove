#include "DumpJob.h"
#include "AppGlobals.h"

namespace {

volatile bool gRunning = false;
bool gRam = true;
uint8_t gFrom = 0, gTo = 0;
volatile int gDone = 0;
int16_t gValues[256];
bool gHasResult = false;

void dumpTask(void*) {
  for (int a = gFrom; a <= gTo; a++) {
    uint8_t v;
    bool ok = gRam ? gComm.readRAM((uint8_t)a, v) : gComm.readEEPROM((uint8_t)a, v);
    gValues[a] = ok ? v : -1;
    gDone++;
    vTaskDelay(pdMS_TO_TICKS(5));
  }
  gRunning = false;
  logf("[dump] terminado (%d direcciones)", (int)gDone);
  vTaskDelete(nullptr);
}

}  // namespace

namespace DumpJob {

bool start(bool ram, uint8_t from, uint8_t to) {
  if (gRunning) return false;
  if (to < from) return false;
  gRam = ram;
  gFrom = from;
  gTo = to;
  gDone = 0;
  gHasResult = true;
  for (int i = 0; i < 256; i++) gValues[i] = -1;
  gRunning = true;
  logf("[dump] %s 0x%02X-0x%02X", ram ? "RAM" : "EEPROM", from, to);
  if (xTaskCreatePinnedToCore(dumpTask, "TaskDump", 4096, nullptr, 1, nullptr, 1) != pdPASS) {
    gRunning = false;
    return false;
  }
  return true;
}

String json() {
  String out;
  out.reserve(1600);
  out += "{\"running\":";
  out += gRunning ? "true" : "false";
  if (!gHasResult) {
    out += "}";
    return out;
  }
  out += ",\"space\":\"";
  out += gRam ? "ram" : "eeprom";
  out += "\",\"from\":";
  out += gFrom;
  out += ",\"to\":";
  out += gTo;
  out += ",\"done\":";
  out += (int)gDone;
  out += ",\"total\":";
  out += (gTo - gFrom + 1);
  out += ",\"values\":[";
  for (int a = gFrom; a <= gTo; a++) {
    if (a != gFrom) out += ',';
    out += gValues[a];
  }
  out += "]}";
  return out;
}

}  // namespace DumpJob
