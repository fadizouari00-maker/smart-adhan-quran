#pragma once

#include <Arduino.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <vector>

#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID "YOUR_WIFI_SSID"
#endif
#ifndef WIFI_PASS
#define WIFI_PASS "YOUR_WIFI_PASSWORD"
#endif

struct Station {
    String name;
    String subtitle;
    String url;
    bool custom = false;
};

struct ScheduleRule {
    uint32_t id = 1;
    String startTime;   // "HH:MM"
    String endTime;     // "HH:MM"
    uint8_t daysMask;   // bit0=Sun, bit1=Mon, ..., bit5=Fri, bit6=Sat (0x7F = every day)
    int stationIndex = 0;
    String label;
    bool enabled = true;
};

struct AppConfig {
    // Wi-Fi (loaded from include/secrets.h — see include/secrets.example.h)
    String wifiSsid = WIFI_SSID;
    String wifiPass = WIFI_PASS;

    // Location & Prayer Calculation (Tunisia UTC+1)
    String city = "Tunis";
    double latitude = 36.8065;
    double longitude = 10.1815;
    double tzOffset = 1.0;
    String calcMethod = "TUNISIA";  // TUNISIA, MWL, EGYPT, ISNA, MAKKAH

    // Speaker Relay (GPIO 4)
    bool relayActiveLow = true;

    // Adhan Auto-Pause
    bool adhanAutoPause = true;
    int prePauseMin = 1;
    int pauseDurationMin = 10;

    // Volume & Volume-by-Time
    int volume = 65;  // 0..100
    bool softFajrEnabled = true;
    int softFajrVolume = 30;
    bool daytimeEnabled = true;
    int daytimeVolume = 70;

    // Cloud YouTube-to-MP3 Proxy URL (synced with Firebase PWA)
    String ytProxyUrl = "";

    int currentStation = 0;
    uint32_t nextScheduleId = 4;

    std::vector<Station> stations;
    std::vector<ScheduleRule> schedules;
};

class ConfigManager {
public:
    static constexpr const char* CONFIG_PATH = "/config.json";
    static constexpr size_t MAX_STATIONS = 16;
    static constexpr size_t MAX_SCHEDULES = 12;

    AppConfig cfg;

    bool begin() {
        if (!LittleFS.begin(true)) {
            Serial.println("[Config] LittleFS mount failed!");
            loadDefaults();
            return false;
        }
        Serial.printf("[Config] LittleFS mounted (used %lu / %lu bytes)\n",
                      static_cast<unsigned long>(LittleFS.usedBytes()),
                      static_cast<unsigned long>(LittleFS.totalBytes()));

        if (!load()) {
            Serial.println("[Config] No valid /config.json found; seeding defaults...");
            loadDefaults();
            save();
        }
        return true;
    }

    void loadDefaults() {
        cfg = AppConfig();
        cfg.stations.clear();
        cfg.stations.push_back({"Yasser Al-Dosari",   "Quran Radio Live",       "https://backup.qurango.net/radio/yasser_aldosari",        false});
        cfg.stations.push_back({"Idha'at Al-Quran",   "Direct HTTP Live",       "http://stream.radiojar.com/8s5u5tpdtwzuv",                false});
        cfg.stations.push_back({"Mishary Alafasy",    "Quran Radio Live",       "https://backup.qurango.net/radio/mishary_alafasi",        false});
        cfg.stations.push_back({"Maher Al-Muaiqly",   "Quran Radio Live",       "https://backup.qurango.net/radio/maher",                  false});
        cfg.stations.push_back({"Al-Sudais",          "Quran Radio Live",       "https://backup.qurango.net/radio/abdulrahman_alsudaes",   false});
        cfg.stations.push_back({"Abdulbasit",         "Murattal Radio Live",    "https://backup.qurango.net/radio/abdulbasit_abdulsamad",  false});
        cfg.stations.push_back({"Surah Al-Kahf",      "Yasser Al-Dosari",       "https://cdn.mp3quran.net/audio/yasser-dosari/r1/018.mp3", false});
        cfg.stations.push_back({"Morning Adhkar",     "Adhkar Al-Sabah Radio",  "https://backup.qurango.net/radio/athkar_sabah",           false});

        cfg.schedules.clear();
        cfg.schedules.push_back({1, "07:00", "10:00", 0x7F,        0, "Yasser Al-Dosari", true});
        cfg.schedules.push_back({2, "09:00", "11:00", (1 << 5),    6, "Surah Al-Kahf",    true});
        cfg.schedules.push_back({3, "05:30", "06:00", 0x7F,        7, "Morning Adhkar",   false});
        cfg.nextScheduleId = 4;
    }

