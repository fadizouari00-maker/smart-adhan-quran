#pragma once

#include <Arduino.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <Update.h>
#include <ArduinoJson.h>
#include <time.h>

#include "config_manager.h"
#include "prayer_times.h"
#include "audio_manager.h"
#include "scheduler.h"

class SmartWebServer {
public:
    void begin(ConfigManager* cfgMgr, AudioManager* audio, SmartScheduler* sched) {
        cfgMgr_ = cfgMgr;
        audio_ = audio;
        sched_ = sched;

        if (MDNS.begin("quran")) {
            MDNS.addService("http", "tcp", 80);
            Serial.println("[mDNS] Responder started: http://quran.local");
        } else {
            Serial.println("[mDNS] Failed to start mDNS responder");
        }

        // Static PWA files from LittleFS
        server_.on("/", HTTP_GET, [this]() { serveFile("/index.html", "text/html; charset=utf-8"); });
        server_.on("/index.html", HTTP_GET, [this]() { serveFile("/index.html", "text/html; charset=utf-8"); });
        server_.on("/manifest.json", HTTP_GET, [this]() { serveFile("/manifest.json", "application/manifest+json"); });
        server_.on("/icon.svg", HTTP_GET, [this]() { serveFile("/icon.svg", "image/svg+xml"); });

        // Live status & playback control API
        server_.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
        server_.on("/api/config", HTTP_GET, [this]() { handleGetConfig(); });
        server_.on("/api/play", HTTP_POST, [this]() { handlePlay(); });
        server_.on("/api/pause", HTTP_POST, [this]() { handlePause(); });
        server_.on("/api/resume", HTTP_POST, [this]() { handleResume(); });
        server_.on("/api/stop", HTTP_POST, [this]() { handleStop(); });
        server_.on("/api/next", HTTP_POST, [this]() { handleNext(); });
        server_.on("/api/prev", HTTP_POST, [this]() { handlePrev(); });
        server_.on("/api/seek", HTTP_POST, [this]() { handleSeek(); });
        server_.on("/api/volume", HTTP_POST, [this]() { handleVolume(); });

        // Schedules CRUD
        server_.on("/api/schedules", HTTP_GET, [this]() { handleGetConfig(); });
        server_.on("/api/schedules", HTTP_POST, [this]() { handleSaveSchedule(); });
        server_.on("/api/schedules", HTTP_DELETE, [this]() { handleDeleteSchedule(); });
        server_.on("/api/schedules/toggle", HTTP_POST, [this]() { handleToggleSchedule(); });

        // Stations CRUD
        server_.on("/api/stations", HTTP_POST, [this]() { handleAddStation(); });
        server_.on("/api/stations", HTTP_DELETE, [this]() { handleDeleteStation(); });

        // Settings & Adhan Test
        server_.on("/api/settings", HTTP_POST, [this]() { handleSettings(); });
        server_.on("/api/adhan/test", HTTP_POST, [this]() { handleTestAdhan(); });

        // Web OTA firmware update (/update)
        server_.on("/update", HTTP_POST,
                   [this]() { handleOtaDone(); },
                   [this]() { handleOtaUpload(); });

        server_.onNotFound([this]() {
            server_.send(404, "application/json", "{\"error\":\"Not found\"}");
        });

        server_.begin();
        Serial.println("[HTTP] WebServer listening on port 80");
    }

    void loop() {
        server_.handleClient();
        if (pendingReboot_ && millis() >= rebootAtMs_) {
            ESP.restart();
        }
    }

private:
    void serveFile(const char* path, const char* contentType) {
        if (!LittleFS.exists(path)) {
            server_.send(404, "text/plain", "File not found in LittleFS (did you run uploadfs?)");
            return;
        }
        File f = LittleFS.open(path, "r");
        server_.sendHeader("Cache-Control", "no-cache");
        server_.streamFile(f, contentType);
        f.close();
    }

