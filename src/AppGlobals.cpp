/**
 * @file AppGlobals.cpp
 * @brief Global application instances and command queue implementation
 */

#include "AppGlobals.h"
#include "Logging.h"

#ifdef SIMULATION_MODE
SimStoveComm gComm;
#else
StoveComm gComm;
#endif

StoveController gController;
Scheduler gScheduler;
Terminal gTerminal;
QueueHandle_t gCommandQueue = nullptr;

void initGlobals() {
    gCommandQueue = xQueueCreate(COMMAND_QUEUE_LEN, sizeof(Command));
    if (!gCommandQueue) {
        logInfo("[ERROR] Cola comandos no creada");
    }
}

bool sendCommand(const Command& c) {
    if (!gCommandQueue) return false;
    return xQueueSend(gCommandQueue, &c, pdMS_TO_TICKS(100)) == pdTRUE;
}

bool cmdStart(uint8_t power, uint32_t minutes) {
    Command c; c.type = Command::START; c.power = power; c.minutes = minutes;
    return sendCommand(c);
}

bool cmdShutdown() {
    Command c; c.type = Command::SHUTDOWN;
    return sendCommand(c);
}

bool cmdSetPower(uint8_t level) {
    Command c; c.type = Command::SET_POWER; c.power = level;
    return sendCommand(c);
}

bool cmdSetTimer(uint32_t minutes) {
    Command c; c.type = Command::SET_TIMER; c.minutes = minutes;
    return sendCommand(c);
}

bool cmdSchedEnable(bool enabled) {
    Command c; c.type = Command::SCHED_ENABLE; c.schedActive = enabled;
    return sendCommand(c);
}

bool cmdSchedApply(size_t idx, bool active, uint8_t day, uint8_t hour, uint8_t minute, uint8_t power, uint16_t duration) {
    Command c;
    c.type = Command::SCHED_APPLY;
    c.schedIndex = idx;
    c.schedActive = active;
    c.schedDay = day;
    c.schedHour = hour;
    c.schedMinute = minute;
    c.schedPower = power;
    c.schedDuration = duration;
    return sendCommand(c);
}

bool cmdSetTarget(uint8_t degrees) {
    Command c; c.type = Command::SET_TARGET; c.targetRaw = degrees;
    return sendCommand(c);
}

bool cmdStoveAction(uint8_t action) {
    Command c; c.type = Command::STOVE_ACT; c.action = action;
    return sendCommand(c);
}

bool cmdSetOffAt(uint8_t degrees) {
    Command c; c.type = Command::SET_OFFAT; c.targetRaw = degrees;
    return sendCommand(c);
}
