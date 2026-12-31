#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <mbedtls/md.h>
#include <math.h>
#include <time.h>

#include "config_manager.h"
#include "prayer_times.h"
#include "audio_manager.h"
#include "scheduler.h"
#include "ota_manager.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif

#ifndef MQTT_BROKER_HOST
#define MQTT_BROKER_HOST ""
#endif
#ifndef MQTT_BROKER_PORT
#define MQTT_BROKER_PORT 1883
#endif
#ifndef MQTT_TOPIC_PREFIX
#define MQTT_TOPIC_PREFIX ""
#endif
#ifndef MQTT_HMAC_SECRET
#define MQTT_HMAC_SECRET ""
#endif

// ============================================================================
// MqttBridge — Ultra-lightweight Plain-TCP MQTT side-channel (~2 KB RAM vs 45 KB TLS)
// Handles instant real-time control + live state heartbeats during HTTPS audio.
// SECURITY:
//   - Non-guessable topic prefix (from gitignored include/secrets.h)
//   - Every control command MUST pass constant-time HMAC-SHA256 verification
//   - Strict monotonic cmdId + +-120s NTP replay protection window
//   - Strict action allowlist (NO OTA commands or URLs accepted over MQTT!)
// ============================================================================
class MqttBridge {
public:
    static constexpr uint16_t MAX_PACKET_BYTES     = 1024;
    static constexpr unsigned long RECONNECT_MS    = 5000;
    static constexpr unsigned long STATE_PLAY_MS   = 5000;
    static constexpr unsigned long STATE_IDLE_MS   = 15000;
    static constexpr unsigned long DIRTY_MIN_GAP_MS = 250;
    static constexpr int64_t MAX_SKEW_SEC          = 120;

    static bool isConfigured() {
        return (strlen(MQTT_BROKER_HOST) > 3 &&
                strlen(MQTT_TOPIC_PREFIX) >= 12 &&
                strlen(MQTT_HMAC_SECRET) >= 32);
    }

    void begin(ConfigManager* cfgMgr,
               AudioManager* audio,
               SmartScheduler* sched,
               void (*onDirtyCb)() = nullptr) {
        cfgMgr_ = cfgMgr;
        audio_ = audio;
        sched_ = sched;
        onDirtyCb_ = onDirtyCb;
        instance_ = this;

        if (!isConfigured()) {
            Serial.println("[MQTT] Not configured in secrets.h — running Firebase-only fallback.");
            return;
        }

        cmdTopic_   = String(MQTT_TOPIC_PREFIX) + "/cmd";
        stateTopic_ = String(MQTT_TOPIC_PREFIX) + "/state";
        lwtTopic_   = String(MQTT_TOPIC_PREFIX) + "/lwt";

        mqtt_.setClient(tcpClient_);
        mqtt_.setServer(MQTT_BROKER_HOST, MQTT_BROKER_PORT);
        mqtt_.setBufferSize(MAX_PACKET_BYTES);
        mqtt_.setKeepAlive(25);
        mqtt_.setSocketTimeout(1);
        mqtt_.setCallback(staticCallback);

        Serial.printf("[MQTT] Configured broker=%s:%d (plain TCP, ~2 KB RAM, HMAC-SHA256)\n",
                      MQTT_BROKER_HOST, MQTT_BROKER_PORT);
    }

    bool isConnected() {
        return isConfigured() && mqtt_.connected();
    }

    void markStateDirty() {
        dirty_ = true;
    }

