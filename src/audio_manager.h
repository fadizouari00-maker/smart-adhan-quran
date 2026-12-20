#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

#include <AudioFileSource.h>
#include <AudioFileSourceBuffer.h>
#include <AudioGeneratorMP3.h>
#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif

#if defined(AUDIO_MODE_I2S)
#include <AudioOutputI2S.h>
#else
#ifndef AUDIO_MODE_NODAC
#define AUDIO_MODE_NODAC 1
#endif
#include <AudioOutputI2SNoDAC.h>
#endif

#include "config_manager.h"

// Hardware Pins
constexpr int PIN_RELAY      = 4;
constexpr int PIN_STATUS_LED = 8;   // Super Mini: active-LOW Blue LED | DevKitM-1: WS2812 RGB LED
constexpr uint8_t RGB_BRIGHT = 32;

#if defined(AUDIO_MODE_I2S)
constexpr int PIN_I2S_BCLK   = 7;
constexpr int PIN_I2S_LRC    = 6;
constexpr int PIN_I2S_DIN    = 10;  // Change to 5 if using GPIO 5 on DevKitM-1
#else
constexpr int PIN_NODAC_OUT  = 10;  // 64x Delta-Sigma audio out -> RCA center
constexpr int NODAC_OVERSAMP = 64;  // 2.8224 MHz @ 44.1 kHz
#endif

constexpr int AUDIO_RING_BUFFER_BYTES = 12288;  // 12 KB (healthy headroom even with dual TLS on 320 KB ESP32-C3)

// ============================================================================
// Lightweight HTTP / HTTPS AudioFileSource (HTTP/1.0 unchunked + redirect support)
// ============================================================================
class AudioFileSourceHTTPSStream : public AudioFileSource {
public:
    AudioFileSourceHTTPSStream() = default;
    ~AudioFileSourceHTTPSStream() override { close(); }

    bool open(const char* url) override {
        close();
        pos_ = 0;
        size_ = 0;
        open_ = false;

        String currentUrl = url;
        const char* collectHeaders[] = {"Location", "Content-Type", "icy-name", "icy-br"};

        for (int hop = 0; hop < 6; ++hop) {
            const bool isHttps = currentUrl.startsWith("https://");
            http_.end();
            http_.useHTTP10(true);  // Prevents HTTP/1.1 Transfer-Encoding: chunked MP3 corruption
            http_.setConnectTimeout(15000);
            http_.setTimeout(15000);
            http_.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
            http_.collectHeaders(collectHeaders, 4);

            bool begun = false;
            if (isHttps) {
                secureClient_.setInsecure();
                secureClient_.setTimeout(15);
                begun = http_.begin(secureClient_, currentUrl);
            } else {
                plainClient_.setTimeout(15);
                begun = http_.begin(plainClient_, currentUrl);
            }

            if (!begun) {
                Serial.printf("[AudioHTTP] begin() failed: %s\n", currentUrl.c_str());
                return false;
            }

            http_.addHeader("User-Agent", "SmartAdhan-ESP32/1.1");
            http_.addHeader("Icy-MetaData", "0");

            const int code = http_.GET();
            const String location = http_.header("Location");
            const String contentType = http_.header("Content-Type");

            Serial.printf("[AudioHTTP] hop=%d code=%d CT=%s URL=%s\n",
                          hop, code,
                          contentType.length() ? contentType.c_str() : "<none>",
                          currentUrl.c_str());

            if (code == HTTP_CODE_MOVED_PERMANENTLY ||
                code == HTTP_CODE_FOUND ||
                code == HTTP_CODE_SEE_OTHER ||
                code == HTTP_CODE_TEMPORARY_REDIRECT ||
                code == HTTP_CODE_PERMANENT_REDIRECT) {
                http_.end();
                if (location.length() == 0) return false;
                if (location.startsWith("/")) {
                    const int schemeEnd = currentUrl.indexOf("://");
                    const int hostEnd = (schemeEnd >= 0) ? currentUrl.indexOf('/', schemeEnd + 3) : -1;
                    const String origin = (hostEnd > 0) ? currentUrl.substring(0, hostEnd) : currentUrl;
                    currentUrl = origin + location;
                } else {
                    currentUrl = location;
                }
                continue;
            }

            if (code == HTTP_CODE_OK) {
                const int len = http_.getSize();
                size_ = (len > 0) ? static_cast<uint32_t>(len) : 0;
                open_ = true;
                resolvedUrl_ = currentUrl;
                return true;
            }

            http_.end();
            return false;
        }
        return false;
    }