    void sendJson(int code, const JsonDocument& doc) {
        String out;
        serializeJson(doc, out);
        server_.send(code, "application/json", out);
    }

    void handleStatus() {
        JsonDocument doc;
        doc["wifiConnected"] = (WiFi.status() == WL_CONNECTED);
        doc["ssid"]          = WiFi.SSID();
        doc["ip"]            = WiFi.localIP().toString();
        doc["rssi"]          = (WiFi.status() == WL_CONNECTED) ? WiFi.RSSI() : 0;
        doc["freeHeap"]      = ESP.getFreeHeap();
        doc["minFreeHeap"]   = ESP.getMinFreeHeap();
        doc["audioMode"]     = AudioManager::audioModeName();

        doc["city"]          = cfgMgr_->cfg.city;
        doc["timeSynced"]    = sched_->timeSynced;

        struct tm ti;
        if (sched_->timeSynced && getLocalTime(&ti, 5)) {
            char timeBuf[40];
            snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
            doc["timeStr"] = timeBuf;
            char dateBuf[40];
            snprintf(dateBuf, sizeof(dateBuf), "%04d-%02d-%02d", ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday);
            doc["dateStr"] = dateBuf;
            doc["weekday"] = ti.tm_wday;

            const int nowSec = ti.tm_hour * 3600 + ti.tm_min * 60 + ti.tm_sec;
            int nextIdx = 0;
            int countdownSec = 0;
            PrayerTimesCalc::getNextPrayer(sched_->todayPrayers, nowSec, nextIdx, countdownSec);
            doc["nextPrayerIdx"]  = nextIdx;
            doc["nextPrayerName"] = DailyPrayerTimes::nameOf(nextIdx);
            doc["countdownSec"]   = countdownSec;
        } else {
            doc["timeStr"]        = "--:--:--";
            doc["dateStr"]        = "----";
            doc["nextPrayerIdx"]  = 0;
            doc["nextPrayerName"] = "Syncing...";
            doc["countdownSec"]   = 0;
        }

        JsonArray pArr = doc["prayers"].to<JsonArray>();
        for (int i = 0; i < 5; ++i) {
            JsonObject p = pArr.add<JsonObject>();
            p["name"] = DailyPrayerTimes::nameOf(i);
            p["time"] = sched_->todayPrayers.valid
                            ? DailyPrayerTimes::formatMinutes(sched_->todayPrayers.minutes[i])
                            : "--:--";
        }

        doc["adhanPaused"]         = sched_->adhanPaused;
        doc["adhanPlaying"]        = audio_->isAdhanPlaying();
        doc["adhanPrayer"]         = audio_->adhanPrayerName();
        doc["adhanMode"]           = cfgMgr_->cfg.adhanMode;
        doc["autoNextMode"]        = cfgMgr_->cfg.autoNextMode;
        doc["adhanPausePrayer"]    = (sched_->adhanPausePrayerIdx >= 0)
                                         ? DailyPrayerTimes::nameOf(sched_->adhanPausePrayerIdx)
                                         : "";
        doc["adhanPauseRemainSec"] = sched_->adhanPauseRemainSec;

        doc["playing"]        = audio_->isPlaying();
        doc["buffering"]      = audio_->isBuffering();
        doc["volume"]         = cfgMgr_->cfg.volume;
        doc["volumeBoost"]    = cfgMgr_->cfg.volumeBoost;
        doc["bufferPct"]      = audio_->bufferFillPct();
        doc["currentStation"]  = cfgMgr_->cfg.currentStation;
        doc["isCustomStream"]  = audio_->isCustomStream();
        doc["stationName"]     = audio_->currentTitle();
        doc["stationSubtitle"] = audio_->currentSubtitle();
        doc["isLive"]          = audio_->isLive();
        doc["isPaused"]        = audio_->isPaused();
        doc["durationSec"]     = audio_->durationSec();
        doc["elapsedSec"]      = audio_->elapsedSec();
        doc["progressPct"]     = audio_->progressPct();

        doc["activeSchedule"] = sched_->activeScheduleLabel;
        sendJson(200, doc);
    }

