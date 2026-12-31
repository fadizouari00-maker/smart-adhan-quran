#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <time.h>
#include <esp_system.h>

#include "config_manager.h"
#include "prayer_times.h"
#include "audio_manager.h"
#include "scheduler.h"
#include "ota_manager.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif

#ifndef FIREBASE_WEB_API_KEY
#define FIREBASE_WEB_API_KEY ""
#endif
#ifndef DEVICE_AUTH_EMAIL
#define DEVICE_AUTH_EMAIL ""
#endif
#ifndef DEVICE_AUTH_PASSWORD
#define DEVICE_AUTH_PASSWORD ""
#endif

// ============================================================================
// Low-Heap Firebase Realtime Database CloudSync for ESP32-C3 (NO PSRAM)
// Uses a single Keep-Alive WiFiClientSecure connection with strict heap guard
// so audio playback never starves or runs out of memory.
// ============================================================================
class CloudSync {
public:
    static constexpr const char* RTDB_BASE =
        "https://smart-adhan-quran-default-rtdb.europe-west1.firebasedatabase.app/devices/adhan-clock-1";

    static constexpr unsigned long CONTROL_POLL_IDLE_MS           = 750;   // Instant Keep-Alive poll (~0.75s) when idle
    static constexpr unsigned long CONTROL_POLL_PLAYING_MS        = 800;   // Instant Keep-Alive poll (~0.8s) even while playing!
    static constexpr unsigned long CONTROL_POLL_HTTPS_LOW_HEAP_MS = 900;   // Keep commands <1s on warm Keep-Alive TLS
    static constexpr unsigned long OTA_POLL_IDLE_MS               = 4000;  // Poll /ota.json every 4s when idle
    static constexpr unsigned long OTA_POLL_PLAYING_MS            = 30000; // Poll /ota.json every 30s during playback
    static constexpr unsigned long CONFIG_CHECK_MS                = 15000; // Check /config/updatedAt every 15s (idle)
    static constexpr unsigned long LIBRARY_SYNC_MS                = 45000; // Sync /library.json when idle for autonomous Auto-Next
    static constexpr unsigned long STATE_PUSH_MS                  = 15000; // Push /state heartbeat every 15s (idle)
    static constexpr unsigned long STATE_PUSH_PLAYING_MS          = 25000; // Background heartbeat during active audio
    static constexpr unsigned long STATE_PUSH_HTTPS_LOW_HEAP_MS   = 30000; // Lightweight PATCH heartbeat every 30s during tight HTTPS audio
    static constexpr unsigned long HEARTBEAT_OVERDUE_MS           = 60000; // Guarantee heartbeat priority if >60s elapsed since last sync
    static constexpr uint32_t MIN_HEAP_HTTPS_AUDIO                = 52000; // Allows reopening single warm Keep-Alive TLS once HTTPS audio settles & buf >= 80%
    static constexpr uint32_t MIN_HEAP_NEW_TLS                    = 54000; // Safe floor for mbedTLS handshake (never overlaps audio handshake thanks to 2800ms pre-yield!)
    static constexpr uint32_t MIN_MAX_ALLOC_NEW_TLS               = 45000; // Contiguous block guard prevents 112 B OOM trough during fragmented dual-TLS reconnects
    static constexpr uint32_t MIN_HEAP_REUSE_TLS                  = 18000; // Safe threshold to reuse ALREADY-OPEN Keep-Alive TLS (0 TLS alloc)
    static constexpr unsigned long TLS_RECONNECT_COOLDOWN_MS      = 2500;  // Let audio buffer refill after any Keep-Alive expiry before re-handshaking
    static constexpr unsigned long IDLE_TLS_DEBOUNCE_MS           = 10000; // Wait 10s after stop/pause before reopening Firebase TLS (zero rapid-tap crash!)
    static constexpr unsigned long AUTH_REFRESH_MARGIN_MS         = 600000; // Proactively refresh Firebase ID token 10 min before 60-min expiry (~50 min)
    static constexpr unsigned long AUTH_RETRY_BACKOFF_MS          = 60000;  // Retry failed login every 60s when idle (zero-lockout)
    static constexpr unsigned long AUTH_401_RETRY_MS              = 15000;  // Faster retry on HTTP 401 when rules are locked
    static constexpr unsigned long INITIAL_SYNC_RETRY_MS          = 10000;  // Retry incomplete boot sync every 10s until auth + baselines succeed

    void begin(ConfigManager* cfgMgr, AudioManager* audio, SmartScheduler* sched, CloudOTAManager* ota = nullptr) {
        cfgMgr_ = cfgMgr;
        audio_ = audio;
        sched_ = sched;
        ota_ = ota;

        loadPersistedOtaCmdId();

        client_.setInsecure();
        client_.setTimeout(1);
        client_.setNoDelay(true);
        http_.setReuse(true);
        http_.setConnectTimeout(2500);
        http_.setTimeout(1200);
    }

    void markStateDirty() {
        stateDirty_ = true;
    }

    void setMqttEnabled(bool enabled) {
        mqttEnabled_ = enabled;
    }

    void initialSync() {
        lastInitialSyncAttemptMs_ = millis();
        if (WiFi.status() != WL_CONNECTED) return;
        Serial.println("[Cloud] Performing initial Firebase RTDB sync...");

        // 0. Authenticate ESP32 device with Firebase Auth (Email/Password REST) before RTDB calls.
        //    Do NOT proceed to baseline GETs or mark initialized_ if configured auth fails,
        //    otherwise HTTP 401 would leave lastCmdId_/lastOtaCmdId_ unsnapshotted!
        if (hasDeviceAuthConfig()) {
            if (idToken_.length() <= 20 && !authenticateDevice(/*forcePasswordLogin=*/true)) {
                Serial.println("[Cloud] Initial sync deferred: waiting for Firebase device auth.");
                return;
            }
        } else {
            authLastError_ = "unconfigured";
            Serial.println("[CloudAuth] No DEVICE_AUTH_* credentials compiled; running in open mode.");
        }

        // 1. Snapshot latest control cmdId so reboot doesn't replay an old command
        if (!ctrlBaselineSynced_) {
            String ctrlBody;
            if (!rtdbGet("/control.json", ctrlBody)) {
                Serial.println("[Cloud] Initial sync deferred: /control.json baseline GET failed.");
                return;
            }
            ctrlBody.trim();
            if (ctrlBody.length() > 2 && ctrlBody != "null") {
                JsonDocument doc;
                if (deserializeJson(doc, ctrlBody)) {
                    Serial.println("[Cloud] Initial sync deferred: /control.json parse failed.");
                    return;
                }
                const uint64_t cid = doc["cmdId"] | 0ULL;
                if (cid > lastCmdId_) lastCmdId_ = cid;
            }
            ctrlBaselineSynced_ = true;
        }

        // 1b. Snapshot latest OTA cmdId (and persist to NVS) so reboot/power cycle never re-runs an old OTA
        if (!otaBaselineSynced_) {
            String otaBody;
            if (!rtdbGet("/ota.json", otaBody)) {
                Serial.println("[Cloud] Initial sync deferred: /ota.json baseline GET failed.");
                return;
            }
            otaBody.trim();
            if (otaBody.length() > 2 && otaBody != "null") {
                JsonDocument doc;
                if (deserializeJson(doc, otaBody)) {
                    Serial.println("[Cloud] Initial sync deferred: /ota.json parse failed.");
                    return;
                }
                const uint64_t oid = doc["cmdId"] | 0ULL;
                if (oid > lastOtaCmdId_) {
                    lastOtaCmdId_ = oid;
                    persistOtaCmdId(lastOtaCmdId_);
                    Serial.printf("[CloudOTA] Snapshotted & persisted boot OTA cmdId=%llu\n",
                                  static_cast<unsigned long long>(lastOtaCmdId_));
                }
            }
            otaBaselineSynced_ = true;
        }

        // 2. Sync config (pull if cloud has config, otherwise push local defaults)
        String cfgTs;
        if (rtdbGet("/config/updatedAt.json", cfgTs)) {
            cfgTs.trim();
            if (cfgTs == "null" || cfgTs.length() == 0) {
                pushConfigToCloud();
            } else {
                const uint64_t cloudTs = strtoull(cfgTs.c_str(), nullptr, 10);
                if (cloudTs > 0) {
                    pullConfigFromCloud(cloudTs);
                }
            }
        }

        // 2b. Sync MP3 Library from Firebase for autonomous Auto-Next even with phone locked
        pullLibraryFromCloud();

        // 3. Push initial live state immediately
        pushState();
        lastControlPollMs_ = millis();
        lastOtaPollMs_ = millis();
        lastConfigCheckMs_ = millis();
        lastLibrarySyncMs_ = millis();
        lastStatePushMs_ = millis();
        initialized_ = true;
        Serial.printf("[Cloud] Initial sync complete (lastCmdId=%llu, lastOtaCmdId=%llu)\n",
                      static_cast<unsigned long long>(lastCmdId_),
                      static_cast<unsigned long long>(lastOtaCmdId_));
    }