    void loop() {
        if (!isConfigured() || WiFi.status() != WL_CONNECTED || !audio_ || !cfgMgr_ || !sched_) {
            return;
        }

        const unsigned long now = millis();
        if (!mqtt_.connected()) {
            if (lastConnectAttemptMs_ == 0 || (now - lastConnectAttemptMs_ >= RECONNECT_MS)) {
                lastConnectAttemptMs_ = now;
                connectBroker();
            }
            return;
        }

        mqtt_.loop();

        // Track meaningful state transitions for instant (<250ms) retained publish
        const bool nowPlaying      = audio_->isPlaying();
        const bool nowPaused       = audio_->isPaused();
        const bool nowBuffering    = audio_->isBuffering();
        const bool nowAdhan        = sched_->adhanPaused;
        const bool nowAdhanPlaying = audio_->isAdhanPlaying();
        const int  nowVol          = cfgMgr_->cfg.volume;
        const float nowBoost       = cfgMgr_->cfg.volumeBoost;
        const int  nowSt           = cfgMgr_->cfg.currentStation;
        const bool nowCustom       = audio_->isCustomStream();
        const String nowTitle      = audio_->currentTitle();
        const int  nowBufPct       = audio_->bufferFillPct();
        const uint32_t nowSeekGen  = audio_->seekGeneration();
        const bool nowIsLive       = audio_->isLive();
        const uint32_t nowDurSec   = audio_->durationSec();

        if (nowPlaying != prevPlaying_ || nowPaused != prevPaused_ || nowBuffering != prevBuffering_ ||
            nowAdhan != prevAdhan_ || nowAdhanPlaying != prevAdhanPlaying_ ||
            nowVol != prevVol_ || fabsf(nowBoost - prevBoost_) > 0.05f ||
            nowSt != prevStation_ || nowCustom != prevCustom_ ||
            nowTitle != prevTitle_ || nowSeekGen != prevSeekGen_ ||
            nowIsLive != prevIsLive_ || nowDurSec != prevDurationSec_ ||
            (nowPlaying && abs(nowBufPct - prevBufPct_) >= 25)) {
            prevPlaying_      = nowPlaying;
            prevPaused_       = nowPaused;
            prevBuffering_    = nowBuffering;
            prevAdhan_        = nowAdhan;
            prevAdhanPlaying_ = nowAdhanPlaying;
            prevVol_          = nowVol;
            prevBoost_        = nowBoost;
            prevStation_      = nowSt;
            prevCustom_       = nowCustom;
            prevTitle_        = nowTitle;
            prevSeekGen_      = nowSeekGen;
            prevIsLive_       = nowIsLive;
            prevDurationSec_  = nowDurSec;
            prevBufPct_       = nowBufPct;
            dirty_ = true;
        }

        const unsigned long interval = (nowPlaying || nowBuffering) ? STATE_PLAY_MS : STATE_IDLE_MS;
        const bool dueDirty = dirty_ && (now - lastPublishMs_ >= DIRTY_MIN_GAP_MS);
        const bool dueTick  = (now - lastPublishMs_ >= interval);
        if (dueDirty || dueTick) {
            if (publishState()) {
                dirty_ = false;
                lastPublishMs_ = now;
            }
        }
    }

    uint32_t rxCommands() const { return rxCommands_; }
    uint32_t rejectedCommands() const { return rejectedCommands_; }

private:
    static MqttBridge* instance_;

    static void staticCallback(char* topic, byte* payload, unsigned int length) {
        if (instance_) {
            instance_->handleMessage(topic, payload, length);
        }
    }

    void connectBroker() {
        String mac = WiFi.macAddress();
        mac.replace(":", "");
        const String suffix = (mac.length() >= 6) ? mac.substring(mac.length() - 6) : String("000000");
        char clientId[40];
        snprintf(clientId, sizeof(clientId), "saq-%s-%04lx",
                 suffix.c_str(),
                 static_cast<unsigned long>(millis() & 0xFFFFUL));

        // Use willRetain=false so a stale broker LWT {"online":false} NEVER poisons newly opened browser tabs!
        const bool ok = mqtt_.connect(clientId,
                                      lwtTopic_.c_str(),
                                      0,
                                      false,
                                      "{\"online\":false}");
        if (ok) {
            // Also clear any old retained LWT message left on the broker by previous firmware versions
            mqtt_.publish(lwtTopic_.c_str(), "", true);
            mqtt_.subscribe(cmdTopic_.c_str(), 0);
            dirty_ = true;
            lastPublishMs_ = 0;
            Serial.printf("[MQTT] Connected! clientId=%s | freeHeap=%lu B\n",
                          clientId, static_cast<unsigned long>(ESP.getFreeHeap()));
        } else {
            Serial.printf("[MQTT] Connect failed (rc=%d), retrying in %lus\n",
                          mqtt_.state(), RECONNECT_MS / 1000UL);
        }
    }

    static bool isAllowedAction(const String& a) {
        return a == "play" || a == "pause" || a == "resume" || a == "stop" ||
               a == "next" || a == "prev" || a == "volume" || a == "boost" ||
               a == "seek" || a == "testAdhan";
    }

    static bool hexToBytes32(const char* hex, uint8_t out[32]) {
        if (!hex || strlen(hex) != 64) return false;
        auto val = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        for (size_t i = 0; i < 32; ++i) {
            const int hi = val(hex[2 * i]);
            const int lo = val(hex[2 * i + 1]);
            if (hi < 0 || lo < 0) return false;
            out[i] = static_cast<uint8_t>((hi << 4) | lo);
        }
        return true;
    }

    static bool verifyHmacSha256(const String& message, const char* sigHex) {
        uint8_t expected[32];
        if (!hexToBytes32(sigHex, expected)) return false;

        const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
        if (!info) return false;

        uint8_t actual[32];
        const int rc = mbedtls_md_hmac(info,
                                       reinterpret_cast<const unsigned char*>(MQTT_HMAC_SECRET),
                                       strlen(MQTT_HMAC_SECRET),
                                       reinterpret_cast<const unsigned char*>(message.c_str()),
                                       message.length(),
                                       actual);
        if (rc != 0) return false;

        // Constant-time comparison prevents timing side-channels
        uint8_t diff = 0;
        for (size_t i = 0; i < 32; ++i) {
            diff |= static_cast<uint8_t>(expected[i] ^ actual[i]);
        }
        return diff == 0;
    }

