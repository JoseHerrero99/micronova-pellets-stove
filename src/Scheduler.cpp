#include "Scheduler.h"
#include <Preferences.h>

static const char* SCHED_NS = "sched";

void Scheduler::begin(){
  _globalEnabled=true;
  _mutex=xSemaphoreCreateMutex();
  for(size_t i=0;i<MAX_SCHEDULE_ENTRIES;i++){
    _entries[i].active=false;
    _entries[i].day=WD_MON;
    _entries[i].hour=0;
    _entries[i].minute=0;
    _entries[i].targetPower=1;
    _entries[i].duration=0;
  }
  load();
}

void Scheduler::load(){
  Preferences p;
  if (!p.begin(SCHED_NS, true)) return;
  _globalEnabled = p.getBool("en", true);
  ScheduleEntry tmp[MAX_SCHEDULE_ENTRIES];
  if (p.getBytes("entries", tmp, sizeof(tmp)) == sizeof(tmp)){
    for(size_t i=0;i<MAX_SCHEDULE_ENTRIES;i++){
      bool valid = tmp[i].day>=WD_MON && tmp[i].day<=WD_SUN && tmp[i].hour<24 &&
                   tmp[i].minute<60 && tmp[i].targetPower>=1 && tmp[i].targetPower<=5 &&
                   tmp[i].duration<=AUTO_SHUTDOWN_MAX_MIN;
      if (valid) _entries[i]=tmp[i];
    }
  }
  p.end();
}

void Scheduler::save(){
  ScheduleEntry tmp[MAX_SCHEDULE_ENTRIES];
  bool en;
  if (!_mutex || xSemaphoreTake(_mutex, pdMS_TO_TICKS(200))!=pdTRUE) return;
  memcpy(tmp, _entries, sizeof(tmp));
  en=_globalEnabled;
  xSemaphoreGive(_mutex);

  Preferences p;
  if (!p.begin(SCHED_NS, false)) return;
  p.putBool("en", en);
  p.putBytes("entries", tmp, sizeof(tmp));
  p.end();
}

bool Scheduler::updateEntry(int idx,bool active,uint8_t day,uint8_t hour,uint8_t minute,uint8_t power,uint16_t duration){
  if (idx<0 || idx>=(int)MAX_SCHEDULE_ENTRIES) return false;
  if (day<1 || day>7) return false;
  if (hour>23 || minute>59) return false;
  if (power<1) power=1;
  if (power>5) power=5;
  if (duration>AUTO_SHUTDOWN_MAX_MIN) duration=AUTO_SHUTDOWN_MAX_MIN;
  if (!_mutex) return false;
  if (xSemaphoreTake(_mutex, pdMS_TO_TICKS(200))!=pdTRUE) return false;
  _entries[idx].active=active;
  _entries[idx].day=(Weekday)day;
  _entries[idx].hour=hour;
  _entries[idx].minute=minute;
  _entries[idx].targetPower=power;
  _entries[idx].duration=duration;
  xSemaphoreGive(_mutex);
  save();
  return true;
}

ScheduleEntry Scheduler::getEntry(size_t idx){
  if (idx>=MAX_SCHEDULE_ENTRIES) idx=MAX_SCHEDULE_ENTRIES-1;
  ScheduleEntry e=_entries[idx];
  if (!_mutex) return e;
  if (xSemaphoreTake(_mutex, pdMS_TO_TICKS(200))!=pdTRUE) return e;
  e=_entries[idx];
  xSemaphoreGive(_mutex);
  return e;
}

void Scheduler::setGlobalEnabled(bool en){ _globalEnabled=en; save(); }
bool Scheduler::isGlobalEnabled() const{ return _globalEnabled; }

void Scheduler::evaluate(uint8_t day,uint8_t hour,uint8_t minute,bool stoveOn,void(*startAndPower)(uint8_t,uint16_t)){
  if (!_globalEnabled) return;
  if (!_mutex) return;
  if (xSemaphoreTake(_mutex, pdMS_TO_TICKS(200))!=pdTRUE) return;
  for(size_t i=0;i<MAX_SCHEDULE_ENTRIES;i++){
    const ScheduleEntry& e=_entries[i];
    if (!e.active) continue;
    if ((uint8_t)e.day!=day) continue;
    if (e.hour==hour && e.minute==minute){
      startAndPower(e.targetPower, e.duration);
    }
  }
  xSemaphoreGive(_mutex);
}

String Scheduler::buildSummary(){
  String out;
  if (!_mutex) return out;
  if (xSemaphoreTake(_mutex,pdMS_TO_TICKS(200))!=pdTRUE) return out;
  out += String("Global: ") + (_globalEnabled?"ENABLED":"DISABLED") + "\n";
  for(size_t i=0;i<MAX_SCHEDULE_ENTRIES;i++){
    const auto& e=_entries[i];
    out += String("#")+i+" act="+(e.active?"1":"0")+" day="+(uint8_t)e.day+
           " "+(e.hour<10?"0":"")+e.hour+":"+(e.minute<10?"0":"")+e.minute+
           " power="+e.targetPower+" dur="+e.duration+"\n";
  }
  xSemaphoreGive(_mutex);
  return out;
}