    void loop() {
        // Priority -1: Pre-yield CloudSync Keep-Alive TLS BEFORE AudioManager opens an HTTPS stream!
        // Prevents dual-TLS heap collapse (was dropping to 196 B on autonomous Adhan / HTTPS schedule starts).
        if (audio_ && audio_->tlsYieldRequested()) {
            if (client_.connected()) {
                Serial.printf("[Cloud] Pre-yielding Keep-Alive TLS for HTTPS audio open (freeHeap=%lu B)\n",
                              static_cast<unsigned long>(ESP.getFreeHeap()));
                http_.end();
                client_.stop();
                tlsReconnectAfterMs_ = millis() + TLS_RECONNECT_COOLDOWN_MS;
            }
            audio_->ackTlsYielded();
            return;
        }

        if (WiFi.status() != WL_CONNECTED) {
            return;
        }
        if (!initialized_) {
            const unsigned long now = millis();
            if (lastInitialSyncAttemptMs_ == 0 || (now - lastInitialSyncAttemptMs_ >= INITIAL_SYNC_RETRY_MS)) {
                if (canUseTls(/*forControl=*/false)) {
                    initialSync();
                } else {
                    lastInitialSyncAttemptMs_ = now;
                }
            }
            return;
        }

        // Detect state changes from local UI / scheduler / audio events
        const bool nowPlaying   = audio_->isPlaying();
        const bool nowBuffering = audio_->isBuffering();
        const bool nowPaused    = audio_->isPaused();
        const unsigned long nowTick = millis();

        if (nowPlaying || nowBuffering || nowPaused) {
            lastAudioActiveMs_ = nowTick;
        }

        // ZERO DUAL-TLS ARCHITECTURE (v3.6.2-i2s):
        // Stay completely off Firebase TLS while playing, buffering, OR paused — AND wait 10s
        // after stop before reopening Firebase TLS so rapid Pause/Resume/Skip NEVER triggers
        // a 45 KB dual-TLS heap crash (Offline -> Online blip)!
        const bool inIdleCooldown = (lastAudioActiveMs_ > 0 && (nowTick - lastAudioActiveMs_ < IDLE_TLS_DEBOUNCE_MS));
        if (mqttEnabled_ && (nowPlaying || nowBuffering || nowPaused || inIdleCooldown)) {
            if (client_.connected()) {
                Serial.printf("[Cloud] Releasing Firebase TLS (audio active/paused/cooldown, freeHeap=%lu B)\n",
                              static_cast<unsigned long>(ESP.getFreeHeap()));
                http_.end();
                client_.stop();
                tlsReconnectAfterMs_ = nowTick + TLS_RECONNECT_COOLDOWN_MS;
            }
            stateDirty_ = true;  // Persist final state to RTDB once truly idle for 10s
            return;
        }

        const bool nowAdhan = sched_->adhanPaused;
        const bool nowAdhanPlaying = audio_->isAdhanPlaying();
        const int  nowVol = cfgMgr_->cfg.volume;
        const int  nowSt = cfgMgr_->cfg.currentStation;
        const bool nowCustom = audio_->isCustomStream();
        const String nowTitle = audio_->currentTitle();
        const int  nowBufPct = audio_->bufferFillPct();
        const uint32_t nowSeekGen = audio_->seekGeneration();
        const bool nowIsLive = audio_->isLive();
        const uint32_t nowDurSec = audio_->durationSec();

        if (nowPlaying != prevPlaying_ || nowBuffering != prevBuffering_ ||
            nowAdhan != prevAdhan_ || nowAdhanPlaying != prevAdhanPlaying_ ||
            nowVol != prevVol_ || nowSt != prevStation_ ||
            nowCustom != prevCustom_ || nowTitle != prevTitle_ ||
            nowSeekGen != prevSeekGen_ ||
            nowIsLive != prevIsLive_ || nowDurSec != prevDurationSec_) {
            prevPlaying_ = nowPlaying;
            prevBuffering_ = nowBuffering;
            prevAdhan_ = nowAdhan;
            prevAdhanPlaying_ = nowAdhanPlaying;
            prevVol_ = nowVol;
            prevStation_ = nowSt;
            prevCustom_ = nowCustom;
            prevTitle_ = nowTitle;
            prevSeekGen_ = nowSeekGen;
            prevIsLive_ = nowIsLive;
            prevDurationSec_ = nowDurSec;
            stateDirty_ = true;
        }

        const unsigned long now = millis();
        const bool httpsAudioTight = isHttpsAudioTight();

        // Priority 0: Maintain Firebase Device Auth ID token (50-min proactive refresh when idle, or urgent 401 recovery)
        if (hasDeviceAuthConfig()) {
            const bool tokenValid = (idToken_.length() > 20);
            const bool tokenDue = tokenValid && ((now - tokenIssuedMs_) >= tokenRefreshAfterMs_);
            const bool retryDue = !tokenValid && ((now - lastAuthAttemptMs_) >= (authUrgent401_ ? AUTH_401_RETRY_MS : AUTH_RETRY_BACKOFF_MS));
            const bool audioIdle = (!nowPlaying && !nowBuffering);
            if ((authUrgent401_ && (now - lastAuthAttemptMs_ >= AUTH_401_RETRY_MS)) ||
                (tokenDue && (audioIdle || (!audio_->isHttpsStream() && nowBufPct >= 85 && ESP.getFreeHeap() >= MIN_HEAP_NEW_TLS))) ||
                (retryDue && audioIdle)) {
                if (!audio_->isOpeningStream()) {
                    const bool ok = authenticateDevice(/*forcePasswordLogin=*/!tokenValid);
                    if (ok) {
                        stateDirty_ = true;
                    }
                    return;
                }
            }
        }

        // If an HTTPS audio stream failed to open due to low heap, release CloudSync TLS socket so the retry succeeds!
        if (nowBuffering && audio_->isHttpsStream() && audio_->lastOpenFailed() && client_.connected()) {
            Serial.printf("[Cloud] Yielding TLS socket to let HTTPS audio reconnect cleanly (freeHeap=%lu B)\n",
                          static_cast<unsigned long>(ESP.getFreeHeap()));
            http_.end();
            client_.stop();
            return;
        }

        // Never block /control.json on bufferFillPct! CloudSync runs in Priority-1 task while audio is Priority-2.
        // Priority 1: Poll /control every ~750-800ms for instant (<1s) Play/Stop/Volume/Seek delivery!
        const unsigned long controlInterval = httpsAudioTight
                                                  ? CONTROL_POLL_HTTPS_LOW_HEAP_MS
                                                  : (nowPlaying ? CONTROL_POLL_PLAYING_MS : CONTROL_POLL_IDLE_MS);
        if (now - lastControlPollMs_ >= controlInterval) {
            lastControlPollMs_ = now;
            if (canUseTls(/*forControl=*/true)) {
                pollControl();
            }
            if (!stateDirty_) {
                return;
            }
        }

        // Refresh Firebase promptly once bufferPct settles after start
        if (nowPlaying && !httpsAudioTight && nowBufPct >= 70 && abs(nowBufPct - lastPushedBufPct_) >= 30 && (now - lastStatePushMs_ >= 4000)) {
            stateDirty_ = true;
        }

        const unsigned long statePushInterval = httpsAudioTight
                                                    ? STATE_PUSH_HTTPS_LOW_HEAP_MS
                                                    : (nowPlaying ? STATE_PUSH_PLAYING_MS : STATE_PUSH_MS);
        const bool heartbeatOverdue = (now - lastStatePushMs_ >= HEARTBEAT_OVERDUE_MS);
        const bool needStateSync = stateDirty_ || (now - lastStatePushMs_ >= statePushInterval);

        // Priority 2: Push state immediately when dirty (e.g. ACK after Play/Stop/Volume/Seek/Duration) or periodic heartbeat
        if (needStateSync) {
            const bool urgent = stateDirty_ || heartbeatOverdue;
            if (canUseTls(urgent)) {
                // During active HTTPS playback, periodic heartbeats use a tiny ~200 B PATCH (zero heap pressure)
                const bool useLightHeartbeat = (!stateDirty_ && nowPlaying && audio_->isHttpsStream());
                const bool ok = useLightHeartbeat ? pushHeartbeat(urgent) : pushState(urgent);
                if (ok) {
                    if (!useLightHeartbeat) stateDirty_ = false;
                    lastStatePushMs_ = now;
                } else {
                    lastStatePushMs_ = now - statePushInterval + 5000;  // Retry in 5s
                }
            }
            return;
        }

        // Priority 3: Poll /ota.json for remote Cloud OTA updates (pause during active HTTPS audio for 3.3.2-grade stability)
        const unsigned long otaInterval = nowPlaying ? OTA_POLL_PLAYING_MS : OTA_POLL_IDLE_MS;
        const bool httpsAudioActive = (nowPlaying || nowBuffering) && audio_->isHttpsStream();
        if (ota_ && !httpsAudioActive && (now - lastOtaPollMs_ >= otaInterval)) {
            lastOtaPollMs_ = now;
            if (canUseTls(/*forControl=*/false)) {
                pollOta();
            }
            return;
        }

        // Priority 4: Check /config/updatedAt every 15s (idle) or 25s (HTTP playback on warm Keep-Alive TLS)
        // Skip during active HTTPS audio to eliminate heap churn (matches proven v3.3.2-i2s stability!)
        const unsigned long cfgInterval = nowPlaying ? 25000UL : CONFIG_CHECK_MS;
        if (!httpsAudioActive && (!nowPlaying || client_.connected()) && (now - lastConfigCheckMs_ >= cfgInterval)) {
            lastConfigCheckMs_ = now;
            if (canUseTls(/*forControl=*/false)) {
                checkConfigUpdate();
            }
            return;
        }

        // Priority 5: Refresh /library.json periodically when idle with ample heap so Auto-Next always knows uploaded MP3s
        if (!nowPlaying && !httpsAudioTight && ESP.getFreeHeap() >= 70000 && (now - lastLibrarySyncMs_ >= LIBRARY_SYNC_MS)) {
            lastLibrarySyncMs_ = now;
            if (canUseTls(/*forControl=*/false)) {
                pullLibraryFromCloud();
            }
        }
    }