    uint32_t read(void* data, uint32_t len) override { return readInternal(data, len, false); }
    uint32_t readNonBlock(void* data, uint32_t len) override { return readInternal(data, len, true); }
    bool seek(int32_t pos, int dir) override { (void)pos; (void)dir; return false; }

    bool close() override {
        http_.end();
        open_ = false;
        return true;
    }

    bool isOpen() override { return open_ && http_.connected(); }
    uint32_t getSize() override { return size_; }
    uint32_t getPos() override { return pos_; }
    const String& resolvedUrl() const { return resolvedUrl_; }

private:
    uint32_t readInternal(void* data, uint32_t len, bool nonBlock) {
        if (!open_ || !data || len == 0) return 0;
        if (!http_.connected()) {
            open_ = false;
            return 0;
        }
        if (size_ > 0 && pos_ >= size_) {
            open_ = false;
            return 0;
        }

        WiFiClient* stream = http_.getStreamPtr();
        if (!stream) return 0;

        if (size_ > 0 && len > (size_ - pos_)) {
            len = size_ - pos_;
        }

        int avail = stream->available();
        if (!nonBlock && avail == 0) {
            const unsigned long waitStart = millis();
            while (avail == 0 && http_.connected() && (millis() - waitStart < 1500)) {
                delay(2);
                avail = stream->available();
            }
        }
        if (avail <= 0) return 0;

        const uint32_t toRead = min(len, static_cast<uint32_t>(avail));
        const int got = stream->read(reinterpret_cast<uint8_t*>(data), toRead);
        if (got > 0) {
            pos_ += static_cast<uint32_t>(got);
            return static_cast<uint32_t>(got);
        }
        return 0;
    }

    WiFiClient plainClient_;
    WiFiClientSecure secureClient_;
    HTTPClient http_;
    String resolvedUrl_;
    uint32_t size_ = 0;
    uint32_t pos_ = 0;
    bool open_ = false;
};

#if defined(AUDIO_MODE_NODAC)
// Proven non-blocking, batched 64x Delta-Sigma NoDAC output on GPIO 10
class AudioOutputI2SNoDACNonBlocking : public AudioOutputI2SNoDAC {
public:
    static constexpr size_t BATCH_SAMPLES = 16;

    explicit AudioOutputI2SNoDACNonBlocking(int pin) : AudioOutputI2SNoDAC(pin) {}

    bool begin() override {
        batchWordCount_ = 0;
        pendingOffsetBytes_ = 0;
        if (!AudioOutputI2S::begin()) {
            return false;
        }
        const int targetHz = hertz ? hertz : 44100;
        hertz = 0;  // Force AdjustI2SRate() for 64x oversampling
        return SetRate(targetHz);
    }

    bool ConsumeSample(int16_t sample[2]) override {
        if (!i2sOn) return false;

        if (pendingOffsetBytes_ > 0 || batchWordCount_ >= wordsPerBatch()) {
            if (!flushBatch()) return false;
        }

        int16_t ms[2] = { sample[0], sample[1] };
        MakeSampleStereo16(ms);

        const int wordsPerSample = oversample / 32;
        DeltaSigma(ms, &batchWords_[batchWordCount_]);
        batchWordCount_ += static_cast<size_t>(wordsPerSample);

        if (batchWordCount_ >= wordsPerBatch()) {
            if (!flushBatch()) return false;
        }
        return true;
    }

private:
    size_t wordsPerBatch() const {
        return BATCH_SAMPLES * static_cast<size_t>(oversample / 32);
    }