    bool load() {
        if (!LittleFS.exists(CONFIG_PATH)) {
            return false;
        }
        File f = LittleFS.open(CONFIG_PATH, "r");
        if (!f) {
            return false;
        }

        JsonDocument doc;
        const DeserializationError err = deserializeJson(doc, f);
        f.close();
        if (err) {
            Serial.printf("[Config] JSON parse error: %s\n", err.c_str());
            return false;
        }

        loadDefaults();

        cfg.wifiSsid         = doc["wifiSsid"]         | cfg.wifiSsid;
        cfg.wifiPass         = doc["wifiPass"]         | cfg.wifiPass;
        cfg.city             = doc["city"]             | cfg.city;
        cfg.latitude         = doc["latitude"]         | cfg.latitude;
        cfg.longitude        = doc["longitude"]        | cfg.longitude;
        cfg.tzOffset         = doc["tzOffset"]         | cfg.tzOffset;
        cfg.calcMethod       = doc["calcMethod"]       | cfg.calcMethod;
        cfg.relayActiveLow   = doc["relayActiveLow"]   | cfg.relayActiveLow;
        cfg.adhanAutoPause   = doc["adhanAutoPause"]   | cfg.adhanAutoPause;
        cfg.prePauseMin      = constrain((int)(doc["prePauseMin"]      | cfg.prePauseMin), 0, 15);
        cfg.pauseDurationMin = constrain((int)(doc["pauseDurationMin"] | cfg.pauseDurationMin), 1, 45);
        cfg.volume           = constrain((int)(doc["volume"]           | cfg.volume), 0, 100);
        cfg.softFajrEnabled  = doc["softFajrEnabled"]  | cfg.softFajrEnabled;
        cfg.softFajrVolume   = constrain((int)(doc["softFajrVolume"]   | cfg.softFajrVolume), 0, 100);
        cfg.daytimeEnabled   = doc["daytimeEnabled"]   | cfg.daytimeEnabled;
        cfg.daytimeVolume    = constrain((int)(doc["daytimeVolume"]    | cfg.daytimeVolume), 0, 100);
        cfg.ytProxyUrl       = doc["ytProxyUrl"]       | cfg.ytProxyUrl;
        cfg.currentStation   = doc["currentStation"]   | cfg.currentStation;
        cfg.nextScheduleId   = doc["nextScheduleId"]   | cfg.nextScheduleId;

        if (doc["stations"].is<JsonArray>() && doc["stations"].as<JsonArray>().size() > 0) {
            cfg.stations.clear();
            for (JsonObject s : doc["stations"].as<JsonArray>()) {
                if (cfg.stations.size() >= MAX_STATIONS) break;
                Station st;
                st.name     = s["name"]     | "Station";
                st.subtitle = s["subtitle"] | "Quran Stream";
                st.url      = s["url"]      | "";
                st.custom   = s["custom"]   | false;
                if (st.url.length() > 0) {
                    cfg.stations.push_back(st);
                }
            }
        }

        if (doc["schedules"].is<JsonArray>()) {
            cfg.schedules.clear();
            uint32_t maxId = 0;
            for (JsonObject sc : doc["schedules"].as<JsonArray>()) {
                if (cfg.schedules.size() >= MAX_SCHEDULES) break;
                ScheduleRule r;
                r.id           = sc["id"]           | (++maxId);
                r.startTime    = sc["startTime"]    | "07:00";
                r.endTime      = sc["endTime"]      | "10:00";
                r.daysMask     = sc["daysMask"]     | 0x7F;
                r.stationIndex = sc["stationIndex"] | 0;
                r.label        = sc["label"]        | "";
                r.enabled      = sc["enabled"]      | true;
                if (r.id > maxId) maxId = r.id;
                cfg.schedules.push_back(r);
            }
            if (cfg.nextScheduleId <= maxId) {
                cfg.nextScheduleId = maxId + 1;
            }
        }

        if (cfg.currentStation < 0 || cfg.currentStation >= static_cast<int>(cfg.stations.size())) {
            cfg.currentStation = 0;
        }
        return true;
    }

    bool save() const {
        JsonDocument doc;
        toJson(doc, /*includeSecrets=*/true);
        File f = LittleFS.open(CONFIG_PATH, "w");
        if (!f) {
            Serial.println("[Config] Failed to open /config.json for write!");
            return false;
        }
        const size_t written = serializeJson(doc, f);
        f.close();
        Serial.printf("[Config] Saved /config.json (%u bytes)\n", static_cast<unsigned>(written));
        return written > 0;
    }

    void toJson(JsonDocument& doc, bool includeSecrets = false) const {
        doc["wifiSsid"]         = cfg.wifiSsid;
        if (includeSecrets) {
            doc["wifiPass"]     = cfg.wifiPass;
        }
        doc["city"]             = cfg.city;
        doc["latitude"]         = cfg.latitude;
        doc["longitude"]        = cfg.longitude;
        doc["tzOffset"]         = cfg.tzOffset;
        doc["calcMethod"]       = cfg.calcMethod;
        doc["relayActiveLow"]   = cfg.relayActiveLow;
        doc["adhanAutoPause"]   = cfg.adhanAutoPause;
        doc["prePauseMin"]      = cfg.prePauseMin;
        doc["pauseDurationMin"] = cfg.pauseDurationMin;
        doc["volume"]           = cfg.volume;
        doc["softFajrEnabled"]  = cfg.softFajrEnabled;
        doc["softFajrVolume"]   = cfg.softFajrVolume;
        doc["daytimeEnabled"]   = cfg.daytimeEnabled;
        doc["daytimeVolume"]    = cfg.daytimeVolume;
        doc["ytProxyUrl"]       = cfg.ytProxyUrl;
        doc["currentStation"]   = cfg.currentStation;
        doc["nextScheduleId"]   = cfg.nextScheduleId;

        JsonArray stArr = doc["stations"].to<JsonArray>();
        for (const auto& s : cfg.stations) {
            JsonObject o = stArr.add<JsonObject>();
            o["name"]     = s.name;
            o["subtitle"] = s.subtitle;
            o["url"]      = s.url;
            o["custom"]   = s.custom;
        }

        JsonArray scArr = doc["schedules"].to<JsonArray>();
        for (const auto& r : cfg.schedules) {
            JsonObject o = scArr.add<JsonObject>();
            o["id"]           = r.id;
            o["startTime"]    = r.startTime;
            o["endTime"]      = r.endTime;
            o["daysMask"]     = r.daysMask;
            o["stationIndex"] = r.stationIndex;
            o["label"]        = r.label;
            o["enabled"]      = r.enabled;
        }
    }
};
