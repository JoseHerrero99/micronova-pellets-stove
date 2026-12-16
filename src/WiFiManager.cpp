/**
 * @file WiFiManager.cpp
 * @brief WiFi connection and credential management implementation
 */

#include "WiFiManager.h"
#include "Config.h"
#include "Logging.h"
#include "Settings.h"

WiFiManager gWiFiMgr;

void WiFiManager::begin() {
    loadCredentials();
}

void WiFiManager::loadCredentials() {
    if (!mPrefs.begin("wificfg", false)) return;
    mSsid = mPrefs.getString("ssid", "");
    mPassword = mPrefs.getString("pass", "");
}

void WiFiManager::saveCredentials(const String& ssid, const String& pass) {
    mSsid = ssid;
    mPassword = pass;
    mPrefs.begin("wificfg", false);
    mPrefs.putString("ssid", mSsid);
    mPrefs.putString("pass", mPassword);
    logInfo("[WiFi] Credenciales guardadas en NVS.");
}

void WiFiManager::eraseCredentials() {
    mPrefs.begin("wificfg", false);
    mPrefs.clear();
    logInfo("[WiFi] Credenciales borradas de NVS.");
}

bool WiFiManager::connect() {
    if (!hasCredentials()) {
        logInfo("WiFi sin configurar.");
        return false;
    }
    logf("Conectando WiFi SSID='%s' ...", mSsid.c_str());
    WiFi.persistent(false);
    WiFi.mode(mApMode ? WIFI_AP_STA : WIFI_STA);
    WiFi.setHostname(DEFAULT_HOSTNAME);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);
    WiFi.begin(mSsid.c_str(), mPassword.c_str());
    
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
        delay(500);
        Serial.print(".");
    }
    Serial.println();
    
    if (WiFi.status() == WL_CONNECTED) {
        logf("WiFi OK, IP %s", WiFi.localIP().toString().c_str());
        return true;
    }
    
    logInfo("WiFi FAIL");
    return false;
}

String WiFiManager::setupApSsid() const {
    return String(SETUP_AP_SSID_PREFIX) + gSettings.deviceId();
}

void WiFiManager::startSetupAp() {
    if (mApMode) return;
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(setupApSsid().c_str(), SETUP_AP_PASSWORD);
    mApMode = true;
    mLastRetryMs = millis();
    logf("AP de configuracion '%s' (clave %s) en %s", setupApSsid().c_str(), SETUP_AP_PASSWORD,
         WiFi.softAPIP().toString().c_str());
}

void WiFiManager::stopSetupAp() {
    if (!mApMode) return;
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    mApMode = false;
    logInfo("AP de configuracion cerrado.");
}

void WiFiManager::maintain() {
    if (!mApMode) return;
    if (WiFi.status() == WL_CONNECTED) {
        stopSetupAp();
        return;
    }
    if (!hasCredentials() || WiFi.softAPgetStationNum() > 0) return;
    if (millis() - mLastRetryMs < 30000) return;
    mLastRetryMs = millis();
    logInfo("Reintentando WiFi...");
    WiFi.begin(mSsid.c_str(), mPassword.c_str());
}
