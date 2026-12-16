/**
 * @file Application.h
 * @brief Main application initialization and lifecycle management
 * 
 * This module encapsulates the entire application lifecycle, handling
 * initialization of all subsystems (settings, components, FreeRTOS tasks,
 * WiFi, web server and MQTT) and managing the main execution loop.
 */

#pragma once

#include <Arduino.h>

/**
 * @class Application
 * @brief Main application controller and lifecycle manager
 * 
 * Coordinates the startup sequence and runtime execution of all
 * application subsystems including WiFi, MQTT, the local web UI,
 * stove communication, terminal interface, and FreeRTOS tasks.
 */
class Application {
public:
    /**
     * @brief Initialize all application subsystems
     * 
     * Performs complete system initialization in the correct order:
     * 1. Hardware (Serial) and persistent settings
     * 2. Application components (stove, scheduler, etc.)
     * 3. FreeRTOS tasks (the stove works even if the network is down)
     * 4. WiFi (falls back to a setup access point), NTP, web server, MQTT
     */
    void initialize();
    
    /**
     * @brief Execute main application loop
     * 
     * Services WiFi housekeeping, the web server, OTA and MQTT.
     * Called repeatedly from Arduino loop() function.
     */
    void run();

private:
    /**
     * @brief Initialize hardware interfaces (Serial port) and load settings
     */
    void initializeHardware();
    
    /**
     * @brief Connect to WiFi (or open the setup AP) and configure NTP time
     */
    void initializeNetwork();
    
    /**
     * @brief Initialize application components (comm, controller, scheduler, etc.)
     */
    void initializeComponents();
    
    /**
     * @brief Create and start all FreeRTOS tasks
     */
    void initializeTasks();
};

/** @brief Global application instance */
extern Application gApp;
