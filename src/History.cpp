#include "History.h"
#include "AppGlobals.h"

namespace {

const size_t HISTORY_SIZE = 360;
const uint32_t INTERVAL_MS = 60000;

struct Sample {
  uint32_t upSec;
  int16_t temp10;
  uint8_t state;
  uint8_t power;
  uint8_t flags;
};

Sample gSamples[HISTORY_SIZE];
size_t gCount = 0;
size_t gHead = 0;  // next slot to write
uint32_t gLastMs = 0;
bool gStarted = false;

}  // namespace

namespace History {

void tick() {
  uint32_t now = millis();
  if (gStarted && now - gLastMs < INTERVAL_MS) return;
  gStarted = true;
  gLastMs = now;

  StoveStatus s = gController.getStatusSnapshot();
  Sample& smp = gSamples[gHead];
  smp.upSec = now / 1000;
  smp.temp10 = (int16_t)lroundf(s.ambientTemp * 10.0f);
  smp.state = s.state;
  smp.power = s.powerLevel;
  smp.flags = (s.commOk ? 1 : 0) | (gController.isOn() ? 2 : 0);
  gHead = (gHead + 1) % HISTORY_SIZE;
  if (gCount < HISTORY_SIZE) gCount++;
}

String json() {
  uint32_t nowSec = millis() / 1000;
  String out;
  out.reserve(gCount * 22 + 64);
  out += "{\"intervalSec\":60,\"samples\":[";
  size_t start = (gHead + HISTORY_SIZE - gCount) % HISTORY_SIZE;
  for (size_t i = 0; i < gCount; i++) {
    const Sample& smp = gSamples[(start + i) % HISTORY_SIZE];
    if (i) out += ',';
    out += '[';
    out += (nowSec - smp.upSec);
    out += ',';
    out += String(smp.temp10 / 10.0f, 1);
    out += ',';
    out += smp.state;
    out += ',';
    out += smp.power;
    out += ',';
    out += smp.flags;
    out += ']';
  }
  out += "]}";
  return out;
}

}  // namespace History