    void handleGetConfig() {
        JsonDocument doc;
        cfgMgr_->toJson(doc, /*includeSecrets=*/false);
        sendJson(200, doc);
    }

    void handlePlay() {
        int idx = -1;
        int durationSec = 0;
        String customUrl;
        String customTitle;
        String customSubtitle;
        if (server_.hasArg("plain") && server_.arg("plain").length() > 0) {
            JsonDocument req;
            if (!deserializeJson(req, server_.arg("plain"))) {
                if (req["index"].is<int>()) {
                    idx = req["index"].as<int>();
                }
                durationSec = req["durationSec"] | 0;
                customUrl = req["customUrl"] | "";
                customTitle = req["customTitle"] | "";
                customSubtitle = req["customSubtitle"] | "Direct Stream";
            }
        }
        if (sched_->adhanPaused) {
            server_.send(409, "application/json", "{\"ok\":false,\"error\":\"Adhan Auto-Pause is active\"}");
            return;
        }
        sched_->notifyManualPlay();
        if (customUrl.startsWith("http://") || customUrl.startsWith("https://")) {
            audio_->requestPlayCustom(customUrl, customTitle, customSubtitle, durationSec);
        } else {
            audio_->requestPlay(idx);
            if (idx >= 0) {
                cfgMgr_->save();
            }
        }
        server_.send(200, "application/json", "{\"ok\":true}");
    }

    void handlePause() {
        audio_->requestPause();
        server_.send(200, "application/json", "{\"ok\":true}");
    }

    void handleResume() {
        if (sched_->adhanPaused) {
            server_.send(409, "application/json", "{\"ok\":false,\"error\":\"Adhan Auto-Pause is active\"}");
            return;
        }
        sched_->notifyManualPlay();
        audio_->requestResume();
        server_.send(200, "application/json", "{\"ok\":true}");
    }

    void handleStop() {
        sched_->notifyManualStop();
        audio_->requestStop();
        server_.send(200, "application/json", "{\"ok\":true}");
    }

    void handleNext() {
        if (sched_->adhanPaused) {
            server_.send(409, "application/json", "{\"ok\":false,\"error\":\"Adhan Auto-Pause is active\"}");
            return;
        }
        sched_->notifyManualPlay();
        audio_->requestNext();
        cfgMgr_->save();
        server_.send(200, "application/json", "{\"ok\":true}");
    }

    void handlePrev() {
        if (sched_->adhanPaused) {
            server_.send(409, "application/json", "{\"ok\":false,\"error\":\"Adhan Auto-Pause is active\"}");
            return;
        }
        sched_->notifyManualPlay();
        audio_->requestPrev();
        cfgMgr_->save();
        server_.send(200, "application/json", "{\"ok\":true}");
    }

    void handleSeek() {
        if (sched_->adhanPaused) {
            server_.send(409, "application/json", "{\"ok\":false,\"error\":\"Adhan Auto-Pause is active\"}");
            return;
        }
        int seekSec = -1;
        int seekPct = -1;
        if (server_.hasArg("plain") && server_.arg("plain").length() > 0) {
            JsonDocument req;
            if (!deserializeJson(req, server_.arg("plain"))) {
                seekSec = req["seekSec"] | -1;
                seekPct = req["seekPct"] | -1;
            }
        }
        if (seekSec < 0 && seekPct < 0) {
            server_.send(400, "application/json", "{\"ok\":false,\"error\":\"Missing seekSec or seekPct\"}");
            return;
        }
        audio_->requestSeek(seekSec, seekPct);
        server_.send(200, "application/json", "{\"ok\":true}");
    }

