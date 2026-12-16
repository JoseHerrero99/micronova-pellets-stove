#include "SimStoveComm.h"

static const uint32_t DISPLAY_AWAKE_MS = 5000;
static const uint32_t POWER_APPLY_DELAY_MS = 2500;
static const uint8_t OFF_PRESSES_NEEDED = 10;

SimStoveComm::SimStoveComm() {}

void SimStoveComm::begin(int rxPin, int txPin, int enPin){
  (void)rxPin; (void)txPin; (void)enPin;
  logInfo("[SIM] Initialized.");
}

void SimStoveComm::simulateLoop(){
  if (_state == 0 || _state > 6) return;
  if (_state == 6){
    if (millis() - _lastStateChangeMs >= 10000){
      _state = 0;
      _lastStateChangeMs = millis();
    }
    return;
  }
  advance();
}

void SimStoveComm::advance(){
  uint32_t elapsed = millis() - _startMs;
  if (_state == 1 && elapsed >= _tStarting){
    _state = 2; _lastStateChangeMs = millis();
  } else if (_state == 2 && elapsed >= (_tStarting + _tLoading)){
    _state = 3; _lastStateChangeMs = millis();
  } else if (_state == 3 && elapsed >= (_tStarting + _tLoading + _tFire)){
    _state = 4; _lastStateChangeMs = millis();
  }
}

bool SimStoveComm::readRAM(uint8_t address, uint8_t& value){
  _stats.reads++;
  if (_failureMode){
    _stats.timeouts++;
    return false;
  }
  if (_powerApplyAt && (int32_t)(millis() - _powerApplyAt) >= 0){
    _power = _powerPending;
    _powerApplyAt = 0;
  }
  switch (address){
    case RAM_ADDR_STATE:          value = _state; break;
    case RAM_ADDR_AMBIENT_TEMP:   value = (uint8_t)constrain((int)(ambientTempCalc() * 2.0f), 0, 255); break;
    case RAM_ADDR_POWER_FEEDBACK: value = _power; break;
    default:
      if (address >= RAM_ADDR_DISPLAY && address < RAM_ADDR_DISPLAY + DISPLAY_TEXT_LEN) {
        static const char* const names[] = {"APAGADO", "ENCENDIENDO", "ESPERA  WAIT", "ENCENDIDO", "TRABAJANDO",
                                            "LIMPIEZA", "APAGANDO", "STANDBY", "SIN PELLET", "FALLO ENCENDIDO", "ALARMA"};
        const char* n = _state <= 10 ? names[_state] : "ALARMA";
        size_t i = address - RAM_ADDR_DISPLAY;
        value = i < strlen(n) ? (uint8_t)n[i] : ' ';
      } else {
        value = 0;
      }
      break;
  }
  _stats.ok++;
  _stats.lastOkMs = millis() ? millis() : 1;
  return true;
}

bool SimStoveComm::readEEPROM(uint8_t address, uint8_t& value){
  if (_failureMode) return false;
  value = address ^ 0xEE;
  return true;
}

void SimStoveComm::writeRAM(uint8_t address, uint8_t data){
  _stats.writes++;
  if (_debug) logf("[sim] WR 0x%02X = 0x%02X", address, data);
  if (_failureMode) return;

  if (address == RAM_ADDR_STATE && data == STOVE_STATE_TURN_ON){
    if (_state == 0){
      _state = 1; _startMs = millis(); _lastStateChangeMs = millis();
      logInfo("[SIM] Start accepted.");
    }
    return;
  }
  if (address != RAM_ADDR_COMMAND) return;

  uint32_t now = millis();
  if (data == COMMAND_POWER_UP || data == COMMAND_POWER_DOWN){
    if ((int32_t)(now - _displayAwakeUntil) >= 0){
      _displayAwakeUntil = now + DISPLAY_AWAKE_MS;  // first key press only wakes the display
      return;
    }
    _displayAwakeUntil = now + DISPLAY_AWAKE_MS;
    if (data == COMMAND_POWER_UP && _powerPending < 5) _powerPending++;
    else if (data == COMMAND_POWER_DOWN && _powerPending > 1) _powerPending--;
    _powerApplyAt = now + POWER_APPLY_DELAY_MS;
  } else if (data == COMMAND_SHUTDOWN_STEP){
    if (now - _lastOffPressMs > 400) _offPresses = 0;  // key released: start counting again
    _lastOffPressMs = now;
    if (++_offPresses >= OFF_PRESSES_NEEDED && _state != 0 && _state != 6){
      _state = 6;
      _lastStateChangeMs = now;
      _offPresses = 0;
      logInfo("[SIM] Shutdown sequence (Cleaning).");
    }
  }
}

void SimStoveComm::writeEEPROM(uint8_t address, uint8_t data){
  (void)address; (void)data;
  _stats.writes++;
}

void SimStoveComm::forceState(uint8_t st){
  _state = st;
  if (st == 1) _startMs = millis();
  _lastStateChangeMs = millis();
  logf("[SIM] Forzado estado=%u", st);
}

void SimStoveComm::forcePower(uint8_t p){
  if (p < 1) p = 1;
  if (p > 5) p = 5;
  _power = _powerPending = p;
  _powerApplyAt = 0;
  logf("[SIM] Forzado potencia=%u", p);
}

void SimStoveComm::forceTempBase(int t){
  _ambientBase = (float)t;
  logf("[SIM] Base temp=%d", t);
}

void SimStoveComm::enableFailureMode(bool en){
  _failureMode = en;
  logf("[SIM] Failure mode=%d", en ? 1 : 0);
}

float SimStoveComm::ambientTempCalc() const{
  float phase = (millis() % 60000) / 60000.0f;
  float delta = sinf(phase * 3.14159f) * 2.0f;
  return _ambientBase + delta;
}
