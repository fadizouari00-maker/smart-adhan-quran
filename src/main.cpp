#include <Arduino.h>
#include <WiFi.h>
#include <time.h>

#include "config_manager.h"
#include "prayer_times.h"
#include "audio_manager.h"
#include "scheduler.h"
#include "web_server.h"
#include "cloud_sync.h"

namespace {

ConfigManager configMgr;
AudioManager audioMgr;
SmartScheduler scheduler;
SmartWebServer webServer;
CloudSync cloudSync;

unsigned long lastStatusLogMs = 0;
unsigned long lastWifiCheckMs = 0;

void connectWifi() {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
#if defined(BOARD_SUPERMINI_LED)
    // Proven ESP32-C3 Super Mini RF setting (prevents crystal/rail coupling at high TX power)
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
#endif
    WiFi.setHostname("quran");
    WiFi.begin(configMgr.cfg.wifiSsid.c_str(), configMgr.cfg.wifiPass.c_str());
#if defined(BOARD_SUPERMINI_LED)
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
#endif

    Serial.printf("[Wi-Fi] Connecting to \"%s\"", configMgr.cfg.wifiSsid.c_str());
    const unsigned long startMs = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startMs < 20000)) {
        delay(250);
        Serial.print('.');
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("[Wi-Fi] Connected! IP=%s | RSSI=%d dBm | MAC=%s\n",
                      WiFi.localIP().toString().c_str(),
                      static_cast<int>(WiFi.RSSI()),
                      WiFi.macAddress().c_str());
    } else {
        Serial.printf("[Wi-Fi] Initial connect timed out (status=%d); will keep retrying.\n",
                      static_cast<int>(WiFi.status()));
    }
}

void syncNtpTime() {
    // Tunisia timezone: UTC+1 year-round (CET-1)
    configTzTime("CET-1", "pool.ntp.org", "time.google.com", "time.cloudflare.com");
    Serial.print("[NTP] Syncing Tunisia (CET-1) time");
    struct tm ti;
    for (int i = 0; i < 20; ++i) {
        if (getLocalTime(&ti, 500) && (ti.tm_year + 1900 >= 2024)) {
            Serial.printf("\n[NTP] Synced: %04d-%02d-%02d %02d:%02d:%02d\n",
                          ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday,
                          ti.tm_hour, ti.tm_min, ti.tm_sec);
            return;
        }
        Serial.print('.');
    }
    Serial.println("\n[NTP] Pending background sync...");
}

}  // namespace

void setup() {
    Serial.begin(115200);
#if defined(ARDUINO_USB_CDC_ON_BOOT) && (ARDUINO_USB_CDC_ON_BOOT == 1)
    delay(1500);  // Allow native USB-CDC to enumerate cleanly
#else
    delay(500);   // Allow CH340K UART bridge to settle
#endif

    Serial.println();
    Serial.println("==========================================================");
#if defined(BOARD_WS2812_LED)
    Serial.println("  Smart Adhan & Quran Player — ESP32-C3 DevKitM-1 (RGB)");
#else
    Serial.println("  Smart Adhan & Quran Player — ESP32-C3 Super Mini");
#endif
    Serial.println("==========================================================");
    Serial.printf("Chip: %s (rev %u) @ %lu MHz | Flash: %.2f MB | Free Heap: %lu B\n",
                  ESP.getChipModel(),
                  static_cast<unsigned>(ESP.getChipRevision()),
                  static_cast<unsigned long>(ESP.getCpuFreqMHz()),
                  static_cast<float>(ESP.getFlashChipSize()) / (1024.0f * 1024.0f),
                  static_cast<unsigned long>(ESP.getFreeHeap()));
    Serial.printf("Audio: %s | Relay: GPIO%d | LED: GPIO%d\n",
                  AudioManager::audioModeName(), PIN_RELAY, PIN_STATUS_LED);

    configMgr.begin();
    audioMgr.begin(&configMgr);
    scheduler.begin(&configMgr, &audioMgr);

    connectWifi();
    if (WiFi.status() == WL_CONNECTED) {
        syncNtpTime();
    }

    webServer.begin(&configMgr, &audioMgr, &scheduler);
    cloudSync.begin(&configMgr, &audioMgr, &scheduler);
    scheduler.tick();

    if (WiFi.status() == WL_CONNECTED) {
        cloudSync.initialSync();
        Serial.println("----------------------------------------------------------");
        Serial.printf("  Web UI (IP)  : http://%s\n", WiFi.localIP().toString().c_str());
        Serial.println("  Web UI (mDNS): http://quran.local");
        Serial.println("  Cloud PWA    : https://smart-adhan-quran.web.app");
        Serial.println("----------------------------------------------------------");
    }

    lastStatusLogMs = millis();
}

void loop() {
    // 1. Service Audio MP3/NoDAC pipeline first (lowest latency)
    audioMgr.loop();

    // 2. Service WebServer & OTA
    webServer.loop();

    // 3. Service Prayer Time / Schedule / Adhan Auto-Pause engine (1 Hz)
    scheduler.tick();
    audioMgr.updateStatusLed(WiFi.status() == WL_CONNECTED, scheduler.adhanPaused);

    // 4. Service Firebase RTDB Cloud Sync (heap-guarded Keep-Alive TLS)
    cloudSync.loop();

    // 4. Wi-Fi watchdog (check every 15s)
    const unsigned long now = millis();
    if (now - lastWifiCheckMs >= 15000) {
        lastWifiCheckMs = now;
        if (WiFi.status() != WL_CONNECTED) {
            Serial.println("[Wi-Fi] Disconnected — attempting reconnect...");
            WiFi.reconnect();
        }
    }

    // 5. Periodic status log every 5s
    if (now - lastStatusLogMs >= 5000) {
        lastStatusLogMs = now;
        struct tm ti;
        char tbuf[16] = "--:--:--";
        if (scheduler.timeSynced && getLocalTime(&ti, 5)) {
            snprintf(tbuf, sizeof(tbuf), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
        }
        Serial.printf("[Sys] time=%s | RSSI=%d dBm | heap=%lu (min %lu) B | play=%s | buf=%d%% | relay=%s | adhanPause=%s\n",
                      tbuf,
                      (WiFi.status() == WL_CONNECTED) ? static_cast<int>(WiFi.RSSI()) : 0,
                      static_cast<unsigned long>(ESP.getFreeHeap()),
                      static_cast<unsigned long>(ESP.getMinFreeHeap()),
                      audioMgr.isPlaying() ? "YES" : "NO",
                      audioMgr.bufferFillPct(),
                      audioMgr.isRelayOn() ? "ESP32" : "ADHAN/IDLE",
                      scheduler.adhanPaused ? "ACTIVE" : "OFF");
    }
}
