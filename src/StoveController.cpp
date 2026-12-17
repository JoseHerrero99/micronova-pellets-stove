#include "StoveController.h"
#include <Preferences.h>

StoveController::StoveController():
  _comm(nullptr),
  _stateMutex(nullptr),
  _isOn(false),
  _currentState(STOVE_UNDEFINED),
  _onStartMillis(0),
  _lastStateChangeMillis(0),
  _ambientTemp(0.0f),
  _physicalPower(1),
  _powerAdjustInProgress(false),
  _shutdownInProgress(false),
  _startInProgress(false),
  _autoShutdownEnabled(false),
  _autoShutdownMinutes(0),
  _autoShutdownDeadlineMs(0)
{}

void StoveController::begin(IStoveComm* comm){
  _comm=comm;
  _stateMutex=xSemaphoreCreateMutex();
  Preferences p;
  if (p.begin("stove", true)){
    uint8_t d = p.getUChar("pwr", 0);
    if (d >= 1 && d <= 5) _desiredPower = d;
    _onSeconds = p.getUInt("onSec", 0);
    _starts = p.getUInt("starts", 0);
    if (p.getBytesLength("lvl") == sizeof(_lvlSec)) p.getBytes("lvl", _lvlSec, sizeof(_lvlSec));
    p.end();
  }
  logInfo("StoveController ready.");
}

void StoveController::saveStats(){
  Preferences p;
  if (p.begin("stove", false)){
    p.putUInt("onSec", _onSeconds);
    p.putUInt("starts", _starts);
    p.putBytes("lvl", _lvlSec, sizeof(_lvlSec));
    p.end();
  }
  _statsDirty = false;
  _lastStatsSaveMs = millis();
}

// Accumulates the time the stove is on (called once per poll) and persists it every 10 minutes
void StoveController::tickStats(){
  uint32_t now = millis();
  uint32_t dt = _lastStatsTickMs ? now - _lastStatsTickMs : 0;
  if (dt && _isOn) _onMs += dt;
  // Per-level burning time (pellet estimate): only while the stove is really burning
  if (dt && (_currentState == STOVE_WORKING || _currentState == STOVE_BRAZIER_CLEAN || _currentState == STOVE_STANDBY)){
    uint8_t idx = (_physicalPower >= 1 && _physicalPower <= 5) ? _physicalPower - 1 : 0;
    if (idx != _lvlCur){ _lvlSec[_lvlCur] += _lvlMs / 1000; _lvlMs = 0; _lvlCur = idx; }
    _lvlMs += dt;
    if (_lvlMs >= 1000){ _lvlSec[_lvlCur] += _lvlMs / 1000; _lvlMs %= 1000; _statsDirty = true; }
  }
  _lastStatsTickMs = now;

  // A stove left on for weeks must not make "time on" wrap around (49.7 days) and re-arm the
  // 10 minute shutdown protection: keep the elapsed time saturated at one day
  if (_isOn){
    xSemaphoreTake(_stateMutex, portMAX_DELAY);
    if (now - _onStartMillis > 86400000UL) _onStartMillis = now - 86400000UL;
    xSemaphoreGive(_stateMutex);
  }
  if (_onMs >= 1000){
    _onSeconds += _onMs / 1000;
    _onMs %= 1000;
    _statsDirty = true;
  }
  if (_statsDirty && now - _lastStatsSaveMs > 600000UL) saveStats();
}

void StoveController::waitMenuClosed(){
  // The "SET ..." menu text scrolls for ~9 s after the last key; a new key before that would act inside it
  while (_lastPowerKeyMs && millis() - _lastPowerKeyMs < 10500UL) vTaskDelay(pdMS_TO_TICKS(250));
}

bool StoveController::readTargetRaw(uint8_t& raw){
  uint8_t v;
  if (!_comm || !_comm->readEEPROM(EEPROM_ADDR_TARGET_TEMP, v)) return false;
  if (v < TARGET_TEMP_MIN_C || v > TARGET_TEMP_MAX_C) return false;  // not a plausible setpoint
  _targetRaw = v;
  raw = v;
  return true;
}

