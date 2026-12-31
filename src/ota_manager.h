#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Update.h>
#include <mbedtls/sha256.h>

#if defined(AUDIO_MODE_I2S)
#define FIRMWARE_VERSION "3.5.5-i2s"
#else
#define FIRMWARE_VERSION "3.5.5-nodac"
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
    // Hashes every byte with mbedtls_sha256 as it streams into flash and calls Update.abort()
    // BEFORE Update.end() (esp_ota_set_boot_partition) if /ota.sha256 mismatches.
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

        HTTPClient http;
        http.useHTTP10(true);
        http.setConnectTimeout(20000);
        http.setTimeout(20000);
        http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        http.setUserAgent("ESP32-http-Update");

        WiFiClient plainClient;
        WiFiClientSecure secureClient;
        bool begun = false;
        if (url.startsWith("https://")) {
            secureClient.setInsecure();
            secureClient.setTimeout(20);
            begun = http.begin(secureClient, url);
        } else {
            plainClient.setTimeout(20);
            begun = http.begin(plainClient, url);
        }
        if (!begun) {
            outError = "http_begin_failed";
            Serial.println("[CloudOTA] HTTPClient.begin() failed.");
            return false;
        }
        http.addHeader("Cache-Control", "no-cache");

        const int code = http.GET();
        if (code != HTTP_CODE_OK) {
            outError = String(code) + " " + HTTPClient::errorToString(code);
            Serial.printf("[CloudOTA] HTTP GET failed (%s)\n", outError.c_str());
            http.end();
            return false;
        }

        const int totalLen = http.getSize();
        if (totalLen <= 0) {
            outError = "missing_content_length";
            Serial.println("[CloudOTA] Server did not report firmware Content-Length.");
            http.end();
            return false;
        }

        const size_t freeSpace = ESP.getFreeSketchSpace();
        if (freeSpace == 0 || static_cast<size_t>(totalLen) > freeSpace) {
            outError = "insufficient_ota_space";
            Serial.printf("[CloudOTA] Firmware (%d B) does not fit in OTA slot (%lu B).\n",
                          totalLen, static_cast<unsigned long>(freeSpace));
            http.end();
            return false;
        }

        WiFiClient* stream = http.getStreamPtr();
        if (!stream) {
            outError = "null_stream";
            http.end();
            return false;
        }

        // Wait for the first byte and verify ESP32 firmware magic header (0xE9) before erasing flash
        uint8_t buf[512];
        unsigned long lastDataMs = millis();
        while (stream->available() == 0 && http.connected() && (millis() - lastDataMs < 20000UL)) {
            delay(1);
        }
        const int firstRead = stream->read(buf, min(sizeof(buf), static_cast<size_t>(totalLen)));
        if (firstRead <= 0) {
            outError = "stream_empty";
            Serial.println("[CloudOTA] Empty firmware stream.");
            http.end();
            return false;
        }
        if (buf[0] != 0xE9) {
            outError = "invalid_magic_byte";
            Serial.printf("[CloudOTA] Invalid firmware magic byte: 0x%02X (expected 0xE9)\n", buf[0]);
            http.end();
            return false;
        }

        if (!Update.begin(static_cast<size_t>(totalLen), U_FLASH)) {
            outError = String(Update.getError()) + " " + Update.errorString();
            Serial.printf("[CloudOTA] Update.begin failed (%s)\n", outError.c_str());
            http.end();
            return false;
        }
        Serial.println("[CloudOTA] Flash erase/write started...");

        mbedtls_sha256_context shaCtx;
        mbedtls_sha256_init(&shaCtx);
        if (mbedtls_sha256_starts(&shaCtx, 0) != 0) {
            mbedtls_sha256_free(&shaCtx);
            Update.abort();
            http.end();
            outError = "sha256_init_failed";
            return false;
        }

        size_t received = 0;
        int lastPct = -1;
        auto processChunk = [&](uint8_t* data, size_t n) -> bool {
            if (mbedtls_sha256_update(&shaCtx, data, n) != 0) {
                outError = "sha256_update_failed";
                return false;
            }
            if (Update.write(data, n) != n) {
                outError = String(Update.getError()) + " " + Update.errorString();
                Serial.printf("[CloudOTA] Update.write failed (%s)\n", outError.c_str());
                return false;
            }
            received += n;
            const int pct = static_cast<int>((received * 100ULL) / static_cast<size_t>(totalLen));
            if (pct != lastPct && (pct % 20 == 0 || pct == 100)) {
                lastPct = pct;
                Serial.printf("[CloudOTA] Progress: %d%% (%lu / %d B)\n",
                              pct, static_cast<unsigned long>(received), totalLen);
            }
            return true;
        };

        bool streamOk = processChunk(buf, static_cast<size_t>(firstRead));
        lastDataMs = millis();
        while (streamOk && received < static_cast<size_t>(totalLen)) {
            const int avail = stream->available();
            if (avail > 0) {
                const size_t remaining = static_cast<size_t>(totalLen) - received;
                const size_t toRead = min(sizeof(buf), min(remaining, static_cast<size_t>(avail)));
                const int got = stream->read(buf, toRead);
                if (got > 0) {
                    lastDataMs = millis();
                    streamOk = processChunk(buf, static_cast<size_t>(got));
                    continue;
                }
            }
            if (!http.connected() || (millis() - lastDataMs >= 20000UL)) {
                outError = "stream_timeout_or_closed";
                Serial.printf("[CloudOTA] Stream ended early (%lu / %d B)\n",
                              static_cast<unsigned long>(received), totalLen);
                streamOk = false;
                break;
            }
            delay(1);
        }

        if (!streamOk) {
            mbedtls_sha256_free(&shaCtx);
            Update.abort();
            http.end();
            return false;
        }

        uint8_t digest[32] = {0};
        if (mbedtls_sha256_finish(&shaCtx, digest) != 0) {
            mbedtls_sha256_free(&shaCtx);
            Update.abort();
            http.end();
            outError = "sha256_finish_failed";
            return false;
        }
        mbedtls_sha256_free(&shaCtx);

        char actualHex[65];
        static const char kHex[] = "0123456789abcdef";
        for (size_t i = 0; i < 32; ++i) {
            actualHex[2 * i]     = kHex[(digest[i] >> 4) & 0x0F];
            actualHex[2 * i + 1] = kHex[digest[i] & 0x0F];
        }
        actualHex[64] = '\0';

        if (!cleanSha.equalsIgnoreCase(actualHex)) {
            outError = "sha256_mismatch";
            Serial.printf("[CloudOTA] SHA-256 mismatch! Aborting BEFORE slot activation (got %s, expected %s)\n",
                          actualHex, cleanSha.c_str());
            Update.abort();
            http.end();
            return false;
        }

        if (!Update.end()) {
            outError = String(Update.getError()) + " " + Update.errorString();
            Serial.printf("[CloudOTA] Update.end failed (%s)\n", outError.c_str());
            http.end();
            return false;
        }

        http.end();
        Serial.println("[CloudOTA] Firmware SHA-256 verified and written to OTA slot!");
        Serial.printf("[CloudOTA] HTTP_UPDATE_OK! Verified SHA-256: %s\n", actualHex);
        return true;
    }
};