    bool flushBatch() {
        const size_t totalBytes = batchWordCount_ * sizeof(uint32_t);
        if (pendingOffsetBytes_ >= totalBytes) {
            batchWordCount_ = 0;
            pendingOffsetBytes_ = 0;
            return true;
        }

        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(batchWords_) + pendingOffsetBytes_;
        const size_t remaining = totalBytes - pendingOffsetBytes_;
        size_t written = 0;
        i2s_channel_write(_tx_handle, ptr, remaining, &written, 1);
        pendingOffsetBytes_ += written;

        if (pendingOffsetBytes_ >= totalBytes) {
            batchWordCount_ = 0;
            pendingOffsetBytes_ = 0;
            return true;
        }
        return false;
    }

    uint32_t batchWords_[BATCH_SAMPLES * 8] = {0};
    size_t batchWordCount_ = 0;
    size_t pendingOffsetBytes_ = 0;
};
#endif

enum class LedState {
    UNKNOWN,
    CONNECTING,      // Yellow (WS2812) / OFF (Super Mini)
    IDLE,            // Blue   (WS2812) / OFF (Super Mini)
    BUFFERING,       // Yellow (WS2812) / OFF (Super Mini)
    PLAYING,         // Green  (WS2812) / ON  (Super Mini)
    ERROR_OR_ADHAN   // Red    (WS2812) / OFF (Super Mini)
};

// ============================================================================
// AudioManager — owns MP3 playback, Speaker Relay (GPIO 4), and Status LED (GPIO 8)
// ============================================================================
class AudioManager {
public:
    void begin(ConfigManager* cfgMgr) {
        cfgMgr_ = cfgMgr;
        pinMode(PIN_RELAY, OUTPUT);
#if !defined(BOARD_WS2812_LED)
        pinMode(PIN_STATUS_LED, OUTPUT);
#endif
        setRelay(false);
        setLedState(LedState::CONNECTING);
    }

    void updateStatusLed(bool wifiConnected, bool adhanPaused) {
        if (!wifiConnected) {
            setLedState(LedState::CONNECTING);
        } else if (adhanPaused || lastStartFailed_) {
            setLedState(LedState::ERROR_OR_ADHAN);
        } else if (isPlaying()) {
            setLedState(LedState::PLAYING);
        } else if (isBuffering()) {
            setLedState(LedState::BUFFERING);
        } else {
            setLedState(LedState::IDLE);
        }
    }

    static const char* audioModeName() {
#if defined(AUDIO_MODE_I2S)
        return "I2S DAC (BCLK=7, LRC=6, DIN=10)";
#else
        return "I2SNoDAC 64x (GPIO 10 -> RCA)";
#endif
    }

    // Non-blocking commands (safe to call from WebServer / CloudSync handlers!)
    void requestPlay(int stationIndex = -1) {
        if (stationIndex >= 0 && stationIndex < static_cast<int>(cfgMgr_->cfg.stations.size())) {
            cfgMgr_->cfg.currentStation = stationIndex;
            usingCustomStream_ = false;
        } else if (stationIndex >= 0) {
            usingCustomStream_ = false;
        }
        lastStartFailed_ = false;
        pendingAction_ = PendingAction::PLAY;
    }

    void requestPlayCustom(const String& url, const String& title, const String& subtitle = "Direct Stream") {
        String cleanUrl = url;
        cleanUrl.trim();
        if (!cleanUrl.startsWith("http://") && !cleanUrl.startsWith("https://")) {
            return;
        }
        customUrl_ = cleanUrl;
        customTitle_ = title.length() ? title : "Custom Audio";
        customSubtitle_ = subtitle.length() ? subtitle : "Direct Stream";
        usingCustomStream_ = true;
        lastStartFailed_ = false;
        pendingAction_ = PendingAction::PLAY;
    }