bool StoveController::setTargetTemp(uint8_t raw){
  if (!_comm || _shutdownInProgress) return false;
  if (raw < TARGET_TEMP_MIN_C) raw = TARGET_TEMP_MIN_C;
  if (raw > TARGET_TEMP_MAX_C) raw = TARGET_TEMP_MAX_C;
  const int span = TARGET_TEMP_MAX_C - TARGET_TEMP_MIN_C + 1;  // the stove's menu wraps around at both ends

  _powerAdjustInProgress = true;  // keeps the poll task and OTA away while keys are being sent
  waitMenuClosed();
  uint8_t cur;
  bool ok = readTargetRaw(cur);
  if (!ok) emit("warn", "No se pudo leer la temperatura objetivo de la estufa");

  for (int round = 0; ok && round < 3 && cur != raw; round++){
    int up = ((int)raw - (int)cur + span) % span;
    int down = span - up;
    bool goUp = up <= down;
    uint8_t key = goUp ? COMMAND_TEMP_UP : COMMAND_TEMP_DOWN;
    int presses = (goUp ? up : down) + 1;  // the first press only opens the menu
    logf("Objetivo %u -> %u C (ronda %d, %d pulsaciones)", cur, raw, round + 1, presses);
    for (int i = 0; i < presses; i++){
      _comm->writeRAM(RAM_ADDR_COMMAND, key);
      _lastPowerKeyMs = millis();
      vTaskDelay(pdMS_TO_TICKS(POWER_PRESS_GAP_MS));
    }
    // The stove only commits the new setpoint to its EEPROM when the menu closes
    waitMenuClosed();
    vTaskDelay(pdMS_TO_TICKS(500));
    uint8_t after;
    if (!readTargetRaw(after)){ ok = false; break; }
    cur = after;
  }
  _powerAdjustInProgress = false;

  if (ok && cur == raw){
    char msg[64];
    snprintf(msg, sizeof(msg), "Temperatura objetivo: %u °C", raw);
    emit("info", msg);
    return true;
  }
  char msg[96];
  snprintf(msg, sizeof(msg), "No se pudo fijar la temperatura objetivo a %u °C", raw);
  emit("warn", msg);
  return false;
}

void StoveController::saveDesiredPower(uint8_t level){
  if (level == _desiredPower) return;
  _desiredPower = level;
  Preferences p;
  if (p.begin("stove", false)){
    p.putUChar("pwr", level);
    p.end();
  }
}

void StoveController::setStartOptions(uint8_t power, uint32_t minutes){
  _startPower = (power >= 1 && power <= 5) ? power : 0;
  _startTimerMin = minutes;
}

String StoveController::displayText(){
  String s;
  xSemaphoreTake(_stateMutex, portMAX_DELAY);
  s = _display;
  xSemaphoreGive(_stateMutex);
  return s;
}

void StoveController::refreshDisplay(){
  char buf[DISPLAY_TEXT_LEN + 1];
  for (int i = 0; i < DISPLAY_TEXT_LEN; i++){
    uint8_t v;
    if (!_comm || !_comm->readRAM(RAM_ADDR_DISPLAY + i, v)) return;  // keep the previous text
    buf[i] = (v >= 32 && v < 127) ? (char)v : ' ';
  }
  buf[DISPLAY_TEXT_LEN] = 0;
  for (int i = DISPLAY_TEXT_LEN - 1; i >= 0 && buf[i] == ' '; i--) buf[i] = 0;
  xSemaphoreTake(_stateMutex, portMAX_DELAY);
  strlcpy(_display, buf, sizeof(_display));
  _displayForRaw = _rawState;
  _lastDisplayMs = millis();
  xSemaphoreGive(_stateMutex);
}

void StoveController::emit(const char* level, const char* text){
  if (_eventSink) _eventSink(level, text);
  else logf("[%s] %s", level, text);
}

// ---------------------------------------------------------------------------
// State decoding and tracking
// ---------------------------------------------------------------------------

StoveRunState StoveController::decodeState(uint8_t raw){
  if (raw <= (uint8_t)STOVE_ALARM_OTHER) return (StoveRunState)raw;
  return STOVE_ALARM_OTHER;  // codes above 10 are also alarms on every board documented so far
}

