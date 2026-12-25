#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <HTTPUpdate.h>
#include <Update.h>

#if defined(AUDIO_MODE_I2S)
#define FIRMWARE_VERSION "3.5.3-i2s"
#else
#define FIRMWARE_VERSION "3.5.3-nodac"
#endif

// ============================================================================
// CloudOTAManager — Heap-safe HTTPS / HTTP Remote OTA with SHA-256 Verification
// ============================================================================
class CloudOTAManager {
public:
    static constexpr const char* version() {
        return FIRMWARE_VERSION;
    }

    static bool isValidSha256Hex(const String& hex) {
        if (hex.length() != 64) return false;
        for (size_t i = 0; i < 64; ++i) {
            const char c = hex[i];
            const bool ok = (c >= '0' && c <= '9') ||
                            (c >= 'a' && c <= 'f') ||
                            (c >= 'A' && c <= 'F');
            if (!ok) return false;
        }
        return true;
    }

    // Executes blocking firmware download, streaming SHA-256 verification & flash activation.
    // Update.setSHA256() (armed via HTTPUpdate::setSHA256sum) hashes every 4 KB sector and
    // aborts inside Update.end() BEFORE esp_ota_set_boot_partition() if /ota.sha256 mismatches.
    // Caller MUST stop active audio and close idle CloudSync TLS sockets first
    // so ESP32-C3 (NO PSRAM) has ~180 KB+ free heap for the OTA TLS session.
    bool performUpdate(const String& url, const String& expectedSha256, String& outError) {
        outError = "";
        if (WiFi.status() != WL_CONNECTED) {
            outError = "wifi_disconnected";
            return false;
        }
        if (!url.startsWith("https://") && !url.startsWith("http://")) {
            outError = "invalid_url";
            return false;
        }

        String cleanSha = expectedSha256;
        cleanSha.trim();
        cleanSha.toLowerCase();
        if (!isValidSha256Hex(cleanSha)) {
            outError = "missing_or_invalid_sha256";
            Serial.println("[CloudOTA] Rejected OTA: /ota.sha256 is missing or not 64 hex chars!");
            return false;
        }

        Serial.printf("[CloudOTA] Starting download (%lu B free heap, expected sha256=%s): %s\n",
                      static_cast<unsigned long>(ESP.getFreeHeap()),
                      cleanSha.c_str(),
                      url.c_str());

        HTTPUpdate updater(20000);
        updater.rebootOnUpdate(false);  // Let CloudSync push "flashed_rebooting" before ESP.restart()
        updater.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        updater.setSHA256sum(cleanSha); // Verified inside Update.end() BEFORE activating new OTA slot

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
            Serial.println("[CloudOTA] Firmware SHA-256 verified and written to OTA slot!");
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
            case HTTP_UPDATE_OK: {
                const String actualSha = Update.sha256String();
                if (actualSha.length() == 64 && !actualSha.equalsIgnoreCase(cleanSha)) {
                    outError = "sha256_mismatch";
                    Serial.printf("[CloudOTA] SHA-256 mismatch (got %s, expected %s)\n",
                                  actualSha.c_str(), cleanSha.c_str());
                    return false;
                }
                Serial.printf("[CloudOTA] HTTP_UPDATE_OK! Verified SHA-256: %s\n", cleanSha.c_str());
                return true;
            }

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