    bool pushConfigToCloud() {
        if (!canUseTls()) return false;
        JsonDocument doc;
        cfgMgr_->toJson(doc, /*includeSecrets=*/false);
        const uint64_t ts = static_cast<uint64_t>(time(nullptr)) * 1000ULL + (millis() % 1000UL);
        doc["updatedAt"] = ts;
        lastConfigUpdatedAt_ = ts;

        String payload;
        serializeJson(doc, payload);
        const bool ok = rtdbPut("/config.json", payload);
        if (ok) {
            Serial.printf("[Cloud] Pushed config to Firebase (%u B)\n", static_cast<unsigned>(payload.length()));
        }
        return ok;
    }

    bool pushState(bool urgent = false) {
        if (!canUseTls(urgent)) return false;

        JsonDocument doc;
        doc["online"] = true;
        doc["lastSeen"] = static_cast<long>(time(nullptr));
        doc["rssi"] = WiFi.RSSI();
        doc["isPlaying"] = audio_->isPlaying();
        doc["isPaused"] = audio_->isPaused();
        doc["buffering"] = audio_->isBuffering();
        doc["currentStationIdx"] = cfgMgr_->cfg.currentStation;
        doc["isCustomStream"] = audio_->isCustomStream();
        doc["currentStationName"] = audio_->currentTitle();
        doc["currentStationSubtitle"] = audio_->currentSubtitle();
        doc["isLive"] = audio_->isLive();
        doc["durationSec"] = audio_->durationSec();
        doc["elapsedSec"] = audio_->elapsedSec();
        doc["progressPct"] = audio_->progressPct();

        const int bufPct = audio_->bufferFillPct();
        doc["volume"] = cfgMgr_->cfg.volume;
        doc["volumeBoost"] = cfgMgr_->cfg.volumeBoost;
        doc["freeHeap"] = ESP.getFreeHeap();
        doc["minFreeHeap"] = ESP.getMinFreeHeap();
        doc["maxAllocHeap"] = ESP.getMaxAllocHeap();
        doc["bufferPct"] = bufPct;
        doc["city"] = cfgMgr_->cfg.city;
        doc["ipAddress"] = WiFi.localIP().toString();
        doc["audioMode"] = AudioManager::audioModeName();
        doc["firmwareVersion"] = CloudOTAManager::version();
        doc["resetReason"] = resetReasonName();
        doc["authMode"] = (idToken_.length() > 20) ? "token" : "open";
        doc["authError"] = authLastError_;
        doc["otaStatus"] = otaStatus_;
        doc["adhanPaused"] = sched_->adhanPaused;
        doc["adhanPlaying"] = audio_->isAdhanPlaying();
        doc["adhanPrayer"] = audio_->adhanPrayerName();
        doc["adhanMode"] = cfgMgr_->cfg.adhanMode;
        doc["autoNextMode"] = cfgMgr_->cfg.autoNextMode;
        doc["timeSynced"] = sched_->timeSynced;
        doc["lastAdhanKey"] = sched_->lastPlayedAdhanKey();
        doc["activeScheduleId"] = sched_->activeScheduleId;
        doc["activeScheduleLabel"] = sched_->activeScheduleLabel;
        doc["adhanPausePrayer"] = (sched_->adhanPausePrayerIdx >= 0)
                                      ? DailyPrayerTimes::nameOf(sched_->adhanPausePrayerIdx)
                                      : "";
        doc["adhanPauseRemainSec"] = sched_->adhanPauseRemainSec;

        struct tm ti;
        if (sched_->timeSynced && sched_->todayPrayers.valid && getLocalTime(&ti, 5)) {
            char localBuf[16];
            snprintf(localBuf, sizeof(localBuf), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
            doc["localTime"] = localBuf;
            const int nowSec = ti.tm_hour * 3600 + ti.tm_min * 60 + ti.tm_sec;
            int nextIdx = 0;
            int countdownSec = 0;
            PrayerTimesCalc::getNextPrayer(sched_->todayPrayers, nowSec, nextIdx, countdownSec);
            doc["nextPrayerIdx"] = nextIdx;
            doc["nextPrayer"] = DailyPrayerTimes::nameOf(nextIdx);
            doc["nextPrayerTime"] = DailyPrayerTimes::formatMinutes(sched_->todayPrayers.minutes[nextIdx]);
            doc["countdownSec"] = countdownSec;
        } else {
            doc["nextPrayerIdx"] = 0;
            doc["nextPrayer"] = "Syncing...";
            doc["nextPrayerTime"] = "--:--";
            doc["countdownSec"] = 0;
        }

        JsonArray pArr = doc["prayers"].to<JsonArray>();
        for (int i = 0; i < 5; ++i) {
            JsonObject p = pArr.add<JsonObject>();
            p["name"] = DailyPrayerTimes::nameOf(i);
            p["time"] = sched_->todayPrayers.valid
                            ? DailyPrayerTimes::formatMinutes(sched_->todayPrayers.minutes[i])
                            : "--:--";
        }

        String payload;
        serializeJson(doc, payload);
        const bool ok = rtdbPut("/state.json", payload);
        if (ok) {
            ++statePushCount_;
            lastPushedBufPct_ = bufPct;
            Serial.printf("[Cloud] State synced (#%lu) | fw=%s | ota=%s | heap=%lu B | play=%s | buf=%d%% | dur=%lus | RSSI=%d dBm\n",
                          static_cast<unsigned long>(statePushCount_),
                          CloudOTAManager::version(),
                          otaStatus_.c_str(),
                          static_cast<unsigned long>(ESP.getFreeHeap()),
                          audio_->isPlaying() ? "YES" : "NO",
                          bufPct,
                          static_cast<unsigned long>(audio_->durationSec()),
                          static_cast<int>(WiFi.RSSI()));
        }
        return ok;
    }

    // Ultra-lightweight (~200 B) PATCH heartbeat used during tight HTTPS playback so lastSeen, localTime & timeline never go stale
    bool pushHeartbeat(bool urgent = false) {
        if (!canUseTls(urgent)) return false;

        const int bufPct = audio_->bufferFillPct();
        char localField[36] = "";
        struct tm ti;
        if (sched_ && sched_->timeSynced && getLocalTime(&ti, 5)) {
            snprintf(localField, sizeof(localField), "\"localTime\":\"%02d:%02d:%02d\",", ti.tm_hour, ti.tm_min, ti.tm_sec);
        }

        char payload[480];
        snprintf(payload, sizeof(payload),
                 "{\"online\":true,\"lastSeen\":%ld,%s\"rssi\":%d,\"isPlaying\":%s,\"buffering\":%s,"
                 "\"adhanPlaying\":%s,\"adhanPrayer\":\"%s\",\"bufferPct\":%d,\"isLive\":%s,"
                 "\"durationSec\":%lu,\"elapsedSec\":%lu,\"progressPct\":%d,\"freeHeap\":%lu,\"minFreeHeap\":%lu,\"maxAllocHeap\":%lu,\"authMode\":\"%s\"}",
                 static_cast<long>(time(nullptr)),
                 localField,
                 static_cast<int>(WiFi.RSSI()),
                 audio_->isPlaying() ? "true" : "false",
                 audio_->isBuffering() ? "true" : "false",
                 audio_->isAdhanPlaying() ? "true" : "false",
                 audio_->adhanPrayerName().c_str(),
                 bufPct,
                 audio_->isLive() ? "true" : "false",
                 static_cast<unsigned long>(audio_->durationSec()),
                 static_cast<unsigned long>(audio_->elapsedSec()),
                 audio_->progressPct(),
                 static_cast<unsigned long>(ESP.getFreeHeap()),
                 static_cast<unsigned long>(ESP.getMinFreeHeap()),
                 static_cast<unsigned long>(ESP.getMaxAllocHeap()),
                 (idToken_.length() > 20) ? "token" : "open");

        const bool ok = rtdbPatch("/state.json", payload);
        if (ok) {
            ++statePushCount_;
            lastPushedBufPct_ = bufPct;
            Serial.printf("[Cloud] Heartbeat PATCH (#%lu) | heap=%lu B | buf=%d%% | %lus/%lus | RSSI=%d dBm\n",
                          static_cast<unsigned long>(statePushCount_),
                          static_cast<unsigned long>(ESP.getFreeHeap()),
                          bufPct,
                          static_cast<unsigned long>(audio_->elapsedSec()),
                          static_cast<unsigned long>(audio_->durationSec()),
                          static_cast<int>(WiFi.RSSI()));
        }
        return ok;
    }

    uint32_t statePushCount() const { return statePushCount_; }
    uint32_t heapSkips() const { return heapSkips_; }

private:
    static const char* resetReasonName() {
        switch (esp_reset_reason()) {
            case ESP_RST_POWERON:  return "POWERON";
            case ESP_RST_SW:       return "SW_RESET";
            case ESP_RST_PANIC:    return "PANIC";
            case ESP_RST_INT_WDT:  return "INT_WDT";
            case ESP_RST_TASK_WDT: return "TASK_WDT";
            case ESP_RST_WDT:      return "WDT";
            case ESP_RST_BROWNOUT: return "BROWNOUT";
            case ESP_RST_EXT:      return "EXT_RESET";
            default:               return "OTHER";
        }
    }

    bool isHttpsAudioTight() const {
        if (!audio_) return false;
        const bool httpsAudio = (audio_->isPlaying() || audio_->isBuffering()) && audio_->isHttpsStream();
        return httpsAudio && (ESP.getFreeHeap() < MIN_HEAP_HTTPS_AUDIO);
    }

    bool canUseTls(bool forControl = false) {
        // Avoid colliding with AudioManager's own TLS handshake (prevents dual-handshake heap trough!)
        if (audio_ && audio_->isOpeningStream()) {
            return false;
        }

        const uint32_t freeH = ESP.getFreeHeap();
        const bool httpsAudio = audio_ && (audio_->isPlaying() || audio_->isBuffering()) && audio_->isHttpsStream();

        if (client_.connected()) {
            // Reusing already-open Keep-Alive TLS allocates 0 TLS RAM -> always safe for /control & urgent ACKs!
            if (freeH < MIN_HEAP_REUSE_TLS) {
                ++heapSkips_;
                return false;
            }
            if (!forControl && httpsAudio && freeH < MIN_HEAP_HTTPS_AUDIO && audio_->isPlaying() && audio_->bufferFillPct() < 45) {
                ++heapSkips_;
                return false;
            }
            return true;
        }

        // Never start a fresh TLS handshake during cooldown or when the MP3 ring buffer is low
        if (audio_ && audio_->isPlaying()) {
            if (millis() < tlsReconnectAfterMs_) {
                return false;
            }
            const int minBuf = forControl ? 80 : 85;
            if (audio_->bufferFillPct() < minBuf) {
                ++heapSkips_;
                return false;
            }
        }

        // Only open a fresh secondary TLS session when HTTPS audio has >= MIN_HEAP_HTTPS_AUDIO (52 KB) headroom
        if (httpsAudio && freeH < MIN_HEAP_HTTPS_AUDIO) {
            ++heapSkips_;
            if (millis() - lastHeapWarnMs_ > 15000) {
                lastHeapWarnMs_ = millis();
                Serial.printf("[Cloud] Protecting HTTPS audio: skipping fresh TLS (freeHeap=%lu B < %lu B)\n",
                              static_cast<unsigned long>(freeH),
                              static_cast<unsigned long>(MIN_HEAP_HTTPS_AUDIO));
            }
            return false;
        }

        const uint32_t maxAlloc = ESP.getMaxAllocHeap();
        const uint32_t newTlsFloor = (forControl && httpsAudio) ? MIN_HEAP_HTTPS_AUDIO : MIN_HEAP_NEW_TLS;
        if (freeH < newTlsFloor || maxAlloc < MIN_MAX_ALLOC_NEW_TLS) {
            ++heapSkips_;
            if (millis() - lastHeapWarnMs_ > 15000) {
                lastHeapWarnMs_ = millis();
                Serial.printf("[Cloud] Deferring fresh TLS open (freeHeap=%lu B < %lu B or maxAlloc=%lu B < %lu B)\n",
                              static_cast<unsigned long>(freeH),
                              static_cast<unsigned long>(newTlsFloor),
                              static_cast<unsigned long>(maxAlloc),
                              static_cast<unsigned long>(MIN_MAX_ALLOC_NEW_TLS));
            }
            return false;
        }
        Serial.printf("[Cloud] Opening fresh Keep-Alive TLS session (freeHeap=%lu B, maxAlloc=%lu B)\n",
                      static_cast<unsigned long>(freeH),
                      static_cast<unsigned long>(maxAlloc));
        return true;
    }

    static bool hasDeviceAuthConfig() {
        return (strlen(FIREBASE_WEB_API_KEY) > 10 &&
                strlen(DEVICE_AUTH_EMAIL) > 3 &&
                strlen(DEVICE_AUTH_PASSWORD) >= 6);
    }

    String buildRtdbUrl(const char* suffix, bool silent) const {
        String url;
        url.reserve(strlen(RTDB_BASE) + strlen(suffix) + idToken_.length() + 32);
        url = RTDB_BASE;
        url += suffix;
        bool hasQuery = (strchr(suffix, '?') != nullptr);
        if (silent) {
            url += hasQuery ? "&print=silent" : "?print=silent";
            hasQuery = true;
        }
        if (idToken_.length() > 20) {
            url += hasQuery ? "&auth=" : "?auth=";
            url += idToken_;
        }
        return url;
    }

    void handleAuthHttpError(int code) {
        if (code == HTTP_CODE_UNAUTHORIZED) {
            Serial.println("[CloudAuth] RTDB returned HTTP 401 — invalidating token & scheduling re-auth");
            idToken_ = "";
            authUrgent401_ = true;
            authLastError_ = "rtdb_401";
        }
    }

    // Heap-safe single-TLS Firebase Auth REST login / token refresh (never overlaps with RTDB TLS socket)
    bool authenticateDevice(bool forcePasswordLogin = false) {
        lastAuthAttemptMs_ = millis();
        if (!hasDeviceAuthConfig() || WiFi.status() != WL_CONNECTED) {
            return false;
        }

        // Release existing RTDB Keep-Alive TLS first so we NEVER hold two Google TLS sessions simultaneously!
        http_.end();
        client_.stop();
        vTaskDelay(pdMS_TO_TICKS(20));

        const uint32_t freeH = ESP.getFreeHeap();
        if (freeH < MIN_HEAP_NEW_TLS) {
            authLastError_ = "low_heap_defer";
            Serial.printf("[CloudAuth] Deferring auth TLS (freeHeap=%lu B < %lu B)\n",
                          static_cast<unsigned long>(freeH),
                          static_cast<unsigned long>(MIN_HEAP_NEW_TLS));
            return false;
        }

        const bool useRefresh = (!forcePasswordLogin && refreshToken_.length() > 20);
        WiFiClientSecure authClient;
        authClient.setInsecure();
        authClient.setTimeout(4);
        authClient.setNoDelay(true);

        HTTPClient authHttp;
        authHttp.setReuse(false);
        authHttp.setConnectTimeout(4000);
        authHttp.setTimeout(5000);

        String url;
        String reqBody;
        if (useRefresh) {
            url = String("https://securetoken.googleapis.com/v1/token?key=") + FIREBASE_WEB_API_KEY;
            reqBody = String("grant_type=refresh_token&refresh_token=") + refreshToken_;
        } else {
            url = String("https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?key=") + FIREBASE_WEB_API_KEY;
            JsonDocument reqDoc;
            reqDoc["email"] = DEVICE_AUTH_EMAIL;
            reqDoc["password"] = DEVICE_AUTH_PASSWORD;
            reqDoc["returnSecureToken"] = true;
            serializeJson(reqDoc, reqBody);
        }

        Serial.printf("[CloudAuth] %s (freeHeap=%lu B)...\n",
                      useRefresh ? "Refreshing Firebase ID token" : "Signing in ESP32 device",
                      static_cast<unsigned long>(freeH));

        if (!authHttp.begin(authClient, url)) {
            authLastError_ = "begin_failed";
            return false;
        }
        authHttp.addHeader("Content-Type", useRefresh ? "application/x-www-form-urlencoded" : "application/json");
        const int code = authHttp.POST(reqBody);
        String respBody = authHttp.getString();
        authHttp.end();
        authClient.stop();

        // Filter only the tiny fields we need so ArduinoJson uses <1.5 KB RAM
        JsonDocument filter;
        filter["idToken"] = true;
        filter["refreshToken"] = true;
        filter["expiresIn"] = true;
        filter["id_token"] = true;
        filter["refresh_token"] = true;
        filter["expires_in"] = true;
        filter["error"]["message"] = true;

        JsonDocument respDoc;
        const DeserializationError derr = deserializeJson(respDoc, respBody, DeserializationOption::Filter(filter));

        if (code == HTTP_CODE_OK && !derr) {
            const char* tok = useRefresh ? (respDoc["id_token"] | "") : (respDoc["idToken"] | "");
            const char* rtok = useRefresh ? (respDoc["refresh_token"] | "") : (respDoc["refreshToken"] | "");
            const char* expStr = useRefresh ? (respDoc["expires_in"] | "3600") : (respDoc["expiresIn"] | "3600");
            if (tok && strlen(tok) > 20) {
                idToken_ = tok;
                if (rtok && strlen(rtok) > 20) {
                    refreshToken_ = rtok;
                }
                const unsigned long expSec = max(900UL, strtoul(expStr, nullptr, 10));
                const unsigned long expMs = expSec * 1000UL;
                tokenRefreshAfterMs_ = (expMs > AUTH_REFRESH_MARGIN_MS) ? (expMs - AUTH_REFRESH_MARGIN_MS) : (expMs / 2);
                tokenIssuedMs_ = millis();
                authUrgent401_ = false;
                authLastError_ = "";
                Serial.printf("[CloudAuth] Authenticated OK (expires=%lus, refreshIn=%lus, freeHeap=%lu B)\n",
                              expSec,
                              tokenRefreshAfterMs_ / 1000UL,
                              static_cast<unsigned long>(ESP.getFreeHeap()));
                return true;
            }
        }

        // If refresh token failed, immediately fall back once to password login
        if (useRefresh) {
            Serial.printf("[CloudAuth] Token refresh failed (HTTP %d), falling back to password sign-in...\n", code);
            refreshToken_ = "";
            return authenticateDevice(/*forcePasswordLogin=*/true);
        }

        const char* errMsg = (!derr && respDoc["error"]["message"].is<const char*>())
                                 ? respDoc["error"]["message"].as<const char*>()
                                 : "";
        if (errMsg && strlen(errMsg) > 0) {
            authLastError_ = String(errMsg).substring(0, 40);
        } else {
            authLastError_ = String("http_") + String(code);
        }
        Serial.printf("[CloudAuth] Auth failed (HTTP %d, err=%s) — keeping open fallback\n",
                      code, authLastError_.c_str());
        return false;
    }

    bool rtdbGet(const char* suffix, String& outBody) {
        if (!client_.connected() && (ESP.getFreeHeap() < MIN_HEAP_NEW_TLS || ESP.getMaxAllocHeap() < MIN_MAX_ALLOC_NEW_TLS)) {
            return false;
        }
        String url = buildRtdbUrl(suffix, /*silent=*/false);
        if (!http_.begin(client_, url)) {
            return false;
        }
        const int code = http_.GET();
        if (code == HTTP_CODE_OK) {
            outBody = http_.getString();
            http_.end();  // Resets HTTPClient headers/state while keeping Keep-Alive TLS socket open
            return true;
        }
        Serial.printf("[Cloud] GET %s -> HTTP %d\n", suffix, code);
        handleAuthHttpError(code);
        http_.end();
        client_.stop();
        tlsReconnectAfterMs_ = millis() + TLS_RECONNECT_COOLDOWN_MS;
        return false;
    }

    bool rtdbPut(const char* suffix, const String& payload) {
        if (!client_.connected() && (ESP.getFreeHeap() < MIN_HEAP_NEW_TLS || ESP.getMaxAllocHeap() < MIN_MAX_ALLOC_NEW_TLS)) {
            return false;
        }
        String url = buildRtdbUrl(suffix, /*silent=*/true);
        if (!http_.begin(client_, url)) {
            return false;
        }
        http_.addHeader("Content-Type", "application/json");
        const int code = http_.PUT(payload);
        if (code == HTTP_CODE_OK || code == HTTP_CODE_NO_CONTENT) {
            if (code == HTTP_CODE_OK) {
                http_.getString();
            }
            http_.end();  // Keeps Keep-Alive TLS socket open and clears headers cleanly
            return true;
        }
        Serial.printf("[Cloud] PUT %s -> HTTP %d\n", suffix, code);
        handleAuthHttpError(code);
        http_.end();
        client_.stop();
        tlsReconnectAfterMs_ = millis() + TLS_RECONNECT_COOLDOWN_MS;
        return false;
    }

    bool rtdbPatch(const char* suffix, const char* payload) {
        if (!client_.connected() && (ESP.getFreeHeap() < MIN_HEAP_NEW_TLS || ESP.getMaxAllocHeap() < MIN_MAX_ALLOC_NEW_TLS)) {
            return false;
        }
        String url = buildRtdbUrl(suffix, /*silent=*/true);
        if (!http_.begin(client_, url)) {
            return false;
        }
        http_.addHeader("Content-Type", "application/json");
        const int code = http_.PATCH(String(payload));
        if (code == HTTP_CODE_OK || code == HTTP_CODE_NO_CONTENT) {
            if (code == HTTP_CODE_OK) {
                http_.getString();
            }
            http_.end();  // Keeps Keep-Alive TLS socket open and clears headers cleanly
            return true;
        }
        Serial.printf("[Cloud] PATCH %s -> HTTP %d\n", suffix, code);
        handleAuthHttpError(code);
        http_.end();
        client_.stop();
        tlsReconnectAfterMs_ = millis() + TLS_RECONNECT_COOLDOWN_MS;
        return false;
    }

    void pollControl() {
        if (!ctrlBaselineSynced_) return;
        String body;
        if (!rtdbGet("/control.json", body) || body.length() <= 2 || body == "null") {
            return;
        }
        JsonDocument doc;
        if (deserializeJson(doc, body)) return;

        const uint64_t cmdId = doc["cmdId"] | 0ULL;
        if (cmdId == 0 || cmdId == lastCmdId_) return;
        lastCmdId_ = cmdId;

        const String action         = doc["action"] | "";
        const int stIdx             = doc["stationIdx"] | -1;
        const int vol               = doc["volume"] | -1;
        const String customUrl      = doc["customUrl"] | "";
        const String customTitle    = doc["customTitle"] | "";
        const String customSubtitle = doc["customSubtitle"] | "Direct Stream";
        const int durationSec       = doc["durationSec"] | 0;
        const int seekSec           = doc["seekSec"] | -1;
        const int seekPct           = doc["seekPct"] | -1;

        Serial.printf("[Cloud] Command received: action=%s stationIdx=%d vol=%d custom=%s dur=%d seek=%d/%d%% cmdId=%llu\n",
                      action.c_str(), stIdx, vol,
                      customUrl.length() ? "YES" : "NO",
                      durationSec, seekSec, seekPct,
                      static_cast<unsigned long long>(cmdId));

        if (action == "play" || action == "playCustom") {
            if (!sched_->adhanPaused) {
                sched_->notifyManualPlay();
                if (customUrl.startsWith("http://") || customUrl.startsWith("https://")) {
                    audio_->requestPlayCustom(customUrl, customTitle, customSubtitle, durationSec);
                } else {
                    audio_->requestPlay(stIdx);
                    if (stIdx >= 0) cfgMgr_->save();
                }
            } else {
                Serial.println("[Cloud] Ignored remote play (Adhan Auto-Pause active)");
            }
        } else if (action == "seek") {
            if (!sched_->adhanPaused) {
                audio_->requestSeek(seekSec, seekPct);
            }
        } else if (action == "testAdhan") {
            const int prayerIdx = doc["prayerIdx"] | 1;
            sched_->triggerTestAdhan(prayerIdx, customUrl);
        } else if (action == "testTone") {
            audio_->requestTestTone(5);
        } else if (action == "stop") {
            sched_->notifyManualStop();
            audio_->requestStop();
        } else if (action == "pause") {
            audio_->requestPause();
        } else if (action == "resume") {
            if (!sched_->adhanPaused) {
                sched_->notifyManualPlay();
                audio_->requestResume();
            }
        } else if (action == "next") {
            if (!sched_->adhanPaused) {
                sched_->notifyManualPlay();
                audio_->requestNext();
                cfgMgr_->save();
            }
        } else if (action == "prev") {
            if (!sched_->adhanPaused) {
                sched_->notifyManualPlay();
                audio_->requestPrev();
                cfgMgr_->save();
            }
        } else if (action == "volume" && vol >= 0) {
            audio_->setVolume(vol);
            cfgMgr_->save();
        } else if (action == "boost") {
            const float boost = doc["volumeBoost"] | 1.5f;
            audio_->setVolumeBoost(boost);
            cfgMgr_->save();
        }
        stateDirty_ = true;
        // Brief 20ms yield so Priority-2 loopTask applies stop/volume/play before immediate state ACK
        vTaskDelay(pdMS_TO_TICKS(20));
    }

    void pollOta() {
        if (!otaBaselineSynced_) return;
        String body;
        if (!rtdbGet("/ota.json", body)) {
            return;
        }
        body.trim();
        if (body.length() <= 2 || body == "null") {
            return;
        }
        JsonDocument doc;
        if (deserializeJson(doc, body)) return;

        const uint64_t cmdId = doc["cmdId"] | 0ULL;
        if (cmdId == 0 || cmdId <= lastOtaCmdId_) return;
        lastOtaCmdId_ = cmdId;
        persistOtaCmdId(lastOtaCmdId_);  // Persist to NVS BEFORE OTA so power loss/reboot never re-runs it

        const String url     = doc["url"]     | "";
        const String version = doc["version"] | "";
        const uint32_t size  = doc["size"]    | 0U;
        String sha256        = doc["sha256"]  | "";
        sha256.trim();
        sha256.toLowerCase();

        Serial.printf("[CloudOTA] Remote OTA command received: cmdId=%llu ver=%s size=%lu sha256=%s url=%s\n",
                      static_cast<unsigned long long>(cmdId),
                      version.c_str(),
                      static_cast<unsigned long>(size),
                      sha256.c_str(),
                      url.c_str());

        if (!url.startsWith("https://") && !url.startsWith("http://")) {
            otaStatus_ = "error: invalid_url";
            stateDirty_ = true;
            pushState();
            return;
        }
        if (!CloudOTAManager::isValidSha256Hex(sha256)) {
            otaStatus_ = "error: missing_or_invalid_sha256";
            stateDirty_ = true;
            pushState();
            return;
        }

        executeCloudOta(url, sha256);
    }

    void executeCloudOta(const String& url, const String& expectedSha256) {
        if (!ota_) return;

        // Lock scheduler so active schedules / Adhan cannot restart HTTPS audio mid-OTA
        if (sched_) sched_->setOtaInProgress(true);

        // 1. Report preparing status to Firebase
        otaStatus_ = "preparing";
        pushState(true);

        // 2. Request loopTask to stop active audio cleanly so ESP32-C3 recovers ~180 KB+ free heap
        audio_->requestStop();
        const unsigned long stopWait = millis();
        while ((audio_->isPlaying() || audio_->isBuffering()) && (millis() - stopWait < 1500)) {
            vTaskDelay(pdMS_TO_TICKS(25));
        }
        vTaskDelay(pdMS_TO_TICKS(250));
        Serial.printf("[CloudOTA] Audio stopped. Free heap before download: %lu B\n",
                      static_cast<unsigned long>(ESP.getFreeHeap()));

        // 3. Report downloading status, then close CloudSync TLS socket to free maximum RAM
        otaStatus_ = "downloading";
        pushState(true);
        http_.end();
        client_.stop();
        delay(60);

        // 4. Download & verify firmware SHA-256 into inactive OTA partition before Update.end() activates it
        String errMsg;
        const bool ok = ota_->performUpdate(url, expectedSha256, errMsg);
        if (ok) {
            otaStatus_ = "flashed_rebooting";
            pushState(true);
            Serial.println("[CloudOTA] Rebooting into new firmware...");
            Serial.flush();
            delay(400);
            ESP.restart();
        } else {
            otaStatus_ = String("error: ") + (errMsg.length() ? errMsg : "update_failed");
            stateDirty_ = true;
            // Report OTA failure while audio is still stopped (~135 KB free heap) so Firebase receives it immediately
            pushState(true);
            if (sched_) sched_->setOtaInProgress(false);
            Serial.printf("[CloudOTA] Aborted safely (%s); resuming normal operation.\n", otaStatus_.c_str());
        }
    }

    void checkConfigUpdate() {
        String body;
        if (!rtdbGet("/config/updatedAt.json", body)) return;
        body.trim();
        if (body == "null" || body.length() == 0) return;

        const uint64_t ts = strtoull(body.c_str(), nullptr, 10);
        if (ts > 0 && ts != lastConfigUpdatedAt_) {
            pullConfigFromCloud(ts);
        }
    }

    void pullConfigFromCloud(uint64_t cloudTs) {
        String body;
        if (!rtdbGet("/config.json", body) || body.length() <= 2 || body == "null") {
            return;
        }
        JsonDocument doc;
        if (deserializeJson(doc, body)) {
            Serial.println("[Cloud] Failed to parse cloud config JSON");
            return;
        }

        bool recalcPrayers = false;
        auto& c = cfgMgr_->cfg;

        if (doc["city"].is<const char*>())       { c.city = doc["city"].as<const char*>(); recalcPrayers = true; }
        if (doc["latitude"].is<double>())        { c.latitude = doc["latitude"].as<double>(); recalcPrayers = true; }
        if (doc["longitude"].is<double>())       { c.longitude = doc["longitude"].as<double>(); recalcPrayers = true; }
        if (doc["tzOffset"].is<double>())        { c.tzOffset = doc["tzOffset"].as<double>(); recalcPrayers = true; }
        if (doc["calcMethod"].is<const char*>()) { c.calcMethod = doc["calcMethod"].as<const char*>(); recalcPrayers = true; }

        if (doc["adhanMode"].is<const char*>()) {
            String m = doc["adhanMode"].as<const char*>();
            if (m == "play" || m == "pause" || m == "off") {
                c.adhanMode = m;
                c.adhanAutoPause = (m != "off");
            }
        } else if (doc["adhanAutoPause"].is<bool>()) {
            c.adhanAutoPause = doc["adhanAutoPause"].as<bool>();
            if (!c.adhanAutoPause) c.adhanMode = "off";
        }
        if (doc["adhanUrl"].is<const char*>()) {
            String u = doc["adhanUrl"].as<const char*>();
            u.trim();
            if (u.startsWith("http://") || u.startsWith("https://")) c.adhanUrl = u;
        }
        if (doc["fajrAdhanUrl"].is<const char*>()) {
            String u = doc["fajrAdhanUrl"].as<const char*>();
            u.trim();
            if (u.length() == 0 || u.startsWith("http://") || u.startsWith("https://")) c.fajrAdhanUrl = u;
        }
        if (doc["adhanVolume"].is<int>())      c.adhanVolume = constrain(doc["adhanVolume"].as<int>(), 0, 100);
        if (doc["fajrAdhanVolume"].is<int>())  c.fajrAdhanVolume = constrain(doc["fajrAdhanVolume"].as<int>(), 0, 100);
        if (doc["resumeAfterAdhan"].is<bool>()) c.resumeAfterAdhan = doc["resumeAfterAdhan"].as<bool>();
        if (doc["prePauseMin"].is<int>())      c.prePauseMin = constrain(doc["prePauseMin"].as<int>(), 0, 15);
        if (doc["pauseDurationMin"].is<int>()) c.pauseDurationMin = constrain(doc["pauseDurationMin"].as<int>(), 1, 45);
        if (doc["autoNextMode"].is<const char*>()) {
            String an = doc["autoNextMode"].as<const char*>();
            if (an == "next" || an == "repeat" || an == "off") c.autoNextMode = an;
        }
        if (doc["softFajrEnabled"].is<bool>()) c.softFajrEnabled = doc["softFajrEnabled"].as<bool>();
        if (doc["softFajrVolume"].is<int>())   c.softFajrVolume = constrain(doc["softFajrVolume"].as<int>(), 0, 100);
        if (doc["daytimeEnabled"].is<bool>())  c.daytimeEnabled = doc["daytimeEnabled"].as<bool>();
        if (doc["daytimeVolume"].is<int>())    c.daytimeVolume = constrain(doc["daytimeVolume"].as<int>(), 0, 100);
        if (doc["ytProxyUrl"].is<const char*>()) c.ytProxyUrl = doc["ytProxyUrl"].as<const char*>();
        if (doc["volume"].is<int>())           audio_->setVolume(doc["volume"].as<int>());
        if (doc["volumeBoost"].is<float>() || doc["volumeBoost"].is<double>() || doc["volumeBoost"].is<int>()) {
            audio_->setVolumeBoost(doc["volumeBoost"].as<float>());
        }

        if (doc["stations"].is<JsonArray>() && doc["stations"].as<JsonArray>().size() > 0) {
            c.stations.clear();
            for (JsonObject s : doc["stations"].as<JsonArray>()) {
                if (c.stations.size() >= ConfigManager::MAX_STATIONS) break;
                Station st;
                st.name     = s["name"]     | "Station";
                st.subtitle = s["subtitle"] | "Quran Stream";
                st.url      = s["url"]      | "";
                st.custom   = s["custom"]   | false;
                if (st.url.length() > 0) c.stations.push_back(st);
            }
        }

        if (doc["schedules"].is<JsonArray>()) {
            c.schedules.clear();
            uint32_t maxId = 0;
            for (JsonObject sc : doc["schedules"].as<JsonArray>()) {
                if (c.schedules.size() >= ConfigManager::MAX_SCHEDULES) break;
                ScheduleRule r;
                r.id           = sc["id"]           | (++maxId);
                r.startTime    = sc["startTime"]    | "07:00";
                r.endTime      = sc["endTime"]      | "10:00";
                r.daysMask     = sc["daysMask"]     | 0x7F;
                r.stationIndex = constrain((int)(sc["stationIndex"] | 0), 0, max(0, (int)c.stations.size() - 1));
                r.label        = sc["label"]        | "";
                r.enabled      = sc["enabled"]      | true;
                if (r.id > maxId) maxId = r.id;
                c.schedules.push_back(r);
            }
            if (c.nextScheduleId <= maxId) c.nextScheduleId = maxId + 1;
        }

        lastConfigUpdatedAt_ = cloudTs;
        cfgMgr_->save();
        if (recalcPrayers) {
            sched_->forceRecalcPrayers();
        }
        sched_->onConfigChanged();
        stateDirty_ = true;
        Serial.printf("[Cloud] Applied cloud config (stations=%u, schedules=%u, adhan=%s, autoNext=%s)\n",
                      static_cast<unsigned>(c.stations.size()),
                      static_cast<unsigned>(c.schedules.size()),
                      c.adhanMode.c_str(),
                      c.autoNextMode.c_str());
    }

    void pullLibraryFromCloud() {
        String body;
        if (!rtdbGet("/library.json", body)) return;
        body.trim();
        if (body == "null" || body.length() <= 2) {
            if (!cfgMgr_->library.empty()) {
                cfgMgr_->library.clear();
                cfgMgr_->saveLibrary();
            }
            return;
        }
        JsonDocument doc;
        if (deserializeJson(doc, body)) return;

        std::vector<LibraryTrack> parsed;
        if (doc.is<JsonArray>()) {
            for (JsonObject o : doc.as<JsonArray>()) {
                if (parsed.size() >= ConfigManager::MAX_LIBRARY_TRACKS) break;
                LibraryTrack t;
                t.id          = o["id"] | "";
                t.title       = o["title"] | "Library MP3";
                t.reciter     = o["reciter"] | "";
                t.url         = o["url"] | "";
                t.durationSec = o["durationSec"] | 0U;
                if (t.url.startsWith("http://") || t.url.startsWith("https://")) {
                    parsed.push_back(t);
                }
            }
        } else if (doc.is<JsonObject>()) {
            for (JsonPair kv : doc.as<JsonObject>()) {
                if (parsed.size() >= ConfigManager::MAX_LIBRARY_TRACKS) break;
                JsonObject o = kv.value().as<JsonObject>();
                LibraryTrack t;
                t.id          = o["id"] | String(kv.key().c_str());
                t.title       = o["title"] | "Library MP3";
                t.reciter     = o["reciter"] | "";
                t.url         = o["url"] | "";
                t.durationSec = o["durationSec"] | 0U;
                if (t.url.startsWith("http://") || t.url.startsWith("https://")) {
                    parsed.push_back(t);
                }
            }
        }

        // Only write to LittleFS when library actually changed
        bool changed = (parsed.size() != cfgMgr_->library.size());
        if (!changed) {
            for (size_t i = 0; i < parsed.size(); ++i) {
                if (parsed[i].url != cfgMgr_->library[i].url ||
                    parsed[i].title != cfgMgr_->library[i].title ||
                    parsed[i].durationSec != cfgMgr_->library[i].durationSec) {
                    changed = true;
                    break;
                }
            }
        }
        if (changed) {
            cfgMgr_->library = parsed;
            cfgMgr_->saveLibrary();
            Serial.printf("[Cloud] Synced %u MP3 library tracks for autonomous Auto-Next\n",
                          static_cast<unsigned>(cfgMgr_->library.size()));
        }
    }

    static constexpr const char* NVS_OTA_NS      = "ota";
    static constexpr const char* NVS_OTA_CMD_KEY = "lastCmdId";

    void loadPersistedOtaCmdId() {
        Preferences prefs;
        if (prefs.begin(NVS_OTA_NS, false)) {
            lastOtaCmdId_ = prefs.getULong64(NVS_OTA_CMD_KEY, 0ULL);
            prefs.end();
            if (lastOtaCmdId_ > 0) {
                Serial.printf("[CloudOTA] Restored NVS lastOtaCmdId=%llu\n",
                              static_cast<unsigned long long>(lastOtaCmdId_));
            }
        }
    }

    static void persistOtaCmdId(uint64_t cmdId) {
        if (cmdId == 0) return;
        Preferences prefs;
        if (prefs.begin(NVS_OTA_NS, false)) {
            prefs.putULong64(NVS_OTA_CMD_KEY, cmdId);
            prefs.end();
        }
    }

    ConfigManager* cfgMgr_ = nullptr;
    AudioManager* audio_ = nullptr;
    SmartScheduler* sched_ = nullptr;
    CloudOTAManager* ota_ = nullptr;

    WiFiClientSecure client_;
    HTTPClient http_;

    bool initialized_ = false;
    bool mqttEnabled_ = false;
    bool ctrlBaselineSynced_ = false;
    bool otaBaselineSynced_ = false;
    bool stateDirty_ = true;
    uint64_t lastCmdId_ = 0;
    uint64_t lastOtaCmdId_ = 0;
    uint64_t lastConfigUpdatedAt_ = 0;
    String otaStatus_ = "idle";

    unsigned long lastInitialSyncAttemptMs_ = 0;
    unsigned long lastControlPollMs_ = 0;
    unsigned long lastOtaPollMs_ = 0;
    unsigned long lastAudioActiveMs_ = 0;
    unsigned long lastConfigCheckMs_ = 0;
    unsigned long lastLibrarySyncMs_ = 0;
    unsigned long lastStatePushMs_ = 0;
    unsigned long lastHeapWarnMs_ = 0;
    unsigned long tlsReconnectAfterMs_ = 0;

    bool prevPlaying_ = false;
    bool prevBuffering_ = false;
    bool prevAdhan_ = false;
    bool prevAdhanPlaying_ = false;
    int  prevVol_ = -1;
    int  prevStation_ = -1;
    bool prevCustom_ = false;
    String prevTitle_;
    uint32_t prevSeekGen_ = 0;
    bool prevIsLive_ = true;
    uint32_t prevDurationSec_ = 0;
    int  lastPushedBufPct_ = -1;

    uint32_t statePushCount_ = 0;
    uint32_t heapSkips_ = 0;

    // Firebase Device Auth (ID token + refresh token)
    String idToken_;
    String refreshToken_;
    String authLastError_;
    unsigned long tokenIssuedMs_ = 0;
    unsigned long tokenRefreshAfterMs_ = 3000000UL;  // 50 min default
    unsigned long lastAuthAttemptMs_ = 0;
    bool authUrgent401_ = false;
};