void StoveController::noteComm(bool ok){
  if (ok){
    _commFails = 0;
    if (!_commOk){
      _commOk = true;
      emit("info", "Comunicación con la estufa restablecida");
    }
    return;
  }
  if (_commFails < 255) _commFails++;
  if (_commOk && _commFails >= STOVE_COMM_FAIL_THRESHOLD){
    _commOk = false;
    emit("error", "Sin comunicación con la estufa: revisa el cable y el circuito");
  }
}

bool StoveController::refreshState(){
  uint8_t raw;
  bool ok = _comm && _comm->readRAM(RAM_ADDR_STATE, raw);
  noteComm(ok);
  if (ok) applyRawState(raw);
  return ok;
}

void StoveController::applyRawState(uint8_t raw){
  StoveRunState ns = decodeState(raw);
  bool changed;

  xSemaphoreTake(_stateMutex, portMAX_DELAY);
  bool wasOff = _haveState && _currentState == STOVE_OFF;
  changed = !_haveState || ns != _currentState || raw != _rawState;
  _haveState = true;
  _rawState = raw;
  if (changed){
    _currentState = ns;
    _lastStateChangeMillis = millis();
    if (ns == STOVE_OFF){
      if (_isOn && _statsDirty) saveStats();  // the stove just finished: keep the hours
      _isOn = false;
      _onStartMillis = 0;
      _autoShutdownEnabled = false;
      _autoShutdownMinutes = 0;
      _autoShutdownDeadlineMs = 0;
      _offAtTemp = 0;
    } else if (!_isOn){
      _isOn = true;
      if (wasOff){ _starts++; _statsDirty = true; }  // a real start, not just noticing a running stove after a reboot
      // If we only noticed the stove once it was already running normally we cannot know how
      // long it has been on: assume the minimum already elapsed instead of blocking shutdown.
      bool ignited = (ns == STOVE_WORKING || ns == STOVE_BRAZIER_CLEAN || ns == STOVE_STANDBY);
      _onStartMillis = ignited ? millis() - SAFETY_MIN_ON_TIME_MS : millis();
    }
  }
  xSemaphoreGive(_stateMutex);
}

bool StoveController::readPower(uint8_t& level){
  uint8_t v;
  if (!_comm || !_comm->readRAM(RAM_ADDR_POWER_FEEDBACK, v)) return false;
  // Only 1..5 is a level. While the stove scrolls a text on its display (e.g. "SET POTENCIA"
  // after a power key) this register holds a character instead.
  if (v < 1 || v > 5) return false;
  _physicalPower = v;
  level = v;
  return true;
}

bool StoveController::waitPowerValid(uint8_t& level, uint32_t timeoutMs){
  uint32_t t0 = millis();
  do {
    if (readPower(level)) return true;
    vTaskDelay(pdMS_TO_TICKS(500));
  } while (millis() - t0 < timeoutMs);
  return false;
}

void StoveController::updateAmbientTemp(){
  uint8_t v;
  if (_comm && _comm->readRAM(RAM_ADDR_AMBIENT_TEMP, v)) _ambientTemp = (float)v / 2.0f;
}

void StoveController::poll(){
  if (!_comm) return;
  if (_powerAdjustInProgress || _shutdownInProgress || _startInProgress) return;

  if (!refreshState()) return;  // keep the last known values while the link is down

  uint8_t p;
  readPower(p);
  updateAmbientTemp();

  // Fan (every poll), thermostat setpoint (every third poll)
  uint8_t v;
  if (_comm->readRAM(RAM_ADDR_FAN_SPEED, v)) _fanRpm = (uint16_t)v * 10;
  if (_pollCount++ % 3 == 0){ uint8_t t; readTargetRaw(t); }
  tickStats();

  // The stove's own display text: refreshed when the state changes and once a minute
  if (_displayForRaw != _rawState || millis() - _lastDisplayMs > 60000UL) refreshDisplay();

  // Announce each alarm once, using the text the stove itself shows
  StoveStatus snap = getStatusSnapshot();
  if (stoveIsAlarm(snap.state)){
    if (_alarmAnnouncedRaw != snap.rawStateValue){
      _alarmAnnouncedRaw = snap.rawStateValue;
      char msg[112];
      String d = displayText();
      if (d.length()) snprintf(msg, sizeof(msg), "ALARMA: %s (código %u)", d.c_str(), (unsigned)snap.rawStateValue);
      else snprintf(msg, sizeof(msg), "ALARMA de la estufa (código %u)", (unsigned)snap.rawStateValue);
      emit("error", msg);
    }
  } else {
    _alarmAnnouncedRaw = 0xFF;
  }
  evaluateAutoShutdown();
}

