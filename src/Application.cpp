/**
 * @file Application.cpp
 * @brief Main application initialization and lifecycle management implementation
 */

#include "Application.h"
#include "AppGlobals.h"
#include "MqttBridge.h"
#include "Settings.h"
#include "Telemetry.h"
#include "TaskManager.h"
#include "WebUI.h"
#include "WiFiManager.h"
#include "Config.h"
#include "Logging.h"
#include <WiFi.h>
#include <time.h>

Application gApp;

void Application::initialize() {
#ifdef SIMULATION_MODE
    logInfo("Arrancando (SIMULATION MODE)");
#else
    logInfo("Arrancando (REAL MODE)");
#endif

    initializeHardware();
    initializeComponents();
    initializeTasks();
    initializeNetwork();

    Telemetry::pushEvent("info", "Controlador iniciado");
    logInfo("Setup completo.");
}

void Application::initializeHardware() {
    Serial.begin(115200);
    gSettings.begin();
}

void Application::initializeComponents() {
    initGlobals();
    
    gController.setEventSink(Telemetry::pushEvent);
    gComm.begin(HW_RX_PIN_DEFAULT, HW_TX_PIN_DEFAULT, HW_EN_RX_PIN_DEFAULT);
    gController.begin(&gComm);
    gController.poll();
    gScheduler.begin();
}

void Application::initializeTasks() {
    gTerminal.begin(&Serial, &gComm, &gController, &gScheduler);
    createAllTasks();
}

void Application::initializeNetwork() {
    gWiFiMgr.begin();
    bool connected = gWiFiMgr.connect();
    if (!connected) gWiFiMgr.startSetupAp();

    configTzTime(gSettings.get().timezone.c_str(), "pool.ntp.org", "time.nist.gov");

    gWeb.begin();
    gMqtt.begin();
}

void Application::run() {
    gWiFiMgr.maintain();
    gWeb.loop();
    gMqtt.loop();
    delay(5);
}
