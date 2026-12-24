/**
 * @file Application.cpp
 * @brief Main application initialization and lifecycle management implementation
 */

#include "Application.h"
#include "AppGlobals.h"
#include "History.h"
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
#include <esp_task_wdt.h>

Application gApp;

// A frozen controller (answers ping but serves neither HTTP nor MQTT) cannot be fixed from the
// network, so the hardware task watchdog reboots it when the loop or MQTT task stops progressing.
static constexpr uint32_t WDT_TIMEOUT_MS = 60000;

static void startWatchdog() {
    esp_task_wdt_config_t cfg = {};
    cfg.timeout_ms = WDT_TIMEOUT_MS;
    cfg.idle_core_mask = 1;
    cfg.trigger_panic = true;
    if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
    enableLoopWDT();
}

// MQTT lives in its own task: a TLS connect attempt can block for seconds and must not
// stall the web server (OTA, monitoring) that runs in the Arduino loop task.
static void taskMqtt(void*) {
    esp_task_wdt_add(nullptr);
    while (true) {
        gMqtt.loop();
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void Application::initialize() {
    initializeHardware();
#ifdef SIMULATION_MODE
    logInfo("Arrancando (SIMULATION MODE)");
#else
    logInfo("Arrancando (REAL MODE)");
#endif

    initializeComponents();
    initializeTasks();
    initializeNetwork();

    const char* why = logResetReason();
    if (!strcmp(why, "TASK-WDT") || !strcmp(why, "INT-WDT") || !strcmp(why, "WDT") || !strcmp(why, "PANIC")) {
        char msg[64];
        snprintf(msg, sizeof(msg), "Controlador reiniciado tras un bloqueo (%s)", why);
        Telemetry::pushEvent("warn", msg);
    } else {
        Telemetry::pushEvent("info", "Controlador iniciado");
    }
    startWatchdog();
    logInfo("Setup completo.");
}

void Application::initializeHardware() {
    Serial.begin(115200);
    logBegin();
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
    WiFi.onEvent([](arduino_event_id_t event, arduino_event_info_t info) {
        if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
            logf("[WiFi] desconectado (motivo %u)", (unsigned)info.wifi_sta_disconnected.reason);
        } else if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
            logf("[WiFi] IP %s", WiFi.localIP().toString().c_str());
        }
    });

    gWiFiMgr.begin();
    bool connected = gWiFiMgr.connect();
    if (!connected) gWiFiMgr.startSetupAp();

    configTzTime(gSettings.get().timezone.c_str(), "pool.ntp.org", "time.nist.gov");

    gWeb.begin();
    gMqtt.begin();
    xTaskCreatePinnedToCore(taskMqtt, "TaskMqtt", 10240, nullptr, 1, nullptr, 0);
}

void Application::run() {
    gWiFiMgr.maintain();
    gWeb.loop();
    History::tick();

    // Supervisor: a stuck MQTT task (seen as no progress for 90 s) is not recoverable in place
    // because of its TLS state, so reboot; never while the stove is busy or a firmware update runs
    static uint32_t lastCheck = 0;
    if (millis() - lastCheck > 5000) {
        lastCheck = millis();
        if (gMqtt.stalledMs() > 90000 && !gController.isBusy() && !gWeb.updating() && millis() > 120000) {
            logf("[MQTT] tarea sin avanzar %lu ms: reinicio", (unsigned long)gMqtt.stalledMs());
            delay(300);
            ESP.restart();
        }

        // Planned maintenance reboot for a device that has been up for weeks: only at night,
        // with the stove off and nothing in progress (also resets heap fragmentation and the
        // 49.7 day millis() wrap)
        if (millis() > 21UL * 86400UL * 1000UL && !gController.isBusy() && !gWeb.updating()) {
            time_t t = time(nullptr);
            struct tm lt;
            localtime_r(&t, &lt);
            StoveStatus s = gController.getStatusSnapshot();
            if (t > 1700000000 && lt.tm_hour == 3 && lt.tm_min >= 20 && lt.tm_min < 30 && s.state == STOVE_OFF && s.commOk) {
                logf("[sys] reinicio de mantenimiento tras %lu dias", (unsigned long)(millis() / 86400000UL));
                delay(300);
                ESP.restart();
            }
        }
        // Heap exhausted by fragmentation: restart when idle rather than fail unpredictably
        if (ESP.getMaxAllocHeap() < 12000 && !gController.isBusy() && !gWeb.updating() && millis() > 120000) {
            logf("[sys] memoria agotada (bloque max %u): reinicio", (unsigned)ESP.getMaxAllocHeap());
            delay(300);
            ESP.restart();
        }
    }
    delay(5);
}