// ---------------------------------------------------------------------------
// Start / shutdown
// ---------------------------------------------------------------------------

bool StoveController::takeOffAtDue(){
  if (!_offAtTemp || !_isOn) return false;
  StoveStatus s = getStatusSnapshot();
  if (!s.commOk || s.state != STOVE_WORKING || s.ambientTemp < (float)_offAtTemp || !s.canShutdown) return false;
  _offAtTemp = 0;
  return true;
}

bool StoveController::stoveAction(StoveAction a){
  if (!_comm || _shutdownInProgress || _startInProgress) return false;
  if (!refreshState()){ emit("warn", "No se puede leer el estado de la estufa"); return false; }
  StoveRunState st = getStatusSnapshot().state;

  uint8_t value;
  StoveRunState want;
  switch (a){
    case StoveAction::CleanNow:
      if (st == STOVE_OFF || st == STOVE_FINAL_CLEAN){ emit("info", "La estufa ya está apagada o en limpieza final"); return false; }
      value = 6; want = STOVE_FINAL_CLEAN;
      break;
    case StoveAction::Restart:
      if (st != STOVE_FINAL_CLEAN){ emit("warn", "Solo se puede reencender durante la limpieza final"); return false; }
      value = STOVE_STATE_TURN_ON; want = STOVE_STARTING;
      break;
    default:
      return false;
  }

  _shutdownInProgress = true;  // keeps the poll task and power/target changes away
  waitMenuClosed();
  bool ok = false;
  for (int attempt = 0; attempt < 3 && !ok; attempt++){
    _comm->writeRAM(RAM_ADDR_STATE, value);
    for (int w = 0; w < 8 && !ok; w++){
      vTaskDelay(pdMS_TO_TICKS(1000));
      if (refreshState()){
        StoveRunState now = getStatusSnapshot().state;
        // Restarting goes through "starting" and then "loading pellets"
        ok = (now == want) || (a == StoveAction::Restart && (now == STOVE_STARTING || now == STOVE_LOADING_PELLET));
      }
    }
  }
  _shutdownInProgress = false;

  if (!ok){
    emit("warn", "La estufa no ha aceptado la orden");
    return false;
  }
  if (a == StoveAction::Restart){
    _onStartMillis = millis();
    _startRequested = true;
    _startRequestedMs = millis();
    if (_desiredPower){ _pendingPower = _desiredPower; _pendingSince = millis(); }
    emit("info", "Reencendiendo durante la limpieza final");
  } else {
    disableAutoShutdown();
    _offAtTemp = 0;
    emit("info", "Limpieza final iniciada");
  }
  return true;
}

bool StoveController::startStove(){
  if (!_comm) return false;
  _startInProgress = true;
  waitMenuClosed();  // a start issued while a SET menu is still open could be interpreted inside it
  bool ok = false;

  if (refreshState()){
    StoveRunState st = getStatusSnapshot().state;
    if (st == STOVE_FINAL_CLEAN){
      emit("warn", "La estufa está terminando de apagarse: espera a que acabe para encenderla");
      _startInProgress = false;
      return false;
    }
    if (st != STOVE_OFF){
      _startInProgress = false;
      return true;  // already on (or in alarm): nothing to send
    }
  }

  _startRequested = true;
  _startRequestedMs = millis();

  for (int attempt = 0; attempt < 3 && !ok; attempt++){
    _comm->writeRAM(RAM_ADDR_STATE, STOVE_STATE_TURN_ON);
    logf("Start command sent (attempt %d).", attempt + 1);
    for (int w = 0; w < 6 && !ok; w++){
      vTaskDelay(pdMS_TO_TICKS(1000));
      if (refreshState() && getStatusSnapshot().state != STOVE_OFF) ok = true;
    }
  }
  if (!ok) emit("warn", "La estufa no ha respondido a la orden de encendido");

  if (ok){
    // Power for this start: the one asked with the start, otherwise the remembered one
    uint8_t p = _startPower ? _startPower : _desiredPower;
    if (_startPower) saveDesiredPower(_startPower);
    if (p){ _pendingPower = p; _pendingSince = millis(); }
    if (_startTimerMin) setAutoShutdown(_startTimerMin);
  }
  _startPower = 0;
  _startTimerMin = 0;

  _startInProgress = false;
  return ok;
}