    void rejectCmd(const char* reason) {
        ++rejectedCommands_;
        if (millis() - lastRejectLogMs_ > 5000) {
            lastRejectLogMs_ = millis();
            Serial.printf("[MQTT] Rejected cmd (%s) [total rejected=%lu]\n",
                          reason, static_cast<unsigned long>(rejectedCommands_));
        }
    }

    void handleMessage(char* topic, byte* payload, unsigned int length) {
        if (!topic || cmdTopic_ != topic || length == 0 || length > 900) {
            return;
        }

        JsonDocument doc;
        if (deserializeJson(doc, payload, length)) {
            rejectCmd("bad_json");
            return;
        }

        const uint64_t cmdId = doc["cmdId"] | 0ULL;
        const char* sigHex   = doc["sig"]   | "";
        const String action  = doc["action"] | "";

        if (!isAllowedAction(action)) {
            rejectCmd("disallowed_action");
            return;
        }
        if (cmdId == 0 || cmdId <= lastCmdId_) {
            rejectCmd("replay_or_old_cmdId");
            return;
        }

        // Timestamp window check when NTP is synced (blocks replayed old frames across reboots!)
        const time_t nowEpoch = time(nullptr);
        if (nowEpoch > 1700000000L) {
            const int64_t cmdSec = static_cast<int64_t>(cmdId / 1000ULL);
            const int64_t skew = static_cast<int64_t>(nowEpoch) - cmdSec;
            if (skew > MAX_SKEW_SEC || skew < -MAX_SKEW_SEC) {
                rejectCmd("expired_timestamp");
                return;
            }
        }

        const int stationIdx        = doc["stationIdx"]  | -1;
        const int volume            = doc["volume"]      | -1;
        const int boostX10          = doc["boostX10"]    | 0;
        const int seekSec           = doc["seekSec"]     | -1;
        const int seekPct           = doc["seekPct"]     | -1;
        const int prayerIdx         = doc["prayerIdx"]   | -1;
        const int durationSec       = doc["durationSec"] | 0;
        const String customUrl      = doc["customUrl"]      | "";
        const String customTitle    = doc["customTitle"]    | "";
        const String customSubtitle = doc["customSubtitle"] | "";

        if (customUrl.length() > 512 ||
            (customUrl.length() > 0 && !customUrl.startsWith("http://") && !customUrl.startsWith("https://"))) {
            rejectCmd("invalid_url");
            return;
        }

        String canonical;
        canonical.reserve(160 + customUrl.length() + customTitle.length() + customSubtitle.length());
        canonical += String(static_cast<unsigned long long>(cmdId));
        canonical += '|'; canonical += action;
        canonical += '|'; canonical += String(stationIdx);
        canonical += '|'; canonical += String(volume);
        canonical += '|'; canonical += String(boostX10);
        canonical += '|'; canonical += String(seekSec);
        canonical += '|'; canonical += String(seekPct);
        canonical += '|'; canonical += String(prayerIdx);
        canonical += '|'; canonical += String(durationSec);
        canonical += '|'; canonical += customUrl;
        canonical += '|'; canonical += customTitle;
        canonical += '|'; canonical += customSubtitle;

        if (!verifyHmacSha256(canonical, sigHex)) {
            rejectCmd("bad_hmac");
            return;
        }

        // Signature + replay checks passed!
        lastCmdId_ = cmdId;
        ++rxCommands_;
        Serial.printf("[MQTT] Cmd OK: action=%s | st=%d | vol=%d | boostX10=%d | cmdId=%llu | heap=%lu B\n",
                      action.c_str(), stationIdx, volume, boostX10,
                      static_cast<unsigned long long>(cmdId),
                      static_cast<unsigned long>(ESP.getFreeHeap()));

        if (action == "stop") {
            if (sched_) sched_->notifyManualStop();
            audio_->requestStop();
        } else if (action == "pause") {
            if (sched_) sched_->notifyManualPause();
            audio_->requestPause();
        } else if (action == "resume") {
            if (sched_) sched_->notifyManualPlay();
            audio_->requestResume();
        } else if (action == "next") {
            if (sched_) sched_->notifyManualPlay();
            audio_->requestNext();
        } else if (action == "prev") {
            if (sched_) sched_->notifyManualPlay();
            audio_->requestPrev();
        } else if (action == "seek") {
            audio_->requestSeek(seekSec, seekPct);
        } else if (action == "volume") {
            if (volume >= 0) {
                audio_->setVolume(volume);
            }
        } else if (action == "boost") {
            if (boostX10 >= 10 && boostX10 <= 20) {
                audio_->setVolumeBoost(static_cast<float>(boostX10) / 10.0f);
            }
        } else if (action == "play") {
            if (sched_) sched_->notifyManualPlay();
            if (volume >= 0) {
                audio_->setVolume(volume);
            }
            if (boostX10 >= 10 && boostX10 <= 20) {
                audio_->setVolumeBoost(static_cast<float>(boostX10) / 10.0f);
            }
            if (customUrl.length() > 8) {
                audio_->requestPlayCustom(customUrl,
                                          customTitle.length() ? customTitle : String("Custom Audio"),
                                          customSubtitle.length() ? customSubtitle : String("Direct Stream"),
                                          durationSec);
            } else {
                audio_->requestPlay(stationIdx);
            }
        } else if (action == "testAdhan") {
            const bool isFajr = (prayerIdx == 0);
            String url = customUrl;
            if (url.length() < 8) {
                url = (isFajr && cfgMgr_->cfg.fajrAdhanUrl.length() > 8)
                          ? cfgMgr_->cfg.fajrAdhanUrl
                          : cfgMgr_->cfg.adhanUrl;
            }
            const int adhanVol = isFajr ? cfgMgr_->cfg.fajrAdhanVolume : cfgMgr_->cfg.adhanVolume;
            audio_->requestPlayAdhan(url, isFajr ? "Fajr (Test)" : "Test", adhanVol, false);
        }

        dirty_ = true;
        if (onDirtyCb_) onDirtyCb_();
        vTaskDelay(pdMS_TO_TICKS(20));
    }