    void requestStop() {
        lastStartFailed_ = false;
        pendingAction_ = PendingAction::STOP;
    }

    void requestNext() {
        if (cfgMgr_->cfg.stations.empty()) return;
        usingCustomStream_ = false;
        cfgMgr_->cfg.currentStation = (cfgMgr_->cfg.currentStation + 1) % static_cast<int>(cfgMgr_->cfg.stations.size());
        pendingAction_ = PendingAction::PLAY;
    }

    void requestPrev() {
        if (cfgMgr_->cfg.stations.empty()) return;
        usingCustomStream_ = false;
        const int n = static_cast<int>(cfgMgr_->cfg.stations.size());
        cfgMgr_->cfg.currentStation = (cfgMgr_->cfg.currentStation - 1 + n) % n;
        pendingAction_ = PendingAction::PLAY;
    }

    void setVolume(int volPct) {
        volPct = constrain(volPct, 0, 100);
        cfgMgr_->cfg.volume = volPct;
        if (audioOut_) {
            audioOut_->SetGain(volumeToGain(volPct));
        }
    }

    void refreshRelayPolarity() {
        setRelay(relayActive_);
    }

    // Immediate synchronous stop (used before OTA or Adhan Auto-Pause)
    void stopNow() {
        pendingAction_ = PendingAction::NONE;
        wantPlaying_ = false;
        lastStartFailed_ = false;
        cleanupPipeline();
        setRelay(false);
    }

    void loop() {
        // Handle deferred play/stop commands outside HTTP response handlers
        if (pendingAction_ == PendingAction::STOP) {
            pendingAction_ = PendingAction::NONE;
            wantPlaying_ = false;
            lastStartFailed_ = false;
            cleanupPipeline();
            setRelay(false);
            return;
        }

        if (pendingAction_ == PendingAction::PLAY) {
            pendingAction_ = PendingAction::NONE;
            wantPlaying_ = true;
            startCurrentStation();
            return;
        }

        if (!wantPlaying_) {
            return;
        }

        if (WiFi.status() != WL_CONNECTED) {
            cleanupPipeline();
            setRelay(false);
            return;
        }

        if (mp3_ && mp3_->isRunning()) {
            if (!mp3_->loop()) {
                const bool reachedFiniteEof = netStream_ && netStream_->getSize() > 0 &&
                                              netStream_->getPos() >= netStream_->getSize();
                const bool customFinished = usingCustomStream_ && netStream_ &&
                                            netStream_->getPos() > 65536 &&
                                            (millis() - streamStartMs_ > 10000);
                if (reachedFiniteEof || customFinished) {
                    Serial.printf("[Audio] Track finished cleanly (%lu bytes).\n",
                                  static_cast<unsigned long>(netStream_ ? netStream_->getPos() : 0));
                    wantPlaying_ = false;
                    cleanupPipeline();
                    setRelay(false);
                } else {
                    Serial.println("[Audio] Stream ended or dropped; scheduling reconnect...");
                    cleanupPipeline();
                    setRelay(false);
                    lastReconnectAttemptMs_ = millis();
                }
            }
        } else {
            if (millis() - lastReconnectAttemptMs_ >= 4000) {
                lastReconnectAttemptMs_ = millis();
                startCurrentStation();
            }
        }
    }

    bool isPlaying() const { return wantPlaying_ && mp3_ && mp3_->isRunning(); }
    bool isBuffering() const { return wantPlaying_ && (!mp3_ || !mp3_->isRunning()); }
    bool isRelayOn() const { return relayActive_; }
    bool isCustomStream() const { return usingCustomStream_; }
    uint32_t bufferFillBytes() const { return audioBuffer_ ? audioBuffer_->getFillLevel() : 0; }
    int bufferFillPct() const {
        return audioBuffer_ ? static_cast<int>((audioBuffer_->getFillLevel() * 100UL) / AUDIO_RING_BUFFER_BYTES) : 0;
    }

