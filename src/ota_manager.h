#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <HTTPUpdate.h>
#include <Update.h>

#if defined(AUDIO_MODE_I2S)
#define FIRMWARE_VERSION "3.5.1-i2s"
#else
#define FIRMWARE_VERSION "3.5.1-nodac"
#endif

// ============================================================================
// CloudOTAManager — Heap-safe HTTPS / HTTP Remote OTA via Render Relay
// ============================================================================
class CloudOTAManager {
public:
    static constexpr const char* version() {
        return FIRMWARE_VERSION;
    }

    // Executes blocking firmware download & flash verification.
    // Caller MUST stop active audio and close idle CloudSync TLS sockets first
    // so ESP32-C3 (NO PSRAM) has ~180 KB+ free heap for the OTA TLS session.
    bool performUpdate(const String& url, String& outError) {
        outError = "";
        if (WiFi.status() != WL_CONNECTED) {
            outError = "wifi_disconnected";
            return false;
        }
        if (!url.startsWith("https://") && !url.startsWith("http://")) {
            outError = "invalid_url";
            return false;
        }

        Serial.printf("[CloudOTA] Starting download (%lu B free heap): %s\n",
                      static_cast<unsigned long>(ESP.getFreeHeap()),
                      url.c_str());

        HTTPUpdate updater(20000);
        updater.rebootOnUpdate(false);  // Let CloudSync push "flashed_rebooting" before ESP.restart()
        updater.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

        updater.onStart([]() {
            Serial.println("[CloudOTA] Flash erase/write started...");
        });
        updater.onProgress([](int cur, int total) {
            static int lastPct = -1;
            const int pct = (total > 0) ? ((cur * 100) / total) : 0;
            if (pct != lastPct && (pct % 20 == 0 || pct == 100)) {
                lastPct = pct;
                Serial.printf("[CloudOTA] Progress: %d%% (%d / %d B)\n", pct, cur, total);
            }
        });
        updater.onEnd([]() {
            Serial.println("[CloudOTA] Firmware verified and written to OTA slot!");
        });

        t_httpUpdate_return ret;
        if (url.startsWith("https://")) {
            WiFiClientSecure otaClient;
            otaClient.setInsecure();
            otaClient.setTimeout(20);
            ret = updater.update(otaClient, url);
        } else {
            WiFiClient otaClient;
            otaClient.setTimeout(20);
            ret = updater.update(otaClient, url);
        }

        switch (ret) {
            case HTTP_UPDATE_OK:
                Serial.println("[CloudOTA] HTTP_UPDATE_OK!");
                return true;

            case HTTP_UPDATE_NO_UPDATES:
                outError = "no_updates";
                Serial.println("[CloudOTA] No updates.");
                return false;

            case HTTP_UPDATE_FAILED:
            default: {
                const int errCode = updater.getLastError();
                String errStr = updater.getLastErrorString();
                errStr.trim();
                outError = String(errCode) + (errStr.length() ? (" " + errStr) : "");
                Serial.printf("[CloudOTA] Update failed (%s)\n", outError.c_str());
                return false;
            }
        }
    }
};
