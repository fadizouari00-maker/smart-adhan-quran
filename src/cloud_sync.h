#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>

#include "config_manager.h"
#include "prayer_times.h"
#include "audio_manager.h"
#include "scheduler.h"

// ============================================================================
// Low-Heap Firebase Realtime Database CloudSync for ESP32-C3 (NO PSRAM)
// Uses a single Keep-Alive WiFiClientSecure connection with strict heap guard
// so audio playback never starves or runs out of memory.
// ============================================================================
class CloudSync {
public:
    static constexpr const char* RTDB_BASE =
        "https://smart-adhan-quran-default-rtdb.europe-west1.firebasedatabase.app/devices/adhan-clock-1";

    static constexpr unsigned long CONTROL_POLL_IDLE_MS           = 900;   // Fast Keep-Alive poll (~0.9s) when idle
    static constexpr unsigned long CONTROL_POLL_PLAYING_MS        = 1200;  // Smooth poll (~1.2s) during normal playback
    static constexpr unsigned long CONTROL_POLL_HTTPS_LOW_HEAP_MS = 4500;  // Gentle throttle during tight-heap HTTPS audio
    static constexpr unsigned long CONFIG_CHECK_MS                = 12000; // Check /config/updatedAt every 12s
    static constexpr unsigned long STATE_PUSH_MS                  = 15000; // Push /state heartbeat every 15s
    static constexpr unsigned long STATE_PUSH_HTTPS_LOW_HEAP_MS   = 30000; // Slower heartbeat when HTTPS audio heap is tight
    static constexpr uint32_t MIN_HEAP_HTTPS_AUDIO                = 55000; // Skip secondary TLS reconnects below 55 KB during HTTPS audio
    static constexpr uint32_t MIN_HEAP_NEW_TLS                    = 64000; // Safe threshold to open a fresh TLS session
    static constexpr uint32_t MIN_HEAP_REUSE_TLS                  = 24000; // Safe threshold to reuse ALREADY-OPEN Keep-Alive TLS (0 TLS alloc)

    void begin(ConfigManager* cfgMgr, AudioManager* audio, SmartScheduler* sched) {
        cfgMgr_ = cfgMgr;
        audio_ = audio;
        sched_ = sched;

        client_.setInsecure();
        client_.setTimeout(3);
        http_.setReuse(true);
        http_.setConnectTimeout(3000);
        http_.setTimeout(2500);
    }

    void markStateDirty() {
        stateDirty_ = true;
    }

