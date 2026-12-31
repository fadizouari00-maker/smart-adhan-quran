#include <Arduino.h>
#include <WiFi.h>
#include <time.h>

#include "config_manager.h"
#include "prayer_times.h"
#include "audio_manager.h"
#include "scheduler.h"
#include "web_server.h"
#include "ota_manager.h"
#include "mqtt_bridge.h"
#include "cloud_sync.h"

namespace {

ConfigManager configMgr;
AudioManager audioMgr;
SmartScheduler scheduler;
SmartWebServer webServer;
CloudOTAManager otaMgr;
MqttBridge mqttBridge;
CloudSync cloudSync;

void onMqttDirty() {
    cloudSync.markStateDirty();
}

unsigned long lastStatusLogMs = 0;
unsigned long lastWifiCheckMs = 0;
unsigned long lastNtpRetryMs = 0;
unsigned long maxLoopMs = 0;

// Background FreeRTOS task for Firebase CloudSync (priority 1).
// While lwIP waits ~100-150ms for Firebase RTT, FreeRTOS immediately preempts
// to priority-2 loopTask so MP3 decode & I2S DMA feeding NEVER stall!
void cloudSyncTask(void* /*param*/) {
    for (;;) {
        mqttBridge.loop();
        cloudSync.loop();
        vTaskDelay(pdMS_TO_TICKS(25));
    }
}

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
        WiFi.setSleep(false);  // Ensure Wi-Fi modem sleep stays strictly disabled after association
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
    Serial.printf("Firmware: %s | Audio: %s | LED: GPIO%d\n",
                  CloudOTAManager::version(), AudioManager::audioModeName(), PIN_STATUS_LED);

    configMgr.begin();
    audioMgr.begin(&configMgr);
    scheduler.begin(&configMgr, &audioMgr);

    connectWifi();
    // Always configure SNTP/TZ unconditionally so even if Wi-Fi associates after the 20s boot window,
    // lwIP automatically syncs Tunisia (CET-1) time in the background for autonomous Adhan & Schedules!
    configTzTime("CET-1", "pool.ntp.org", "time.google.com", "time.cloudflare.com");
    if (WiFi.status() == WL_CONNECTED) {
        syncNtpTime();
    }

    webServer.begin(&configMgr, &audioMgr, &scheduler);
    mqttBridge.begin(&configMgr, &audioMgr, &scheduler, onMqttDirty);
    cloudSync.begin(&configMgr, &audioMgr, &scheduler, &otaMgr);
    cloudSync.setMqttEnabled(MqttBridge::isConfigured());

    // Pull latest cloud config (schedules, Adhan URL, city) BEFORE the first scheduler.tick()
    // so boot never latches onto stale LittleFS schedules!
    if (WiFi.status() == WL_CONNECTED) {
        cloudSync.initialSync();
        Serial.println("----------------------------------------------------------");
        Serial.printf("  Web UI (IP)  : http://%s\n", WiFi.localIP().toString().c_str());
        Serial.println("  Web UI (mDNS): http://quran.local");
        Serial.println("  Cloud PWA    : https://smart-adhan-quran.web.app");
        Serial.println("----------------------------------------------------------");
    }
    scheduler.tick();
    cloudSync.markStateDirty();

    // Boost audio loopTask to priority 2 and launch CloudSync in a priority-1 background task
    vTaskPrioritySet(nullptr, 2);
    xTaskCreate(cloudSyncTask, "cloud_sync", 6144, nullptr, 1, nullptr);

    lastStatusLogMs = millis();
}

void loop() {
    const unsigned long tickStartMs = millis();
    const bool wasPlaying = audioMgr.isPlaying();
    const uint32_t preSeekGen = audioMgr.seekGeneration();

    // 1. Service Audio MP3/I2S pipeline first (priority 2, zero CloudSync blocking!)
    audioMgr.loop();

    // 2. Service WebServer & OTA
    webServer.loop();

    // 3. Service Prayer Time / Schedule / Adhan Auto-Pause engine (1 Hz)
    scheduler.tick();
    audioMgr.updateStatusLed(WiFi.status() == WL_CONNECTED, scheduler.adhanPaused);

    // 4. Track worst-case steady-state loop() stall time (exclude intentional stream open / seek transitions)
    const unsigned long tickDur = millis() - tickStartMs;
    const bool steadyPlaying = wasPlaying && audioMgr.isPlaying() && (audioMgr.seekGeneration() == preSeekGen);
    if (steadyPlaying || !audioMgr.isPlaying()) {
        if (tickDur > maxLoopMs) maxLoopMs = tickDur;
    }
    if (steadyPlaying && tickDur > 35) {
        Serial.printf("[Audio] WARN: loop() stall %lums | buf=%d%% | heap=%lu B\n",
                      static_cast<unsigned long>(tickDur),
                      audioMgr.bufferFillPct(),
                      static_cast<unsigned long>(ESP.getFreeHeap()));
    }

    // 5. Wi-Fi & NTP watchdog (check every 15s; retry SNTP every 60s if time still unsynced)
    const unsigned long now = millis();
    if (now - lastWifiCheckMs >= 15000) {
        lastWifiCheckMs = now;
        if (WiFi.status() != WL_CONNECTED) {
            Serial.println("[Wi-Fi] Disconnected — attempting reconnect...");
            WiFi.reconnect();
        } else if (!scheduler.timeSynced && (now - lastNtpRetryMs >= 60000)) {
            lastNtpRetryMs = now;
            Serial.println("[NTP] Time not synced yet — re-triggering Tunisia (CET-1) SNTP sync...");
            configTzTime("CET-1", "pool.ntp.org", "time.google.com", "time.cloudflare.com");
        }
    }

    // 6. Periodic status log every 5s
    if (now - lastStatusLogMs >= 5000) {
        lastStatusLogMs = now;
        struct tm ti;
        char tbuf[16] = "--:--:--";
        if (scheduler.timeSynced && getLocalTime(&ti, 5)) {
            snprintf(tbuf, sizeof(tbuf), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
        }
        Serial.printf("[Sys] time=%s | RSSI=%d dBm | heap=%lu (min %lu) B | play=%s | buf=%d%% | uflow=%lu | maxLoop=%lums | adhanPause=%s\n",
                      tbuf,
                      (WiFi.status() == WL_CONNECTED) ? static_cast<int>(WiFi.RSSI()) : 0,
                      static_cast<unsigned long>(ESP.getFreeHeap()),
                      static_cast<unsigned long>(ESP.getMinFreeHeap()),
                      audioMgr.isPlaying() ? "YES" : "NO",
                      audioMgr.bufferFillPct(),
                      static_cast<unsigned long>(audioMgr.bufferUnderflows()),
                      static_cast<unsigned long>(maxLoopMs),
                      scheduler.adhanPaused ? "ACTIVE" : "OFF");
        maxLoopMs = 0;
    }

    // Yield 1 ms tick so priority-1 cloud_sync and priority-0 IDLE tasks run smoothly
    vTaskDelay(1);
}
