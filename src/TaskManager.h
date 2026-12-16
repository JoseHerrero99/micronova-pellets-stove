/**
 * @file TaskManager.h
 * @brief FreeRTOS task management and creation
 */

#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

void createAllTasks();
void taskTerminal(void* param);
void taskComm(void* param);
void taskPoll(void* param);
void taskScheduler(void* param);

/** @brief Add the minimum free stack (bytes) of every task to @p obj, for remote diagnostics */
void fillTaskStackInfo(JsonObject obj);