    void initialSync() {
        if (WiFi.status() != WL_CONNECTED) return;
        Serial.println("[Cloud] Performing initial Firebase RTDB sync...");

        // 1. Snapshot latest control cmdId so reboot doesn't replay an old command
        String ctrlBody;
        if (rtdbGet("/control.json", ctrlBody) && ctrlBody.length() > 2 && ctrlBody != "null") {
            JsonDocument doc;
            if (!deserializeJson(doc, ctrlBody)) {
                lastCmdId_ = doc["cmdId"] | 0ULL;
            }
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

        // 3. Push initial live state immediately
        pushState();
        lastControlPollMs_ = millis();
        lastConfigCheckMs_ = millis();
        lastStatePushMs_ = millis();
        initialized_ = true;
    }

    void loop() {
        if (WiFi.status() != WL_CONNECTED) {
            return;
        }
        if (!initialized_) {
            initialSync();
            return;
        }

        // Detect state changes from local UI / scheduler / audio events
        const bool nowPlaying = audio_->isPlaying();
        const bool nowBuffering = audio_->isBuffering();
        const bool nowRelay = audio_->isRelayOn();
        const bool nowAdhan = sched_->adhanPaused;
        const int  nowVol = cfgMgr_->cfg.volume;
        const int  nowSt = cfgMgr_->cfg.currentStation;
        const bool nowCustom = audio_->isCustomStream();
        const String nowTitle = audio_->currentTitle();
        const int  nowBufPct = audio_->bufferFillPct();

        if (nowPlaying != prevPlaying_ || nowBuffering != prevBuffering_ ||
            nowRelay != prevRelay_ || nowAdhan != prevAdhan_ ||
            nowVol != prevVol_ || nowSt != prevStation_ ||
            nowCustom != prevCustom_ || nowTitle != prevTitle_) {
            prevPlaying_ = nowPlaying;
            prevBuffering_ = nowBuffering;
            prevRelay_ = nowRelay;
            prevAdhan_ = nowAdhan;
            prevVol_ = nowVol;
            prevStation_ = nowSt;
            prevCustom_ = nowCustom;
            prevTitle_ = nowTitle;
            stateDirty_ = true;
        }

        const unsigned long now = millis();
        const bool httpsAudioTight = isHttpsAudioTight();

        // Protect active audio stream: if ring buffer is dipping low, let audioMgr.loop() refill first
        if (nowPlaying && nowBufPct < 35 && !stateDirty_) {
            return;
        }

        // Also refresh Firebase promptly when bufferPct jumps (e.g. 0% -> 95% right after stream starts)
        if (nowPlaying && !httpsAudioTight && abs(nowBufPct - lastPushedBufPct_) >= 25 && (now - lastStatePushMs_ >= 3000)) {
            stateDirty_ = true;
        }

        const unsigned long statePushInterval = httpsAudioTight ? STATE_PUSH_HTTPS_LOW_HEAP_MS : STATE_PUSH_MS;

        // Priority 1: Push state immediately when dirty (or periodic heartbeat)
        if (stateDirty_ || (now - lastStatePushMs_ >= statePushInterval)) {
            if (canUseTls()) {
                if (pushState()) {
                    stateDirty_ = false;
                    lastStatePushMs_ = now;
                } else {
                    lastStatePushMs_ = now - statePushInterval + 5000;  // Retry in 5s
                }
            }
            return;  // Spread network work across loop() ticks to keep audio smooth
        }

        // Priority 2: Poll /control rapidly (~900ms idle / ~1200ms playing / throttled on tight HTTPS audio)
        const unsigned long controlInterval = httpsAudioTight
                                                  ? CONTROL_POLL_HTTPS_LOW_HEAP_MS
                                                  : (nowPlaying ? CONTROL_POLL_PLAYING_MS : CONTROL_POLL_IDLE_MS);
        if (now - lastControlPollMs_ >= controlInterval) {
            lastControlPollMs_ = now;
            if (canUseTls()) {
                pollControl();
            }
            return;
        }

        // Priority 3: Check /config/updatedAt every 12s (skip while HTTPS audio heap is tight)
        if (!httpsAudioTight && (now - lastConfigCheckMs_ >= CONFIG_CHECK_MS)) {
            lastConfigCheckMs_ = now;
            if (canUseTls()) {
                checkConfigUpdate();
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

    bool pushState() {
        if (!canUseTls()) return false;

        JsonDocument doc;
        doc["online"] = true;
        doc["lastSeen"] = static_cast<long>(time(nullptr));
        doc["rssi"] = WiFi.RSSI();
        doc["isPlaying"] = audio_->isPlaying();
        doc["buffering"] = audio_->isBuffering();
        doc["relayActive"] = audio_->isRelayOn();
        doc["currentStationIdx"] = cfgMgr_->cfg.currentStation;
        doc["isCustomStream"] = audio_->isCustomStream();
        doc["currentStationName"] = audio_->currentTitle();
        doc["currentStationSubtitle"] = audio_->currentSubtitle();

        const int bufPct = audio_->bufferFillPct();
        doc["volume"] = cfgMgr_->cfg.volume;
        doc["freeHeap"] = ESP.getFreeHeap();
        doc["minFreeHeap"] = ESP.getMinFreeHeap();
        doc["bufferPct"] = bufPct;
        doc["city"] = cfgMgr_->cfg.city;
        doc["ipAddress"] = WiFi.localIP().toString();
        doc["audioMode"] = AudioManager::audioModeName();
        doc["adhanPaused"] = sched_->adhanPaused;
        doc["adhanPausePrayer"] = (sched_->adhanPausePrayerIdx >= 0)
                                      ? DailyPrayerTimes::nameOf(sched_->adhanPausePrayerIdx)
                                      : "";
        doc["adhanPauseRemainSec"] = sched_->adhanPauseRemainSec;

        struct tm ti;
        if (sched_->timeSynced && sched_->todayPrayers.valid && getLocalTime(&ti, 5)) {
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
            Serial.printf("[Cloud] State synced (#%lu) | heap=%lu B | play=%s | buf=%d%% | RSSI=%d dBm\n",
                          static_cast<unsigned long>(statePushCount_),
                          static_cast<unsigned long>(ESP.getFreeHeap()),
                          audio_->isPlaying() ? "YES" : "NO",
                          bufPct,
                          static_cast<int>(WiFi.RSSI()));
        }
        return ok;
    }

    uint32_t statePushCount() const { return statePushCount_; }
    uint32_t heapSkips() const { return heapSkips_; }

private:
    bool isHttpsAudioTight() const {
        if (!audio_) return false;
        const bool httpsAudio = (audio_->isPlaying() || audio_->isBuffering()) && audio_->isHttpsStream();
        return httpsAudio && (ESP.getFreeHeap() < MIN_HEAP_HTTPS_AUDIO);
    }

    bool canUseTls() {
        const uint32_t freeH = ESP.getFreeHeap();
        const bool httpsAudio = audio_ && (audio_->isPlaying() || audio_->isBuffering()) && audio_->isHttpsStream();

        if (client_.connected()) {
            if (freeH < MIN_HEAP_REUSE_TLS) {
                ++heapSkips_;
                return false;
            }
            // During active tight-heap HTTPS audio, only reuse Keep-Alive when audio buffer has healthy headroom
            if (httpsAudio && freeH < MIN_HEAP_HTTPS_AUDIO && audio_->isPlaying() && audio_->bufferFillPct() < 45) {
                ++heapSkips_;
                return false;
            }
            return true;
        }

        // Never open a fresh secondary TLS session when HTTPS audio is active and heap < 55 KB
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

        if (freeH < MIN_HEAP_NEW_TLS) {
            ++heapSkips_;
            if (millis() - lastHeapWarnMs_ > 15000) {
                lastHeapWarnMs_ = millis();
                Serial.printf("[Cloud] Deferring fresh TLS open (freeHeap=%lu B < %lu B guard)\n",
                              static_cast<unsigned long>(freeH),
                              static_cast<unsigned long>(MIN_HEAP_NEW_TLS));
            }
            return false;
        }
        return true;
    }

    bool rtdbGet(const char* suffix, String& outBody) {
        String url = String(RTDB_BASE) + suffix;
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
        http_.end();
        client_.stop();
        return false;
    }

    bool rtdbPut(const char* suffix, const String& payload) {
        String url = String(RTDB_BASE) + suffix + "?print=silent";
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
        http_.end();
        client_.stop();
        return false;
    }

    void pollControl() {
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

        Serial.printf("[Cloud] Command received: action=%s stationIdx=%d vol=%d custom=%s cmdId=%llu\n",
                      action.c_str(), stIdx, vol,
                      customUrl.length() ? "YES" : "NO",
                      static_cast<unsigned long long>(cmdId));

        if (action == "play" || action == "playCustom") {
            if (!sched_->adhanPaused) {
                sched_->notifyManualPlay();
                if (customUrl.startsWith("http://") || customUrl.startsWith("https://")) {
                    audio_->requestPlayCustom(customUrl, customTitle, customSubtitle);
                } else {
                    audio_->requestPlay(stIdx);
                    if (stIdx >= 0) cfgMgr_->save();
                }
            } else {
                Serial.println("[Cloud] Ignored remote play (Adhan Auto-Pause active)");
            }
        } else if (action == "stop" || action == "pause") {
            sched_->notifyManualStop();
            audio_->requestStop();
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
        }
        stateDirty_ = true;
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

        if (doc["relayActiveLow"].is<bool>()) {
            c.relayActiveLow = doc["relayActiveLow"].as<bool>();
            audio_->refreshRelayPolarity();
        }
        if (doc["adhanAutoPause"].is<bool>())  c.adhanAutoPause = doc["adhanAutoPause"].as<bool>();
        if (doc["prePauseMin"].is<int>())      c.prePauseMin = constrain(doc["prePauseMin"].as<int>(), 0, 15);
        if (doc["pauseDurationMin"].is<int>()) c.pauseDurationMin = constrain(doc["pauseDurationMin"].as<int>(), 1, 45);
        if (doc["softFajrEnabled"].is<bool>()) c.softFajrEnabled = doc["softFajrEnabled"].as<bool>();
        if (doc["softFajrVolume"].is<int>())   c.softFajrVolume = constrain(doc["softFajrVolume"].as<int>(), 0, 100);
        if (doc["daytimeEnabled"].is<bool>())  c.daytimeEnabled = doc["daytimeEnabled"].as<bool>();
        if (doc["daytimeVolume"].is<int>())    c.daytimeVolume = constrain(doc["daytimeVolume"].as<int>(), 0, 100);
        if (doc["ytProxyUrl"].is<const char*>()) c.ytProxyUrl = doc["ytProxyUrl"].as<const char*>();
        if (doc["volume"].is<int>())           audio_->setVolume(doc["volume"].as<int>());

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
        stateDirty_ = true;
        Serial.printf("[Cloud] Applied cloud config (stations=%u, schedules=%u)\n",
                      static_cast<unsigned>(c.stations.size()),
                      static_cast<unsigned>(c.schedules.size()));
    }

    ConfigManager* cfgMgr_ = nullptr;
    AudioManager* audio_ = nullptr;
    SmartScheduler* sched_ = nullptr;

    WiFiClientSecure client_;
    HTTPClient http_;

    bool initialized_ = false;
    bool stateDirty_ = true;
    uint64_t lastCmdId_ = 0;
    uint64_t lastConfigUpdatedAt_ = 0;

    unsigned long lastControlPollMs_ = 0;
    unsigned long lastConfigCheckMs_ = 0;
    unsigned long lastStatePushMs_ = 0;
    unsigned long lastHeapWarnMs_ = 0;

    bool prevPlaying_ = false;
    bool prevBuffering_ = false;
    bool prevRelay_ = false;
    bool prevAdhan_ = false;
    int  prevVol_ = -1;
    int  prevStation_ = -1;
    bool prevCustom_ = false;
    String prevTitle_;
    int  lastPushedBufPct_ = -1;

    uint32_t statePushCount_ = 0;
    uint32_t heapSkips_ = 0;
};
