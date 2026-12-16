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
    p.end();
  }
  logInfo("StoveController ready.");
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
  changed = !_haveState || ns != _currentState || raw != _rawState;
  _haveState = true;
  _rawState = raw;
  if (changed){
    _currentState = ns;
    _lastStateChangeMillis = millis();
    if (ns == STOVE_OFF){
      _isOn = false;
      _onStartMillis = 0;
      _autoShutdownEnabled = false;
      _autoShutdownMinutes = 0;
      _autoShutdownDeadlineMs = 0;
    } else if (!_isOn){
      _isOn = true;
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
  if (v < 1) v = 1;
  if (v > 5) v = 5;
  _physicalPower = v;
  level = v;
  return true;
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

bool StoveController::startStove(){
  if (!_comm) return false;
  _startInProgress = true;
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

  if (_autoShutdownEnabled && newDeadline >= _autoShutdownDeadlineMs) return true;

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

  uint8_t cur;
  bool ok = readPower(cur);
  if (!ok && !quiet) emit("warn", "No se pudo leer la potencia actual de la estufa");

  for (int round = 0; ok && round < maxRounds && cur != target; round++){
    int delta = (int)target - (int)cur;
    int dir = delta > 0 ? 1 : -1;
    bool up = (delta > 0) != _powerKeysInverted;
    uint8_t key = up ? COMMAND_POWER_UP : COMMAND_POWER_DOWN;
    // The first key press only wakes the display up, but only if it went to sleep
    uint32_t gap = _powerKeyUsed ? (millis() - _lastPowerKeyMs) : 0xFFFFFFFFUL;
    bool wake = gap > _awakeWindowMs;
    int presses = abs(delta) + (wake ? 1 : 0);

    logf("Potencia %u -> %u (ronda %d, %d pulsaciones%s)", cur, target, round + 1, presses, wake ? ", con despertar" : "");
    for (int i = 0; i < presses; i++){
      _comm->writeRAM(RAM_ADDR_COMMAND, key);
      _lastPowerKeyMs = millis();
      _powerKeyUsed = true;
      vTaskDelay(pdMS_TO_TICKS(POWER_PRESS_GAP_MS));
    }
    vTaskDelay(pdMS_TO_TICKS(POWER_SETTLE_MS));

    uint8_t after;
    if (!readPower(after)){
      if (!quiet) emit("warn", "No se pudo verificar el cambio de potencia");
      ok = false;
      break;
    }
    int moved = ((int)after - (int)cur) * dir;  // levels gained in the intended direction
    // What the keys do while the stove is off may differ, so only learn from a running stove
    if (!quiet){
      // The level moved the wrong way: this stove has the keys the other way round
      if (moved < 0){
        _powerKeysInverted = !_powerKeysInverted;
        emit("warn", "Las teclas de potencia responden al revés: corrigiendo");
      }
      // Learn the display wake window from how many presses were really effective.
      // Skip when the stove is at a limit, where presses are legitimately ignored.
      int expected = (int)cur + dir * (presses - (wake ? 1 : 0));
      if (moved >= 0 && after != 1 && after != 5 && expected >= 1 && expected <= 5){
        int lost = presses - moved;
        if (wake && lost == 0) _awakeWindowMs = min<uint32_t>(15000, max<uint32_t>(_awakeWindowMs, gap + 1500));
        else if (!wake && lost == 1) _awakeWindowMs = max<uint32_t>(500, min<uint32_t>(_awakeWindowMs, gap > 1000 ? gap - 500 : 500));
      }
    }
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
    logf("Auto-shutdown adjusted to remaining safety minimum (%u ms ≈ %u min).",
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
