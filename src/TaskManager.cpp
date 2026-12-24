/**
 * @file TaskManager.cpp
 * @brief FreeRTOS task management and creation implementation
 */

#include "TaskManager.h"
#include "AppGlobals.h"
#include "Telemetry.h"
#include "Config.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <time.h>
#include <esp_task_wdt.h>

void taskTerminal(void* param) {
    while (true) {
        gTerminal.process();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void taskComm(void* param) {
    Command cmd;
    while (true) {
        if (xQueueReceive(gCommandQueue, &cmd, portMAX_DELAY) == pdTRUE) {
            switch (cmd.type) {
                case Command::START:
                    if (cmd.power || cmd.minutes) gController.setStartOptions(cmd.power, cmd.minutes);
                    if (gController.startStove()) Telemetry::pushEvent("info", "Encendido confirmado");
                    break;
                    
                case Command::SHUTDOWN: {
                    StoveStatus before = gController.getStatusSnapshot();
                    switch (gController.requestShutdown()) {
                        case ShutdownResult::Ok:
                            Telemetry::pushEvent("info", "Apagado en curso");
                            break;
                        case ShutdownResult::AlreadyOff:
                            Telemetry::pushEvent("info", "La estufa ya está apagada o apagándose");
                            break;
                        case ShutdownResult::DeniedSafety:
                            if (gController.isAutoShutdownEnabled()) {
                                char msg[96];
                                snprintf(msg, sizeof(msg),
                                         "Apagado denegado por seguridad: se apagará solo en %u min",
                                         (unsigned)((before.msRemainingToAllowShutdown + 59999UL) / 60000UL));
                                Telemetry::pushEvent("warn", msg);
                            } else {
                                Telemetry::pushEvent("warn", "Apagado denegado por seguridad");
                            }
                            break;
                        case ShutdownResult::NotConfirmed:
                            break;  // the controller already reported it
                    }
                    break;
                }
                
                case Command::SET_POWER:
                    switch (gController.setPowerLevel(cmd.power)) {
                        case PowerResult::Deferred:
                            Telemetry::pushEvent("info", gController.isOn()
                                ? "La potencia se aplicará cuando la estufa esté funcionando"
                                : "Potencia guardada: se aplicará al encender");
                            break;
                        default:
                            break;  // Ok / Failed: failures are reported by the controller
                    }
                    break;
                    
                case Command::SET_TIMER:
                    if (cmd.minutes == 0) {
                        gController.disableAutoShutdown();
                    } else {
                        if (gController.isOn()) {
                            gController.setAutoShutdown(cmd.minutes);
                        } else {
                            Telemetry::pushEvent("warn", "Temporizador ignorado: la estufa está apagada");
                        }
                    }
                    break;
                    
                case Command::SCHED_APPLY:
                    gScheduler.updateEntry(cmd.schedIndex, cmd.schedActive, cmd.schedDay,
                                          cmd.schedHour, cmd.schedMinute, cmd.schedPower, cmd.schedDuration);
                    break;

                case Command::SET_TARGET:
                    gController.setTargetTemp(cmd.targetRaw);
                    break;

                case Command::STOVE_ACT:
                    gController.stoveAction((StoveController::StoveAction)cmd.action);
                    break;

                case Command::SET_OFFAT:
                    if (cmd.targetRaw && !gController.isOn()) {
                        Telemetry::pushEvent("warn", "«Apagar al llegar a X °C» ignorado: la estufa está apagada");
                    } else {
                        gController.setOffAtTemp(cmd.targetRaw);
                        char msg[80];
                        if (cmd.targetRaw) snprintf(msg, sizeof(msg), "Se apagará al llegar a %u °C", cmd.targetRaw);
                        else snprintf(msg, sizeof(msg), "Apagado por temperatura cancelado");
                        Telemetry::pushEvent("info", msg);
                    }
                    break;

                case Command::SCHED_ENABLE:
                    gScheduler.setGlobalEnabled(cmd.schedActive);
                    break;
            }
        }
    }
}

void taskPoll(void* param) {
    esp_task_wdt_add(nullptr);
    while (true) {
        esp_task_wdt_reset();
#ifdef SIMULATION_MODE
        gComm.simulateLoop();
#endif
        gController.poll();

        // Writes to the stove must come from the comm task only, so hand them over via the queue
        if (gController.takeAutoShutdownDue()) {
            Telemetry::pushEvent("info", "Temporizador cumplido: apagando la estufa");
            cmdShutdown();
        }
        uint8_t pending = gController.takePendingPower();
        if (pending) cmdSetPower(pending);
        if (gController.takeOffAtDue()) {
            Telemetry::pushEvent("info", "Temperatura alcanzada: apagando la estufa");
            cmdShutdown();
        }

        vTaskDelay(pdMS_TO_TICKS(gController.isOn() ? POLL_INTERVAL_ON_MS : POLL_INTERVAL_OFF_MS));
    }
}

static void evaluateMinute(time_t when) {
    struct tm info;
    localtime_r(&when, &info);
    uint8_t day = (info.tm_wday == 0) ? 7 : (uint8_t)info.tm_wday;
    gScheduler.evaluate(day, info.tm_hour, info.tm_min, gController.isOn(),
        [](uint8_t targetPower, uint16_t durationMin) {
            if (gController.isOn()) {
                cmdSetPower(targetPower);
                if (durationMin) cmdSetTimer(durationMin);
            } else {
                cmdStart(targetPower, durationMin);
            }
            Telemetry::pushEvent("info", "Programación semanal: encendiendo");
        }
    );
}

void taskScheduler(void* param) {
    uint32_t lastKey = 0;  // wall-clock minute (minutes since epoch) evaluated last
    while (true) {
        time_t now = time(nullptr);
        // Wait for NTP: before that the clock is 1970 and entries would fire at wrong times
        if (now > 1700000000) {
            uint32_t key = (uint32_t)(now / 60);
            if (lastKey == 0) lastKey = key - 1;
            if (key != lastKey) {
                // Evaluate every minute boundary exactly once, including ones a busy loop
                // iteration skipped; after a big clock jump (NTP) only the current minute counts
                uint32_t from = (key - lastKey <= 3) ? lastKey + 1 : key;
                for (uint32_t k = from; k <= key; k++) evaluateMinute((time_t)k * 60);
                lastKey = key;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

static TaskHandle_t sTerminal, sComm, sPoll, sSched;

void fillTaskStackInfo(JsonObject obj) {
    obj["terminal"] = sTerminal ? uxTaskGetStackHighWaterMark(sTerminal) : 0;
    obj["comm"] = sComm ? uxTaskGetStackHighWaterMark(sComm) : 0;
    obj["poll"] = sPoll ? uxTaskGetStackHighWaterMark(sPoll) : 0;
    obj["scheduler"] = sSched ? uxTaskGetStackHighWaterMark(sSched) : 0;
    obj["loop"] = uxTaskGetStackHighWaterMark(nullptr);
}

void createAllTasks() {
    xTaskCreatePinnedToCore(taskTerminal, "TaskTerminal", TASK_STACK_CTRL, nullptr, TASK_PRIO_CTRL, &sTerminal, 1);
    xTaskCreatePinnedToCore(taskComm, "TaskComm", TASK_STACK_COMM, nullptr, TASK_PRIO_COMM, &sComm, 1);
    xTaskCreatePinnedToCore(taskPoll, "TaskPoll", TASK_STACK_POLL, nullptr, TASK_PRIO_POLL, &sPoll, 1);
    xTaskCreatePinnedToCore(taskScheduler, "TaskScheduler", TASK_STACK_SCHED, nullptr, TASK_PRIO_SCHED, &sSched, 1);
}