    bool publishState() {
        if (!mqtt_.connected()) return false;

        JsonDocument doc;
        doc["online"] = true;
        doc["transport"] = "mqtt";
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
        doc["volume"] = cfgMgr_->cfg.volume;
        doc["volumeBoost"] = cfgMgr_->cfg.volumeBoost;
        doc["freeHeap"] = ESP.getFreeHeap();
        doc["minFreeHeap"] = ESP.getMinFreeHeap();
        doc["maxAllocHeap"] = ESP.getMaxAllocHeap();
        doc["bufferPct"] = audio_->bufferFillPct();
        doc["city"] = cfgMgr_->cfg.city;
        doc["ipAddress"] = WiFi.localIP().toString();
        doc["firmwareVersion"] = CloudOTAManager::version();
        doc["adhanPaused"] = sched_->adhanPaused;
        doc["adhanPlaying"] = audio_->isAdhanPlaying();
        doc["adhanPrayer"] = audio_->adhanPrayerName();
        doc["adhanMode"] = cfgMgr_->cfg.adhanMode;
        doc["autoNextMode"] = cfgMgr_->cfg.autoNextMode;
        doc["timeSynced"] = sched_->timeSynced;
        doc["lastAdhanKey"] = sched_->lastPlayedAdhanKey();
        doc["activeScheduleId"] = sched_->activeScheduleId;
        doc["activeScheduleLabel"] = sched_->activeScheduleLabel;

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
        }

        char buf[MAX_PACKET_BYTES];
        const size_t n = serializeJson(doc, buf, sizeof(buf));
        if (n == 0 || n >= sizeof(buf)) {
            return false;
        }
        return mqtt_.publish(stateTopic_.c_str(), buf, true);
    }

    ConfigManager* cfgMgr_ = nullptr;
    AudioManager* audio_ = nullptr;
    SmartScheduler* sched_ = nullptr;
    void (*onDirtyCb_)() = nullptr;

    WiFiClient tcpClient_;
    PubSubClient mqtt_;
    String cmdTopic_;
    String stateTopic_;
    String lwtTopic_;

    unsigned long lastConnectAttemptMs_ = 0;
    unsigned long lastPublishMs_ = 0;
    unsigned long lastRejectLogMs_ = 0;
    uint64_t lastCmdId_ = 0;
    uint32_t rxCommands_ = 0;
    uint32_t rejectedCommands_ = 0;
    bool dirty_ = true;

    bool prevPlaying_ = false;
    bool prevPaused_ = false;
    bool prevBuffering_ = false;
    bool prevAdhan_ = false;
    bool prevAdhanPlaying_ = false;
    int prevVol_ = -1;
    float prevBoost_ = -1.0f;
    int prevStation_ = -1;
    bool prevCustom_ = false;
    String prevTitle_;
    uint32_t prevSeekGen_ = 0;
    bool prevIsLive_ = true;
    uint32_t prevDurationSec_ = 0;
    int prevBufPct_ = -1;
};

MqttBridge* MqttBridge::instance_ = nullptr;