    String currentTitle() const {
        if (usingCustomStream_ && customTitle_.length() > 0) {
            return customTitle_;
        }
        if (cfgMgr_ && !cfgMgr_->cfg.stations.empty()) {
            const int idx = constrain(cfgMgr_->cfg.currentStation, 0,
                                      static_cast<int>(cfgMgr_->cfg.stations.size()) - 1);
            return cfgMgr_->cfg.stations[idx].name;
        }
        return "No Station";
    }

    String currentSubtitle() const {
        if (usingCustomStream_ && customSubtitle_.length() > 0) {
            return customSubtitle_;
        }
        if (cfgMgr_ && !cfgMgr_->cfg.stations.empty()) {
            const int idx = constrain(cfgMgr_->cfg.currentStation, 0,
                                      static_cast<int>(cfgMgr_->cfg.stations.size()) - 1);
            return cfgMgr_->cfg.stations[idx].subtitle;
        }
        return "";
    }

private:
    enum class PendingAction { NONE, PLAY, STOP };

    static float volumeToGain(int volPct) {
#if defined(AUDIO_MODE_I2S)
        return (static_cast<float>(volPct) / 100.0f) * 0.85f;
#else
        // 0..100% mapped cleanly to 0.00..0.85 for 1-bit delta-sigma headroom without clipping
        return (static_cast<float>(volPct) / 100.0f) * 0.85f;
#endif
    }

    void setRelay(bool on) {
        relayActive_ = on;
        const bool activeLow = cfgMgr_ ? cfgMgr_->cfg.relayActiveLow : true;
        digitalWrite(PIN_RELAY, (on ^ activeLow) ? HIGH : LOW);
    }

    void setLedState(LedState st) {
        if (st == lastLedState_) return;
        lastLedState_ = st;
#if defined(BOARD_WS2812_LED)
        uint8_t r = 0, g = 0, b = 0;
        switch (st) {
            case LedState::CONNECTING:
            case LedState::BUFFERING:      r = RGB_BRIGHT; g = RGB_BRIGHT; break;  // Yellow
            case LedState::IDLE:           b = RGB_BRIGHT; break;                  // Blue
            case LedState::PLAYING:        g = RGB_BRIGHT; break;                  // Green
            case LedState::ERROR_OR_ADHAN: r = RGB_BRIGHT; break;                  // Red
            default: break;
        }
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
        rgbLedWrite(PIN_STATUS_LED, r, g, b);
#else
        neopixelWrite(PIN_STATUS_LED, r, g, b);
#endif
#else
        // Active-LOW blue LED on ESP32-C3 Super Mini
        digitalWrite(PIN_STATUS_LED, (st == LedState::PLAYING) ? LOW : HIGH);
#endif
    }

    void cleanupPipeline() {
        if (mp3_) {
            if (mp3_->isRunning()) mp3_->stop();
            delete mp3_;
            mp3_ = nullptr;
        }
        if (audioBuffer_) {
            audioBuffer_->close();
            delete audioBuffer_;
            audioBuffer_ = nullptr;
        }
        if (netStream_) {
            netStream_->close();
            delete netStream_;
            netStream_ = nullptr;
        }
        if (audioOut_) {
            audioOut_->stop();
            delete audioOut_;
            audioOut_ = nullptr;
        }
    }