    void handleVolume() {
        JsonDocument req;
        if (deserializeJson(req, server_.arg("plain")) || !req["volume"].is<int>()) {
            server_.send(400, "application/json", "{\"error\":\"Missing volume\"}");
            return;
        }
        const int vol = constrain(req["volume"].as<int>(), 0, 100);
        audio_->setVolume(vol);
        if (req["save"] | true) {
            cfgMgr_->save();
        }
        server_.send(200, "application/json", "{\"ok\":true}");
    }

    void handleSaveSchedule() {
        JsonDocument req;
        if (deserializeJson(req, server_.arg("plain"))) {
            server_.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
            return;
        }

        const uint32_t id = req["id"] | 0U;
        ScheduleRule* target = nullptr;
        if (id > 0) {
            for (auto& r : cfgMgr_->cfg.schedules) {
                if (r.id == id) {
                    target = &r;
                    break;
                }
            }
        }
        if (!target) {
            if (cfgMgr_->cfg.schedules.size() >= ConfigManager::MAX_SCHEDULES) {
                server_.send(400, "application/json", "{\"error\":\"Maximum schedules reached\"}");
                return;
            }
            ScheduleRule fresh;
            fresh.id = cfgMgr_->cfg.nextScheduleId++;
            cfgMgr_->cfg.schedules.push_back(fresh);
            target = &cfgMgr_->cfg.schedules.back();
        }

        target->startTime    = req["startTime"]    | target->startTime;
        target->endTime      = req["endTime"]      | target->endTime;
        target->daysMask     = req["daysMask"]     | target->daysMask;
        target->stationIndex = constrain((int)(req["stationIndex"] | target->stationIndex),
                                         0, max(0, (int)cfgMgr_->cfg.stations.size() - 1));
        target->label        = req["label"]        | cfgMgr_->cfg.stations[target->stationIndex].name;
        target->enabled      = req["enabled"]      | true;

        cfgMgr_->save();
        handleGetConfig();
    }

    void handleToggleSchedule() {
        JsonDocument req;
        if (deserializeJson(req, server_.arg("plain"))) {
            server_.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
            return;
        }
        const uint32_t id = req["id"] | 0U;
        const bool enabled = req["enabled"] | false;
        for (auto& r : cfgMgr_->cfg.schedules) {
            if (r.id == id) {
                r.enabled = enabled;
                cfgMgr_->save();
                server_.send(200, "application/json", "{\"ok\":true}");
                return;
            }
        }
        server_.send(404, "application/json", "{\"error\":\"Schedule not found\"}");
    }

    void handleDeleteSchedule() {
        const uint32_t id = server_.arg("id").toInt();
        auto& list = cfgMgr_->cfg.schedules;
        for (auto it = list.begin(); it != list.end(); ++it) {
            if (it->id == id) {
                list.erase(it);
                cfgMgr_->save();
                handleGetConfig();
                return;
            }
        }
        server_.send(404, "application/json", "{\"error\":\"Schedule not found\"}");
    }

    void handleAddStation() {
        JsonDocument req;
        if (deserializeJson(req, server_.arg("plain"))) {
            server_.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
            return;
        }
        if (cfgMgr_->cfg.stations.size() >= ConfigManager::MAX_STATIONS) {
            server_.send(400, "application/json", "{\"error\":\"Maximum stations reached\"}");
            return;
        }
        String name = req["name"] | "";
        String url  = req["url"]  | "";
        String sub  = req["subtitle"] | "Custom Stream";
        name.trim();
        url.trim();
        if (name.length() == 0 || (!url.startsWith("http://") && !url.startsWith("https://"))) {
            server_.send(400, "application/json", "{\"error\":\"Provide a name and http(s):// URL\"}");
            return;
        }
        cfgMgr_->cfg.stations.push_back({name, sub, url, true});
        cfgMgr_->save();
        handleGetConfig();
    }