ShutdownResult StoveController::requestShutdown(){
  if (!_comm) return ShutdownResult::NotConfirmed;
  StoveStatus snap = getStatusSnapshot();
  if (!_isOn || snap.state == STOVE_FINAL_CLEAN) return ShutdownResult::AlreadyOff;

  if (!snap.canShutdown){
    logInfo("Shutdown denied (safety).");
    if (snap.msRemainingToAllowShutdown > 0 && scheduleEarliestSafeShutdown(snap.msRemainingToAllowShutdown)){
      logf("Auto-shutdown scheduled in %lu ms (~%u min) for safe shutdown.",
           (unsigned long)snap.msRemainingToAllowShutdown,
           (unsigned)((snap.msRemainingToAllowShutdown + 59999UL) / 60000UL));
    }
    return ShutdownResult::DeniedSafety;
  }

  _shutdownInProgress = true;
  waitMenuClosed();  // the held ON/OFF key must not land inside a SET menu
  // The ON/OFF key must be "held": many consecutive presses, like a long press on the remote
  for (int i = 0; i < REPEAT_TIMES_FOR_POWER_OFF; i++){
    _comm->writeRAM(RAM_ADDR_COMMAND, COMMAND_SHUTDOWN_STEP);
    vTaskDelay(pdMS_TO_TICKS(MS_FOR_POWER_OFF));
  }

  bool ok = false;
  for (int w = 0; w < 8 && !ok; w++){
    vTaskDelay(pdMS_TO_TICKS(1000));
    if (refreshState()){
      StoveRunState st = getStatusSnapshot().state;
      ok = (st == STOVE_FINAL_CLEAN || st == STOVE_OFF);
    }
  }
  _shutdownInProgress = false;

  if (!ok){
    emit("warn", "La orden de apagado no se ha confirmado: comprueba la estufa");
    return ShutdownResult::NotConfirmed;
  }
  disableAutoShutdown();
  return ShutdownResult::Ok;
}

bool StoveController::scheduleEarliestSafeShutdown(uint32_t remainingMs){
  if (!_isOn) return false;
  if (remainingMs == 0) return false;
  uint32_t newDeadline = millis() + remainingMs;

  if (_autoShutdownEnabled && (int32_t)(newDeadline - _autoShutdownDeadlineMs) >= 0) return true;  // wrap-safe

  _autoShutdownEnabled = true;
  _autoShutdownDeadlineMs = newDeadline;
  _autoShutdownMinutes = (remainingMs + 59999UL) / 60000UL;
  return true;
}

// ---------------------------------------------------------------------------
// Power level
// ---------------------------------------------------------------------------

PowerResult StoveController::setPowerLevel(uint8_t level){
  if (level < 1) level = 1;
  if (level > 5) level = 5;
  saveDesiredPower(level);  // remembered for every future start

  StoveRunState st = getStatusSnapshot().state;
  bool recentStart = _startRequested && (millis() - _startRequestedMs) < START_GRACE_MS;

  if (st == STOVE_WORKING || st == STOVE_BRAZIER_CLEAN || st == STOVE_STANDBY){
    return applyTargetPower(level) ? PowerResult::Ok : PowerResult::Failed;
  }
  if (st == STOVE_STARTING || st == STOVE_LOADING_PELLET || st == STOVE_FIRE_PRESENT ||
      (st == STOVE_OFF && recentStart)){
    _pendingPower = level;
    _pendingSince = millis();
    logf("Potencia %u aplazada hasta que la estufa esté funcionando.", level);
    return PowerResult::Deferred;
  }
  if (st == STOVE_OFF){
    // Try right away: the level is read back, so we know whether the stove accepted the keys
    // while off. If not, it is simply applied at the next start.
    if (applyTargetPower(level, 1, true)) return PowerResult::Ok;
    return PowerResult::Deferred;
  }
  return PowerResult::Deferred;  // alarm / final cleaning: remembered for the next start
}

