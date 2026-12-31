#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <time.h>

#include "config_manager.h"
#include "prayer_times.h"
#include "audio_manager.h"

class SmartScheduler {
public:
    DailyPrayerTimes todayPrayers;
    bool timeSynced = false;
    bool adhanPaused = false;
    int adhanPausePrayerIdx = -1;
    int adhanPauseRemainSec = 0;
    uint32_t activeScheduleId = 0;
    String activeScheduleLabel;

    void begin(ConfigManager* cfgMgr, AudioManager* audio) {
        cfgMgr_ = cfgMgr;
        audio_ = audio;
        loadPersistedAdhanKey();
    }

    void forceRecalcPrayers() {
        todayPrayers.valid = false;
        todayPrayers.day = -1;
    }

    // Call whenever cloud or local config updates schedules so newly enabled/edited windows activate cleanly
    void onConfigChanged() {
        if (!cfgMgr_) return;
        // If the currently matched schedule was disabled, deleted, or changed station, re-evaluate immediately
        bool stillValid = false;
        if (lastMatchedScheduleId_ != 0) {
            for (const auto& r : cfgMgr_->cfg.schedules) {
                if (r.id == lastMatchedScheduleId_ && r.enabled && r.stationIndex == lastMatchedStationIdx_) {
                    stillValid = true;
                    break;
                }
            }
        }
        if (!stillValid) {
            lastMatchedScheduleId_ = 0;
            lastMatchedStationIdx_ = -1;
            activeScheduleId = 0;
            activeScheduleLabel = "";
            manualOverride_ = false;
        }
        lastScheduleRetryMs_ = 0;
    }

    const String& lastPlayedAdhanKey() const { return lastPlayedAdhanKey_; }

    // Suppresses schedule auto-retries and Adhan playback while Cloud OTA is running
    void setOtaInProgress(bool active) {
        otaInProgress_ = active;
        if (!active) {
            lastScheduleRetryMs_ = millis();
        }
    }

    bool isOtaInProgress() const { return otaInProgress_; }

    // Call when user manually clicks Play or Stop from the Web UI
    void notifyManualPlay() {
        manualOverride_ = true;
        manualPlaying_ = true;
    }

    void notifyManualStop() {
        manualOverride_ = true;
        manualPlaying_ = false;
        activeScheduleId = 0;
        activeScheduleLabel = "";
    }

    // Call when user manually pauses a finite track so schedule retry NEVER overwrites/restarts it!
    void notifyManualPause() {
        manualOverride_ = true;
        manualPlaying_ = false;
    }

    // Trigger an on-demand Adhan test (prayerIdx=0 tests Fajr Adhan/volume; default 1 tests main Adhan/volume)
    void triggerTestAdhan(int prayerIdx = 1, const String& overrideUrl = "") {
        if (!cfgMgr_ || !audio_ || otaInProgress_) return;
        const bool isFajr = (prayerIdx == 0);
        String url = overrideUrl;
        url.trim();
        if (url.length() == 0) {
            url = (isFajr && cfgMgr_->cfg.fajrAdhanUrl.length() > 8)
                      ? cfgMgr_->cfg.fajrAdhanUrl
                      : cfgMgr_->cfg.adhanUrl;
        }
        const int vol = isFajr ? cfgMgr_->cfg.fajrAdhanVolume : cfgMgr_->cfg.adhanVolume;
        const String label = isFajr ? "Fajr (Test)" : "Test";
        audio_->requestPlayAdhan(url, label, vol, cfgMgr_->cfg.resumeAfterAdhan);
    }

