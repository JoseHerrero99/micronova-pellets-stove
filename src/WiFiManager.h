/**
 * @file WiFiManager.h
 * @brief WiFi connection and credential management
 */

#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>

class WiFiManager {
public:
    void begin();
    bool connect();
    void saveCredentials(const String& ssid, const String& pass);
    void eraseCredentials();

    /** @brief True when an SSID is configured */
    bool hasCredentials() const { return mSsid.length() > 0; }

    /** @brief Open the setup access point (keeps trying the station link if configured) */
    void startSetupAp();

    /** @brief Close the setup access point */
    void stopSetupAp();

    bool inSetupAp() const { return mApMode; }

    /** @brief SSID of the setup access point */
    String setupApSsid() const;

    /**
     * @brief Housekeeping to call from the main loop
     *
     * While the setup AP is active and credentials exist (e.g. the router was still
     * booting after a power cut) it retries the station connection and closes the AP
     * once connected.
     */
    void maintain();
    
    String getSsid() const { return mSsid; }
    String getPassword() const { return mPassword; }
    
    void setSsid(const String& ssid) { mSsid = ssid; }
    void setPassword(const String& pass) { mPassword = pass; }

private:
    void loadCredentials();
    
    Preferences mPrefs;
    String mSsid;
    String mPassword;
    bool mApMode = false;
    uint32_t mLastRetryMs = 0;
};

extern WiFiManager gWiFiMgr;