    bool startCurrentStation() {
        cleanupPipeline();
        if (!cfgMgr_ || WiFi.status() != WL_CONNECTED) {
            setRelay(false);
            return false;
        }

        String targetUrl;
        String targetName;
        if (usingCustomStream_ && customUrl_.length() > 0) {
            targetUrl = customUrl_;
            targetName = customTitle_;
            Serial.printf("[Audio] Starting CUSTOM \"%s\" -> %s\n", targetName.c_str(), targetUrl.c_str());
        } else {
            if (cfgMgr_->cfg.stations.empty()) {
                setRelay(false);
                return false;
            }
            const int idx = constrain(cfgMgr_->cfg.currentStation, 0, static_cast<int>(cfgMgr_->cfg.stations.size()) - 1);
            const Station& st = cfgMgr_->cfg.stations[idx];
            targetUrl = st.url;
            targetName = st.name;
            Serial.printf("[Audio] Starting #%d \"%s\" -> %s\n", idx, targetName.c_str(), targetUrl.c_str());
        }

        setLedState(LedState::BUFFERING);

        netStream_ = new AudioFileSourceHTTPSStream();
        if (!netStream_->open(targetUrl.c_str())) {
            Serial.println("[Audio] Failed to open stream URL!");
            cleanupPipeline();
            setRelay(false);
            lastStartFailed_ = true;
            lastReconnectAttemptMs_ = millis();
            return false;
        }

        audioBuffer_ = new AudioFileSourceBuffer(netStream_, AUDIO_RING_BUFFER_BYTES);

#if defined(AUDIO_MODE_I2S)
        audioOut_ = new AudioOutputI2S();
        audioOut_->SetPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DIN);
        audioOut_->SetChannels(2);
        audioOut_->SetGain(volumeToGain(cfgMgr_->cfg.volume));
#else
        audioOut_ = new AudioOutputI2SNoDACNonBlocking(PIN_NODAC_OUT);
        audioOut_->SetBuffers(6, 1024);
        audioOut_->SetOversampling(NODAC_OVERSAMP);
        audioOut_->SetGain(volumeToGain(cfgMgr_->cfg.volume));
#endif

        mp3_ = new AudioGeneratorMP3();
        if (!mp3_->begin(audioBuffer_, audioOut_)) {
            Serial.println("[Audio] mp3->begin() failed!");
            cleanupPipeline();
            setRelay(false);
            lastStartFailed_ = true;
            lastReconnectAttemptMs_ = millis();
            return false;
        }

        // Prime the ring buffer immediately so playback starts smoothly and telemetry reports accurate fill %
        if (mp3_->isRunning()) {
            mp3_->loop();
            const unsigned long primeStart = millis();
            while (mp3_->isRunning() && bufferFillPct() < 55 && (millis() - primeStart < 600)) {
                audioBuffer_->loop();
                delay(10);
            }
        }

        streamStartMs_ = millis();
        lastStartFailed_ = false;
        setRelay(true);
        setLedState(LedState::PLAYING);
        Serial.printf("[Audio] Playing \"%s\" | Buf=%d%% | Vol=%d%% | Relay=ON | FreeHeap=%lu B\n",
                      targetName.c_str(), bufferFillPct(), cfgMgr_->cfg.volume,
                      static_cast<unsigned long>(ESP.getFreeHeap()));
        return true;
    }

    ConfigManager* cfgMgr_ = nullptr;
    AudioFileSourceHTTPSStream* netStream_ = nullptr;
    AudioFileSourceBuffer* audioBuffer_ = nullptr;
    AudioGeneratorMP3* mp3_ = nullptr;
#if defined(AUDIO_MODE_I2S)
    AudioOutputI2S* audioOut_ = nullptr;
#else
    AudioOutputI2SNoDACNonBlocking* audioOut_ = nullptr;
#endif

    PendingAction pendingAction_ = PendingAction::NONE;
    LedState lastLedState_ = LedState::UNKNOWN;
    bool wantPlaying_ = false;
    bool relayActive_ = false;
    bool lastStartFailed_ = false;
    unsigned long lastReconnectAttemptMs_ = 0;

    bool usingCustomStream_ = false;
    String customUrl_;
    String customTitle_;
    String customSubtitle_;
    unsigned long streamStartMs_ = 0;
};