    void tick() {
        const unsigned long nowMs = millis();
        if (nowMs - lastTickMs_ < 1000) return;
        lastTickMs_ = nowMs;

        struct tm ti;
        if (!getLocalTime(&ti, 10) || ti.tm_year + 1900 < 2024) {
            timeSynced = false;
            return;
        }
        timeSynced = true;

        const int year  = ti.tm_year + 1900;
        const int month = ti.tm_mon + 1;
        const int day   = ti.tm_mday;
        const int wday  = ti.tm_wday;  // 0=Sun .. 5=Fri .. 6=Sat
        const int nowMin = ti.tm_hour * 60 + ti.tm_min;
        const int nowSec = nowMin * 60 + ti.tm_sec;

        // Recompute daily prayer times on boot or midnight rollover
        if (!todayPrayers.valid || todayPrayers.day != day || todayPrayers.month != month || todayPrayers.year != year) {
            PrayerTimesCalc::compute(year, month, day,
                                     cfgMgr_->cfg.latitude, cfgMgr_->cfg.longitude,
                                     cfgMgr_->cfg.tzOffset, cfgMgr_->cfg.calcMethod,
                                     todayPrayers);
            Serial.printf("[Prayer] %04d-%02d-%02d (%s, %s): Fajr=%s Dhuhr=%s Asr=%s Maghrib=%s Isha=%s\n",
                          year, month, day,
                          cfgMgr_->cfg.city.c_str(), cfgMgr_->cfg.calcMethod.c_str(),
                          DailyPrayerTimes::formatMinutes(todayPrayers.minutes[0]).c_str(),
                          DailyPrayerTimes::formatMinutes(todayPrayers.minutes[1]).c_str(),
                          DailyPrayerTimes::formatMinutes(todayPrayers.minutes[2]).c_str(),
                          DailyPrayerTimes::formatMinutes(todayPrayers.minutes[3]).c_str(),
                          DailyPrayerTimes::formatMinutes(todayPrayers.minutes[4]).c_str());
        }

        // Never start Adhan or retry/start schedules while Cloud OTA is in progress
        if (otaInProgress_) {
            return;
        }

        // 1. Built-In Adhan Player ("play") vs Passive Pause ("pause") vs Disabled ("off")
        const String& adhanMode = cfgMgr_->cfg.adhanMode;

        if (adhanMode == "play") {
            adhanPaused = false;
            adhanPausePrayerIdx = -1;
            adhanPauseRemainSec = 0;

            // If Adhan just finished and audio didn't already resume a saved track, check active schedule window
            if (audio_->consumeAdhanFinished()) {
                if (cfgMgr_->cfg.resumeAfterAdhan && !audio_->isPlaying() && !audio_->isBuffering() && !audio_->isPaused()) {
                    const ScheduleRule* match = findMatchingSchedule(wday, nowMin);
                    if (match) {
                        applyTimeVolume(nowMin);
                        activeScheduleId = match->id;
                        activeScheduleLabel = match->label;
                        audio_->requestPlay(match->stationIndex);
                        Serial.printf("[Scheduler] Post-Adhan resumed schedule \"%s\"\n", match->label.c_str());
                    }
                }
            }

            // Fire Adhan once at the prayer minute (with +90s catch-up window in case of brief Wi-Fi/reboot right at prayer time;
            // YYYY-MM-DD-PRAYER_IDX guard guarantees it NEVER double-plays).
            if (todayPrayers.valid) {
                for (int i = 0; i < 5; ++i) {
                    const int pMin = todayPrayers.minutes[i];
                    const bool exactMin = (nowMin == pMin);
                    const bool catchupMin = (nowMin == ((pMin + 1) % 1440) && ti.tm_sec <= 30);
                    if (exactMin || catchupMin) {
                        char keyBuf[48];
                        snprintf(keyBuf, sizeof(keyBuf), "%04d-%02d-%02d-%d", year, month, day, i);
                        if (lastPlayedAdhanKey_ != keyBuf) {
                            lastPlayedAdhanKey_ = keyBuf;
                            persistAdhanKey(lastPlayedAdhanKey_);
                            const bool isFajr = (i == 0);
                            const String& url = (isFajr && cfgMgr_->cfg.fajrAdhanUrl.length() > 8)
                                                    ? cfgMgr_->cfg.fajrAdhanUrl
                                                    : cfgMgr_->cfg.adhanUrl;
                            const int vol = isFajr ? cfgMgr_->cfg.fajrAdhanVolume : cfgMgr_->cfg.adhanVolume;
                            Serial.printf("[Adhan] Prayer time reached (%s @ %02d:%02d:%02d) — triggering Built-In Adhan!\n",
                                          DailyPrayerTimes::nameOf(i), ti.tm_hour, ti.tm_min, ti.tm_sec);
                            audio_->requestPlayAdhan(url, DailyPrayerTimes::nameOf(i), vol, cfgMgr_->cfg.resumeAfterAdhan);
                            return;
                        }
                    }
                }
            }

            // Never let background schedule transitions interrupt an active Adhan recitation
            if (audio_->isAdhanPlaying()) {
                return;
            }
        } else if (adhanMode == "pause") {
            int pausePrayer = -1;
            int remainSec = 0;
            const bool inPause = PrayerTimesCalc::isInAdhanPause(todayPrayers, nowSec,
                                                                 cfgMgr_->cfg.prePauseMin,
                                                                 cfgMgr_->cfg.pauseDurationMin,
                                                                 pausePrayer, remainSec);

            if (inPause) {
                adhanPausePrayerIdx = pausePrayer;
                adhanPauseRemainSec = remainSec;
                if (!adhanPaused) {
                    adhanPaused = true;
                    resumeAfterAdhan_ = audio_->isPlaying() || (activeScheduleId != 0);
                    Serial.printf("[Adhan] Auto-Pause ACTIVE for %s (%d min window) — Audio paused\n",
                                  DailyPrayerTimes::nameOf(pausePrayer),
                                  cfgMgr_->cfg.pauseDurationMin);
                    audio_->stopNow();
                }
                return;
            } else if (adhanPaused) {
                adhanPaused = false;
                adhanPausePrayerIdx = -1;
                adhanPauseRemainSec = 0;
                Serial.println("[Adhan] Auto-Pause ended.");
                if (resumeAfterAdhan_) {
                    resumeAfterAdhan_ = false;
                    const ScheduleRule* match = findMatchingSchedule(wday, nowMin);
                    if (match) {
                        applyTimeVolume(nowMin);
                        activeScheduleId = match->id;
                        activeScheduleLabel = match->label;
                        audio_->requestPlay(match->stationIndex);
                        Serial.printf("[Scheduler] Resumed schedule \"%s\"\n", match->label.c_str());
                    } else if (manualOverride_ && manualPlaying_) {
                        audio_->requestPlay();
                        Serial.println("[Scheduler] Resumed manual playback.");
                    }
                }
            }
        } else {
            // adhanMode == "off"
            adhanPaused = false;
            adhanPausePrayerIdx = -1;
            adhanPauseRemainSec = 0;
        }

        // 2. Evaluate Schedules (react on window transitions + auto-retry if stream failed to start while inside window)
        const ScheduleRule* match = findMatchingSchedule(wday, nowMin);
        const uint32_t matchId = match ? match->id : 0;

        if (matchId != lastMatchedScheduleId_) {
            lastMatchedScheduleId_ = matchId;
            lastMatchedStationIdx_ = match ? match->stationIndex : -1;
            if (match) {
                // Entered a new active schedule window!
                manualOverride_ = false;
                activeScheduleId = match->id;
                activeScheduleLabel = match->label;
                lastScheduleRetryMs_ = nowMs;
                applyTimeVolume(nowMin);
                Serial.printf("[Scheduler] Starting schedule #%lu \"%s\" (%s-%s, st#%d)\n",
                              static_cast<unsigned long>(match->id),
                              match->label.c_str(),
                              match->startTime.c_str(),
                              match->endTime.c_str(),
                              match->stationIndex);
                audio_->requestPlay(match->stationIndex);
            } else if (activeScheduleId != 0) {
                // Active schedule window ended at exact endTime -> ALWAYS stop cleanly!
                Serial.printf("[Scheduler] Schedule #%lu ended — stopping playback cleanly.\n",
                              static_cast<unsigned long>(activeScheduleId));
                activeScheduleId = 0;
                activeScheduleLabel = "";
                manualOverride_ = false;
                audio_->requestStop();
            }
        } else if (match && !manualOverride_ && !audio_->isPlaying() && !audio_->isBuffering() && !audio_->isPaused() && !audio_->isAdhanPlaying()) {
            // Still inside an enabled schedule window and NOT manually stopped, but audio stopped/failed -> retry every 25s
            if (nowMs - lastScheduleRetryMs_ >= 25000) {
                lastScheduleRetryMs_ = nowMs;
                activeScheduleId = match->id;
                activeScheduleLabel = match->label;
                applyTimeVolume(nowMin);
                Serial.printf("[Scheduler] Retrying active schedule #%lu \"%s\" (st#%d)\n",
                              static_cast<unsigned long>(match->id),
                              match->label.c_str(),
                              match->stationIndex);
                audio_->requestPlay(match->stationIndex);
            }
        }
    }

private:
    static constexpr const char* NVS_ADHAN_NS  = "adhan";
    static constexpr const char* NVS_ADHAN_KEY = "lastKey";

