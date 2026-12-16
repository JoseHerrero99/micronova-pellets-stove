#include "StoveComm.h"

static const TickType_t MUTEX_WAIT = pdMS_TO_TICKS(2000);

StoveComm::StoveComm(): _rxPin(-1), _txPin(-1), _enPin(-1), _serial(&Serial2), _serialMutex(nullptr) {}

void StoveComm::begin(int rxPin, int txPin, int enPin){
  _rxPin=rxPin; _txPin=txPin; _enPin=enPin;
  _serial->end();
  _serial->begin(STOVE_SERIAL_BAUD, STOVE_SERIAL_CONFIG, _rxPin, _txPin);
  pinMode(_enPin, OUTPUT);
  disableRx();
  _serialMutex = xSemaphoreCreateMutex();
  logInfo("StoveComm REAL initialized.");
}

void StoveComm::enableRx(){ digitalWrite(_enPin, LOW); _rxEnabled = true; }
void StoveComm::disableRx(){ digitalWrite(_enPin, HIGH); _rxEnabled = false; }

CommStats StoveComm::stats(){
  CommStats s;
  if (_serialMutex && xSemaphoreTake(_serialMutex, pdMS_TO_TICKS(50)) == pdTRUE){
    s = _stats;
    xSemaphoreGive(_serialMutex);
  } else {
    s = _stats;
  }
  return s;
}

int StoveComm::readOnce(uint8_t location, uint8_t addr, uint8_t& value){
  // Anything still in the buffer is stale and would be mistaken for the answer
  while (_serial->available()) _serial->read();

  _serial->write(location);
  _serial->flush();
  _serial->write(addr);
  _serial->flush();

  enableRx();

  uint8_t buf[8];
  int n = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < STOVE_READ_TIMEOUT_MS){
    while (_serial->available() && n < (int)sizeof(buf)) buf[n++] = _serial->read();
    if (n >= 2) break;
    delay(2);
  }
  if (n >= 2){
    // One byte lasts ~9 ms at 1200 baud 8N2: give stray trailing bytes time to show up
    delay(25);
    while (_serial->available() && n < (int)sizeof(buf)) buf[n++] = _serial->read();
  }
  disableRx();

  if (_debug){
    char dbg[64];
    int len = snprintf(dbg, sizeof(dbg), "[stove] RD loc=%02X addr=%02X ->", location, addr);
    for (int i = 0; i < n && len < (int)sizeof(dbg) - 4; i++) len += snprintf(dbg + len, sizeof(dbg) - len, " %02X", buf[i]);
    logInfo(dbg);
  }

  if (n < 2) return 1;

#if STOVE_VERIFY_CHECKSUM
  // Frame = [checksum, value] with checksum - value == addr. Search every adjacent pair so
  // a valid frame is still found when noise adds bytes before or after it.
  for (int i = 0; i + 1 < n; i++){
    uint8_t param = (uint8_t)(buf[i] - buf[i + 1]);
    if (param == addr || param == (uint8_t)(addr + location)){
      value = buf[i + 1];
      if (n > 2) _stats.extraBytes++;
      return 0;
    }
  }
  return 2;
#else
  value = buf[n - 1];
  return 0;
#endif
}

bool StoveComm::readFromStove(uint8_t location, uint8_t addr, uint8_t& value){
  if (!_serialMutex) return false;
  if (xSemaphoreTake(_serialMutex, MUTEX_WAIT) != pdTRUE) return false;

  _stats.reads++;
  bool ok = false;
  for (int attempt = 0; attempt < STOVE_READ_RETRIES && !ok; attempt++){
    if (attempt > 0){
      _stats.retries++;
      delay(40);
    }
    int r = readOnce(location, addr, value);
    if (r == 0) ok = true;
    else if (r == 1) _stats.timeouts++;
    else _stats.badChecksum++;
  }
  if (ok){
    _stats.ok++;
    _stats.lastOkMs = millis() ? millis() : 1;
  }
  xSemaphoreGive(_serialMutex);
  return ok;
}

bool StoveComm::readRAM(uint8_t address, uint8_t& value) {
  return readFromStove(STOVE_OFFSET_RAM_READ, address, value);
}
bool StoveComm::readEEPROM(uint8_t address, uint8_t& value) {
  return readFromStove(STOVE_OFFSET_EEPROM_READ, address, value);
}

void StoveComm::writeToStove(uint8_t location, uint8_t address, uint8_t data){
  if (!_serialMutex) return;
  if (xSemaphoreTake(_serialMutex, MUTEX_WAIT) != pdTRUE) return;

  disableRx();
  uint8_t frame[4] = { location, address, data, checksum(location, address, data) };
  _serial->write(frame, sizeof(frame));
  _serial->flush();  // keep the lock until the frame is really on the wire
  _stats.writes++;

  if (_debug) logf("[stove] WR %02X %02X %02X %02X", frame[0], frame[1], frame[2], frame[3]);
  xSemaphoreGive(_serialMutex);
}

void StoveComm::writeRAM(uint8_t address, uint8_t data) {
  writeToStove(STOVE_OFFSET_RAM_WRITE, address, data);
}
void StoveComm::writeEEPROM(uint8_t address, uint8_t data) {
  writeToStove(STOVE_OFFSET_EEPROM_WRITE, address, data);
}