uint8_t StoveController::takePendingPower(){
  if (!_pendingPower) return 0;
  StoveRunState st = getStatusSnapshot().state;
  bool recentStart = _startRequested && (millis() - _startRequestedMs) < START_GRACE_MS;

  bool dead = (millis() - _pendingSince) > POWER_PENDING_MAX_MS ||
              (st == STOVE_OFF && !recentStart) || st == STOVE_FINAL_CLEAN || stoveIsAlarm(st);
  if (dead){
    _pendingPower = 0;
    return 0;
  }
  if (st == STOVE_WORKING){
    uint8_t p = _pendingPower;
    _pendingPower = 0;
    return p;
  }
  return 0;
}

uint8_t StoveController::getPowerLevel() const{ return _physicalPower; }

StoveController::DebugInfo StoveController::debugInfo() const{
  DebugInfo d;
  d.awakeWindowMs = _awakeWindowMs;
  d.keysInverted = _powerKeysInverted;
  d.pendingPower = _pendingPower;
  d.startRequested = _startRequested;
  d.commFails = _commFails;
  d.shutdownInProgress = _shutdownInProgress;
  d.startInProgress = _startInProgress;
  d.powerAdjustInProgress = _powerAdjustInProgress;
  d.msSinceStateChange = _haveState ? millis() - _lastStateChangeMillis : 0;
  return d;
}
bool StoveController::isPowerAdjustInProgress() const{ return _powerAdjustInProgress; }

bool StoveController::applyTargetPower(uint8_t target, int maxRounds, bool quiet){
  if (!_comm || _shutdownInProgress) return false;
  _powerAdjustInProgress = true;
  waitMenuClosed();  // e.g. the thermostat menu opened by a target change just before

  uint8_t cur;
  bool ok = waitPowerValid(cur, POWER_VALID_TIMEOUT_MS);  // a previous key press may still have the menu text on screen
  if (!ok && !quiet) emit("warn", "No se pudo leer la potencia actual de la estufa");

  // How this stove's power keys work (measured on the real stove, also with it off):
  //  * the first press only opens the "SET POTENCIA" menu, the level does not change;
  //  * every further press inside the menu changes the level by one (0x50 up, 0x54 down);
  //  * until the text has finished scrolling (~9 s after the last press) RAM 0xB9 holds a
  //    character, not a level, so a level is only believed when it reads 1..5 again;
  // therefore: presses = |difference| + 1, then wait for a valid level and verify.
  for (int round = 0; ok && round < maxRounds && cur != target; round++){
    int delta = (int)target - (int)cur;
    uint8_t key = delta > 0 ? COMMAND_POWER_UP : COMMAND_POWER_DOWN;
    int presses = abs(delta) + 1;

    logf("Potencia %u -> %u (ronda %d, %d pulsaciones: 1 para abrir el menu)", cur, target, round + 1, presses);
    for (int i = 0; i < presses; i++){
      _comm->writeRAM(RAM_ADDR_COMMAND, key);
      _lastPowerKeyMs = millis();
      _powerKeyUsed = true;
      vTaskDelay(pdMS_TO_TICKS(POWER_PRESS_GAP_MS));
    }
    vTaskDelay(pdMS_TO_TICKS(2000));

    uint8_t after;
    if (!waitPowerValid(after, POWER_VALID_TIMEOUT_MS)){
      if (!quiet) emit("warn", "No se pudo verificar el cambio de potencia");
      ok = false;
      break;
    }
    logf("Potencia: leido %u", after);
    cur = after;
  }

  _powerAdjustInProgress = false;
  if (ok && cur != target){
    if (!quiet){
      char msg[80];
      snprintf(msg, sizeof(msg), "No se pudo ajustar la potencia a %u (queda en %u)", target, cur);
      emit("warn", msg);
    }
    return false;
  }
  return ok;
}
// ---------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------