    void handleDeleteStation() {
        const int idx = server_.arg("index").toInt();
        if (idx < 0 || idx >= static_cast<int>(cfgMgr_->cfg.stations.size())) {
            server_.send(404, "application/json", "{\"error\":\"Invalid station index\"}");
            return;
        }
        if (cfgMgr_->cfg.stations.size() <= 1) {
            server_.send(400, "application/json", "{\"error\":\"Cannot delete last station\"}");
            return;
        }
        cfgMgr_->cfg.stations.erase(cfgMgr_->cfg.stations.begin() + idx);
        if (cfgMgr_->cfg.currentStation >= static_cast<int>(cfgMgr_->cfg.stations.size())) {
            cfgMgr_->cfg.currentStation = 0;
        }
        cfgMgr_->save();
        handleGetConfig();
    }

    void handleSettings() {
        JsonDocument req;
        if (deserializeJson(req, server_.arg("plain"))) {
            server_.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
            return;
        }

        bool recalcPrayers = false;
        bool wifiChanged = false;

        if (req["city"].is<const char*>())       { cfgMgr_->cfg.city = req["city"].as<const char*>(); recalcPrayers = true; }
        if (req["latitude"].is<double>())        { cfgMgr_->cfg.latitude = req["latitude"].as<double>(); recalcPrayers = true; }
        if (req["longitude"].is<double>())       { cfgMgr_->cfg.longitude = req["longitude"].as<double>(); recalcPrayers = true; }
        if (req["tzOffset"].is<double>())        { cfgMgr_->cfg.tzOffset = req["tzOffset"].as<double>(); recalcPrayers = true; }
        if (req["calcMethod"].is<const char*>()) { cfgMgr_->cfg.calcMethod = req["calcMethod"].as<const char*>(); recalcPrayers = true; }

        if (req["adhanMode"].is<const char*>()) {
            String m = req["adhanMode"].as<const char*>();
            if (m == "play" || m == "pause" || m == "off") {
                cfgMgr_->cfg.adhanMode = m;
                cfgMgr_->cfg.adhanAutoPause = (m != "off");
            }
        } else if (req["adhanAutoPause"].is<bool>()) {
            cfgMgr_->cfg.adhanAutoPause = req["adhanAutoPause"].as<bool>();
            if (!cfgMgr_->cfg.adhanAutoPause) cfgMgr_->cfg.adhanMode = "off";
        }
        if (req["adhanUrl"].is<const char*>()) {
            String u = req["adhanUrl"].as<const char*>();
            u.trim();
            if (u.startsWith("http://") || u.startsWith("https://")) cfgMgr_->cfg.adhanUrl = u;
        }
        if (req["fajrAdhanUrl"].is<const char*>()) {
            String u = req["fajrAdhanUrl"].as<const char*>();
            u.trim();
            if (u.length() == 0 || u.startsWith("http://") || u.startsWith("https://")) cfgMgr_->cfg.fajrAdhanUrl = u;
        }
        if (req["adhanVolume"].is<int>())      cfgMgr_->cfg.adhanVolume = constrain(req["adhanVolume"].as<int>(), 0, 100);
        if (req["fajrAdhanVolume"].is<int>())  cfgMgr_->cfg.fajrAdhanVolume = constrain(req["fajrAdhanVolume"].as<int>(), 0, 100);
        if (req["resumeAfterAdhan"].is<bool>()) cfgMgr_->cfg.resumeAfterAdhan = req["resumeAfterAdhan"].as<bool>();
        if (req["prePauseMin"].is<int>())      cfgMgr_->cfg.prePauseMin = constrain(req["prePauseMin"].as<int>(), 0, 15);
        if (req["pauseDurationMin"].is<int>()) cfgMgr_->cfg.pauseDurationMin = constrain(req["pauseDurationMin"].as<int>(), 1, 45);
        if (req["autoNextMode"].is<const char*>()) {
            String an = req["autoNextMode"].as<const char*>();
            if (an == "next" || an == "repeat" || an == "off") cfgMgr_->cfg.autoNextMode = an;
        }

        if (req["softFajrEnabled"].is<bool>()) cfgMgr_->cfg.softFajrEnabled = req["softFajrEnabled"].as<bool>();
        if (req["softFajrVolume"].is<int>())   cfgMgr_->cfg.softFajrVolume = constrain(req["softFajrVolume"].as<int>(), 0, 100);
        if (req["daytimeEnabled"].is<bool>())  cfgMgr_->cfg.daytimeEnabled = req["daytimeEnabled"].as<bool>();
        if (req["daytimeVolume"].is<int>())    cfgMgr_->cfg.daytimeVolume = constrain(req["daytimeVolume"].as<int>(), 0, 100);
        if (req["volumeBoost"].is<float>() || req["volumeBoost"].is<double>() || req["volumeBoost"].is<int>()) {
            audio_->setVolumeBoost(req["volumeBoost"].as<float>());
        }

        if (req["wifiSsid"].is<const char*>()) {
            String newSsid = req["wifiSsid"].as<const char*>();
            newSsid.trim();
            if (newSsid.length() > 0 && newSsid != cfgMgr_->cfg.wifiSsid) {
                cfgMgr_->cfg.wifiSsid = newSsid;
                wifiChanged = true;
            }
        }
        if (req["wifiPass"].is<const char*>()) {
            String newPass = req["wifiPass"].as<const char*>();
            if (newPass.length() > 0) {
                cfgMgr_->cfg.wifiPass = newPass;
                wifiChanged = true;
            }
        }

        cfgMgr_->save();
        if (recalcPrayers) {
            sched_->forceRecalcPrayers();
        }

        JsonDocument resp;
        resp["ok"] = true;
        resp["rebooting"] = wifiChanged;
        sendJson(200, resp);

        if (wifiChanged) {
            pendingReboot_ = true;
            rebootAtMs_ = millis() + 1200;
        }
    }

