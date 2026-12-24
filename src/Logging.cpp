#include "Logging.h"
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdarg.h>

#define LOG_RING_SIZE 6144
#define LOG_MAGIC 0x4C4F4731u

// RTC memory is kept across software resets and panics (cleared on power-up)
RTC_NOINIT_ATTR static char s_ring[LOG_RING_SIZE];
RTC_NOINIT_ATTR static uint32_t s_total;
RTC_NOINIT_ATTR static uint32_t s_magic;

static SemaphoreHandle_t s_mutex = nullptr;

static const char* resetReasonName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "INT-WDT";
    case ESP_RST_TASK_WDT: return "TASK-WDT";
    case ESP_RST_WDT: return "WDT";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_DEEPSLEEP: return "deepsleep";
    case ESP_RST_EXT: return "external";
    default: return "unknown";
  }
}

static void ringAppend(const char* s, size_t n) {
  if (s_mutex && xSemaphoreTake(s_mutex, pdMS_TO_TICKS(500)) != pdTRUE) return;
  for (size_t i = 0; i < n; i++) s_ring[(s_total + i) % LOG_RING_SIZE] = s[i];
  s_total += n;
  if (s_mutex) xSemaphoreGive(s_mutex);
}

static void logLine(const char* text) {
  char line[224];
  uint32_t ms = millis();
  int n = snprintf(line, sizeof(line), "[%6lu.%03lu] %s\n", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000), text);
  if (n < 0) return;
  if (n >= (int)sizeof(line)) { n = sizeof(line) - 1; line[n - 1] = '\n'; }
  Serial.write((const uint8_t*)line, n);
  ringAppend(line, n);
}

const char* logResetReason() { return resetReasonName(esp_reset_reason()); }

void logBegin() {
  if (!s_mutex) s_mutex = xSemaphoreCreateMutex();
  bool fresh = (s_magic != LOG_MAGIC);
  if (fresh) {
    memset(s_ring, 0, sizeof(s_ring));
    s_total = 0;
    s_magic = LOG_MAGIC;
  }
  esp_reset_reason_t r = esp_reset_reason();
  logf("=== BOOT reset=%s%s build=%s %s ===", resetReasonName(r), fresh ? " (log vacio)" : "", __DATE__, __TIME__);
}

void logInfo(const char* msg) { logLine(msg); }

void logf(const char* fmt, ...) {
  char buf[192];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  logLine(buf);
}

String logSnapshot(uint32_t since, uint32_t& next, bool& truncated, size_t maxBytes) {
  String out;
  if (!s_mutex) { next = since; truncated = false; return out; }
  xSemaphoreTake(s_mutex, portMAX_DELAY);
  uint32_t total = s_total;
  uint32_t oldest = total > LOG_RING_SIZE ? total - LOG_RING_SIZE : 0;
  truncated = false;
  if (since > total) since = oldest;  // the counter restarted (power cycle): start over
  if (since < oldest) { since = oldest; truncated = true; }
  uint32_t n = total - since;
  if (n > maxBytes) { since = total - maxBytes; truncated = true; n = maxBytes; }
  out.reserve(n + 1);
  for (uint32_t i = 0; i < n; i++) out += s_ring[(since + i) % LOG_RING_SIZE];
  next = total;
  xSemaphoreGive(s_mutex);
  return out;
}