StoveStatus StoveController::getStatusSnapshot(){
  StoveStatus s;
  xSemaphoreTake(_stateMutex, portMAX_DELAY);
  s.state=_currentState;
  s.rawStateValue=_rawState;
  s.powerLevel=_physicalPower;
  s.ambientTemp=_ambientTemp;
  s.msSinceOn=_isOn ? (millis()-_onStartMillis) : 0;
  s.msRemainingToAllowShutdown=0;
  s.canShutdown=false;
  s.commOk=_commOk;
  xSemaphoreGive(_stateMutex);
  internalUpdateShutdown(s);
  return s;
}

void StoveController::internalUpdateShutdown(StoveStatus& s){
  if (!_isOn || s.state == STOVE_FINAL_CLEAN){
    s.canShutdown=false;
    s.msRemainingToAllowShutdown=0;
    return;
  }
  if (stoveIsAlarm(s.state) || !ENFORCE_MIN_ON_TIME){
    s.canShutdown=true;
    return;
  }
  if (s.msSinceOn>=SAFETY_MIN_ON_TIME_MS){
    s.canShutdown=true;
  } else {
    s.canShutdown=false;
    s.msRemainingToAllowShutdown=SAFETY_MIN_ON_TIME_MS - s.msSinceOn;
  }
}

bool StoveController::isOn() const{ return _isOn; }

// ---------------------------------------------------------------------------
// Auto-shutdown
// ---------------------------------------------------------------------------

uint32_t StoveController::setAutoShutdown(uint32_t minutes){
  if (!_isOn) return 0;
  if (minutes==0) return 0;

  uint32_t now=millis();
  uint32_t elapsedMs=now - _onStartMillis;
  uint32_t safetyRemainingMs = (elapsedMs < SAFETY_MIN_ON_TIME_MS) ? (SAFETY_MIN_ON_TIME_MS - elapsedMs) : 0;

  uint32_t requestedMs = minutes*60000UL;

  if (requestedMs < safetyRemainingMs){
    requestedMs = safetyRemainingMs;
    minutes = (requestedMs + 59999UL)/60000UL;
    logf("Auto-shutdown adjusted to remaining safety minimum (%u ms ~ %u min).",
         (unsigned)safetyRemainingMs, (unsigned)minutes);
  }

  if (minutes > AUTO_SHUTDOWN_MAX_MIN){
    minutes = AUTO_SHUTDOWN_MAX_MIN;
    requestedMs = minutes*60000UL;
    logf("Auto-shutdown reduced to maximum %u min.", (unsigned)minutes);
  }

  _autoShutdownEnabled=true;
  _autoShutdownMinutes=minutes;
  _autoShutdownDeadlineMs=now + requestedMs;
  logf("Auto-shutdown scheduled in %u min (deadline %lu).",
       (unsigned)minutes,(unsigned long)_autoShutdownDeadlineMs);
  return minutes;
}

void StoveController::disableAutoShutdown(){
  _autoShutdownEnabled=false;
  _autoShutdownMinutes=0;
  _autoShutdownDeadlineMs=0;
  logInfo("Auto-shutdown cancelled.");
}

bool StoveController::isAutoShutdownEnabled() const{
  return _autoShutdownEnabled;
}

uint32_t StoveController::getAutoShutdownRemainingMs() const{
  if (!_autoShutdownEnabled) return 0;
  int32_t left = (int32_t)(_autoShutdownDeadlineMs - millis());
  return left > 0 ? (uint32_t)left : 0;
}

void StoveController::evaluateAutoShutdown(){
  if (!_autoShutdownEnabled) return;
  if ((int32_t)(millis() - _autoShutdownDeadlineMs) >= 0){
    logInfo("Auto-shutdown triggered (deadline reached).");
    _autoShutdownEnabled = false;
    _autoShutdownDue = true;
  }
}

bool StoveController::takeAutoShutdownDue(){
  if (!_autoShutdownDue) return false;
  _autoShutdownDue = false;
  return true;
}