    void loadPersistedAdhanKey() {
        Preferences prefs;
        if (prefs.begin(NVS_ADHAN_NS, false)) {
            lastPlayedAdhanKey_ = prefs.getString(NVS_ADHAN_KEY, "");
            prefs.end();
            if (lastPlayedAdhanKey_.length() > 0) {
                Serial.printf("[Scheduler] Restored NVS lastAdhanKey=%s\n", lastPlayedAdhanKey_.c_str());
            }
        }
    }

    static void persistAdhanKey(const String& key) {
        Preferences prefs;
        if (prefs.begin(NVS_ADHAN_NS, false)) {
            prefs.putString(NVS_ADHAN_KEY, key);
            prefs.end();
        }
    }

    static int parseHHMM(const String& hhmm) {
        const int colon = hhmm.indexOf(':');
        if (colon < 0) return -1;
        const int h = hhmm.substring(0, colon).toInt();
        const int m = hhmm.substring(colon + 1).toInt();
        if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
        return h * 60 + m;
    }

    const ScheduleRule* findMatchingSchedule(int wday, int nowMin) const {
        const uint8_t todayBit = static_cast<uint8_t>(1U << wday);
        const ScheduleRule* matched = nullptr;
        for (const auto& r : cfgMgr_->cfg.schedules) {
            if (!r.enabled) continue;
            if ((r.daysMask & todayBit) == 0) continue;
            const int startM = parseHHMM(r.startTime);
            const int endM   = parseHHMM(r.endTime);
            if (startM < 0 || endM < 0 || startM == endM) continue;

            const bool inRange = (startM < endM)
                                     ? (nowMin >= startM && nowMin < endM)
                                     : (nowMin >= startM || nowMin < endM);
            if (inRange) {
                // Prefer day-specific schedules (like Friday Surah Al-Kahf) over everyday schedules
                if (!matched || r.daysMask != 0x7F) {
                    matched = &r;
                }
            }
        }
        return matched;
    }

    void applyTimeVolume(int nowMin) {
        // Soft Fajr window: 04:00 - 07:00
        if (cfgMgr_->cfg.softFajrEnabled && nowMin >= 240 && nowMin < 420) {
            audio_->setVolume(cfgMgr_->cfg.softFajrVolume);
            return;
        }
        // Daytime window: 07:00 - 21:00
        if (cfgMgr_->cfg.daytimeEnabled && nowMin >= 420 && nowMin < 1260) {
            audio_->setVolume(cfgMgr_->cfg.daytimeVolume);
        }
    }

    ConfigManager* cfgMgr_ = nullptr;
    AudioManager* audio_ = nullptr;
    unsigned long lastTickMs_ = 0;
    unsigned long lastScheduleRetryMs_ = 0;
    uint32_t lastMatchedScheduleId_ = 0;
    int lastMatchedStationIdx_ = -1;
    bool manualOverride_ = false;
    bool manualPlaying_ = false;
    bool resumeAfterAdhan_ = false;
    volatile bool otaInProgress_ = false;
    String lastPlayedAdhanKey_;
};