    void handleTestAdhan() {
        int prayerIdx = 1;
        String overrideUrl;
        if (server_.hasArg("plain") && server_.arg("plain").length() > 0) {
            JsonDocument req;
            if (!deserializeJson(req, server_.arg("plain"))) {
                prayerIdx = req["prayerIdx"] | 1;
                overrideUrl = req["url"] | "";
            }
        }
        sched_->triggerTestAdhan(prayerIdx, overrideUrl);
        server_.send(200, "application/json", "{\"ok\":true}");
    }

    void handleOtaUpload() {
        HTTPUpload& upload = server_.upload();
        if (upload.status == UPLOAD_FILE_START) {
            Serial.printf("[OTA] Starting update: %s\n", upload.filename.c_str());
            audio_->stopNow();  // Free audio/TLS RAM and stop DMA before flashing
            if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
                Update.printError(Serial);
            }
        } else if (upload.status == UPLOAD_FILE_WRITE) {
            if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
                Update.printError(Serial);
            }
        } else if (upload.status == UPLOAD_FILE_END) {
            if (Update.end(true)) {
                Serial.printf("[OTA] Update success! %u bytes written. Rebooting...\n", upload.totalSize);
            } else {
                Update.printError(Serial);
            }
        }
    }

    void handleOtaDone() {
        const bool ok = !Update.hasError();
        server_.sendHeader("Connection", "close");
        server_.send(ok ? 200 : 500, "application/json",
                     ok ? "{\"ok\":true,\"message\":\"Firmware updated! Rebooting...\"}"
                        : "{\"ok\":false,\"error\":\"OTA update failed\"}");
        if (ok) {
            pendingReboot_ = true;
            rebootAtMs_ = millis() + 1000;
        }
    }

    WebServer server_{80};
    ConfigManager* cfgMgr_ = nullptr;
    AudioManager* audio_ = nullptr;
    SmartScheduler* sched_ = nullptr;
    bool pendingReboot_ = false;
    unsigned long rebootAtMs_ = 0;
};
