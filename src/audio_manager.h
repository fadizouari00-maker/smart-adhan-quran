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
#include "surah_names.h"

// Hardware Pins
constexpr int PIN_STATUS_LED = 8;   // Super Mini: active-LOW Blue LED | DevKitM-1: WS2812 RGB LED
constexpr uint8_t RGB_BRIGHT = 32;

#if defined(AUDIO_MODE_I2S)
constexpr int PIN_I2S_BCLK   = 0;
constexpr int PIN_I2S_LRC    = 1;
constexpr int PIN_I2S_DIN    = 10;
#else
constexpr int PIN_NODAC_OUT  = 10;  // 64x Delta-Sigma audio out -> RCA center
constexpr int NODAC_OVERSAMP = 64;  // 2.8224 MHz @ 44.1 kHz
#endif

constexpr int AUDIO_RING_BUFFER_BYTES = 16384;  // 16 KB (~1.0s @ 128 kbps) — optimal sweet spot preserving 26-36 KB lwIP RX heap headroom

// ============================================================================
// Lightweight HTTP / HTTPS AudioFileSource (HTTP/1.0 unchunked + redirect + Range resume)
// ============================================================================
class AudioFileSourceHTTPSStream : public AudioFileSource {
public:
    AudioFileSourceHTTPSStream() = default;
    ~AudioFileSourceHTTPSStream() override { close(); }

    bool open(const char* url) override {
        return openAt(url, 0);
    }

    bool openAt(const char* url, uint32_t resumePos) {
        close();
        pos_ = 0;
        size_ = 0;
        open_ = false;
        isHttps_ = false;

        String currentUrl = url;
        const char* collectHeaders[] = {"Location", "Content-Type", "Content-Range", "Accept-Ranges"};
        bool useHttp11 = false;

        for (int hop = 0; hop < 8; ++hop) {
            const bool isHttps = currentUrl.startsWith("https://");
            http_.end();
            http_.useHTTP10(!useHttp11);  // HTTP/1.0 avoids chunked MP3 corruption; auto-upgrades to HTTP/1.1 on HTTP 426 (e.g. cdn.aladhan.com)
            http_.setConnectTimeout(15000);
            http_.setTimeout(15000);
            http_.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
            http_.collectHeaders(collectHeaders, 4);

            bool begun = false;
            if (isHttps) {
                secureClient_.setInsecure();
                secureClient_.setTimeout(15);
                secureClient_.setNoDelay(true);
                begun = http_.begin(secureClient_, currentUrl);
            } else {
                plainClient_.setTimeout(15);
                plainClient_.setNoDelay(true);
                begun = http_.begin(plainClient_, currentUrl);
            }

            if (!begun) {
                Serial.printf("[AudioHTTP] begin() failed: %s\n", currentUrl.c_str());
                return false;
            }

            http_.addHeader("User-Agent", "SmartAdhan-ESP32/1.2");
            http_.addHeader("Icy-MetaData", "0");
            if (resumePos > 0) {
                http_.addHeader("Range", String("bytes=") + String(resumePos) + "-");
            }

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

            if (code == 426 && !useHttp11) {
                Serial.printf("[AudioHTTP] Server returned HTTP 426 Upgrade Required — retrying with HTTP/1.1: %s\n", currentUrl.c_str());
                http_.end();
                useHttp11 = true;
                continue;
            }

            if (code == HTTP_CODE_OK || code == HTTP_CODE_PARTIAL_CONTENT) {
                const int len = http_.getSize();
                const String contentRange = http_.header("Content-Range");
                if (code == HTTP_CODE_PARTIAL_CONTENT && resumePos > 0) {
                    pos_ = resumePos;
                    // Prefer exact total length from Content-Range: bytes START-END/TOTAL
                    uint32_t totalFromHeader = 0;
                    const int slashIdx = contentRange.indexOf('/');
                    if (slashIdx > 0) {
                        const String totStr = contentRange.substring(slashIdx + 1);
                        if (totStr != "*") {
                            totalFromHeader = static_cast<uint32_t>(strtoul(totStr.c_str(), nullptr, 10));
                        }
                    }
                    if (totalFromHeader > 0) {
                        size_ = totalFromHeader;
                    } else {
                        size_ = (len > 0) ? (resumePos + static_cast<uint32_t>(len)) : 0;
                    }
                    Serial.printf("[AudioHTTP] Resumed via HTTP 206 at byte %lu / %lu (CR=%s)\n",
                                  static_cast<unsigned long>(pos_),
                                  static_cast<unsigned long>(size_),
                                  contentRange.length() ? contentRange.c_str() : "<none>");
                } else {
                    pos_ = 0;
                    size_ = (len > 0) ? static_cast<uint32_t>(len) : 0;
                }
                open_ = true;
                isHttps_ = isHttps;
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
        isHttps_ = false;
        return true;
    }

    bool isOpen() override { return open_ && http_.connected(); }
    bool isHttps() const { return open_ && isHttps_; }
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
            // Balanced 4s stall cap over Tunisia HTTPS so Cloudflare bursts don't abort streams prematurely
            // (normal AudioFileSourceBuffer loop reads stay strictly non-blocking).
            const unsigned long waitStart = millis();
            while (avail == 0 && http_.connected() && (millis() - waitStart < 4000)) {
                delay(2);
                avail = stream->available();
            }
        }
        if (avail <= 0) return 0;

        const uint32_t maxChunk = nonBlock ? 4096U : len;
        const uint32_t toRead = min(len, min(maxChunk, static_cast<uint32_t>(avail)));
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
    bool isHttps_ = false;
};

#if defined(AUDIO_MODE_I2S)
#include <driver/i2s_std.h>
#include <math.h>
// Anti-glitch batched I2S output for ESP32-C3 + MAX98357A:
// - Sets auto_clear=true so DMA outputs silence instead of looping stale audio on any underrun
// - Batches 64 stereo frames (256 B) per i2s_channel_write() (64x fewer ESP-IDF driver calls)
// - Uses 12 x 1024 B DMA descriptors (~70 ms hardware buffer @ 44.1 kHz)
// - Pure integer Q8 gain + C1-smooth quadratic soft-limiter (zero float/tanh/div per sample!)
// - Mono streams drive both L and R equally so MAX98357A (L+R)/2 mixer loses 0 dB
class AudioOutputI2SClean : public AudioOutputI2S {
public:
    static constexpr size_t BATCH_FRAMES = 64;

    void setVolumeAndBoost(int volPct, float boost) {
        volPct = constrain(volPct, 0, 100);
        if (boost < 1.0f) boost = 1.0f;
        if (boost > 2.0f) boost = 2.0f;
        // Map UI boost selector (1.0 / 1.5 / 2.0) to RMS boost (1.0x / 1.35x / 1.65x)
        // with full 1.0x peak DAC ceiling (PEAK_CEIL=32767) and smooth quadratic soft-limiter.
        const float effBoost = (boost >= 1.8f) ? 1.65f : ((boost >= 1.25f) ? 1.35f : 1.0f);
        boostQ8_ = static_cast<int32_t>(effBoost * 256.0f + 0.5f);
        // Base 100% = 1.0x (256/256) full-scale output (decoupled cap + 100k GAIN->GND power rail)
        const int32_t baseQ8 = (volPct * 256 + 50) / 100;
        totalGainQ8_ = (baseQ8 * boostQ8_ + 128) >> 8;
    }

    bool begin() override {
        batchCount_ = 0;
        pendingOffsetBytes_ = 0;
        rampFrames_ = 0;
        if (i2sOn) return true;

        i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
        chan_cfg.dma_desc_num = _buffers;
        chan_cfg.dma_frame_num = _bufferWords;
        chan_cfg.auto_clear = true;
        if (i2s_new_channel(&chan_cfg, &_tx_handle, nullptr) != ESP_OK) {
            return false;
        }

        i2s_std_config_t std_cfg = {
            .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(static_cast<uint32_t>(hertz ? hertz : 44100)),
            .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
            .gpio_cfg = {
                .mclk = mclkPin < 0 ? I2S_GPIO_UNUSED : static_cast<gpio_num_t>(mclkPin),
                .bclk = bclkPin < 0 ? I2S_GPIO_UNUSED : static_cast<gpio_num_t>(bclkPin),
                .ws   = wclkPin < 0 ? I2S_GPIO_UNUSED : static_cast<gpio_num_t>(wclkPin),
                .dout = static_cast<gpio_num_t>(doutPin),
                .din  = I2S_GPIO_UNUSED,
                .invert_flags = { false, false, false },
            },
        };
        if (i2s_channel_init_std_mode(_tx_handle, &std_cfg) != ESP_OK) {
            i2s_del_channel(_tx_handle);
            return false;
        }

        uint32_t zeros[32] = {0};
        size_t written = 0;
        do {
            i2s_channel_preload_data(_tx_handle, zeros, sizeof(zeros), &written);
        } while (written > 0);

        i2sOn = (i2s_channel_enable(_tx_handle) == ESP_OK);
        return i2sOn;
    }

    bool ConsumeSample(int16_t sample[2]) override {
        if (!i2sOn) return false;

        // If previous 64-frame batch is still waiting for DMA space, flush first;
        // if DMA is full, reject THIS new sample cleanly (caller retries it next tick — zero duplicates).
        if (pendingOffsetBytes_ > 0 || batchCount_ >= BATCH_FRAMES) {
            if (!flushBatch()) return false;
        }

        int16_t ms[2] = { sample[0], sample[1] };
        MakeSampleStereo16(ms);  // Mono (channels==1) drives both L and R equally -> 0 dB loss in MAX98357A (L+R)/2 mixer
        if (this->mono) {
            const int32_t ttl = static_cast<int32_t>(ms[LEFTCHANNEL]) + static_cast<int32_t>(ms[RIGHTCHANNEL]);
            ms[LEFTCHANNEL] = ms[RIGHTCHANNEL] = static_cast<int16_t>(ttl >> 1);
        }

        int32_t g = totalGainQ8_;
        // Smooth ~250 ms soft-start ramp (11008 frames @ 44.1 kHz) prevents speaker current inrush brownouts right after TLS handshake
        if (rampFrames_ < SOFT_RAMP_FRAMES) {
            const int32_t rampQ8 = static_cast<int32_t>((rampFrames_ * 256U) / SOFT_RAMP_FRAMES);
            g = (g * rampQ8) >> 8;
            ++rampFrames_;
        }
        const bool useSoft = (boostQ8_ > 256);
        uint16_t l, r;
        if (ms[LEFTCHANNEL] == ms[RIGHTCHANNEL]) {
            // Fast path for mono Quran/Adhan/YouTube streams: compute soft-limiter once!
            const int32_t scaled = (static_cast<int32_t>(ms[LEFTCHANNEL]) * g) >> 8;
            l = r = static_cast<uint16_t>(useSoft ? softLimitSample(scaled) : clamp16(scaled));
        } else {
            const int32_t sl = (static_cast<int32_t>(ms[LEFTCHANNEL]) * g) >> 8;
            const int32_t sr = (static_cast<int32_t>(ms[RIGHTCHANNEL]) * g) >> 8;
            l = static_cast<uint16_t>(useSoft ? softLimitSample(sl) : clamp16(sl));
            r = static_cast<uint16_t>(useSoft ? softLimitSample(sr) : clamp16(sr));
        }
        batchWords_[batchCount_++] = (static_cast<uint32_t>(r) << 16) | l;

        if (batchCount_ >= BATCH_FRAMES) {
            flushBatch();
        }
        return true;
    }

    bool SetRate(int hz) override {
        if (hz <= 0 || hertz == hz) return true;
        // Flush/drop any stale batched frames at the old sample rate before reconfiguring I2S clock
        batchCount_ = 0;
        pendingOffsetBytes_ = 0;
        Serial.printf("[AudioI2S] Sample rate %d -> %d Hz\n", hertz, hz);
        return AudioOutputI2S::SetRate(hz);
    }

    bool stop() override {
        batchCount_ = 0;
        pendingOffsetBytes_ = 0;
        return AudioOutputI2S::stop();
    }

private:
    static constexpr int32_t PEAK_CEIL = 32767;        // 1.0x full DAC scale (capacitor + 100k GAIN->GND rail)
    static constexpr uint32_t SOFT_RAMP_FRAMES = 11008; // ~250 ms gentle ramp-in at stream start

    static inline int16_t clamp16(int32_t x) {
        if (x > PEAK_CEIL) return static_cast<int16_t>(PEAK_CEIL);
        if (x < -PEAK_CEIL) return static_cast<int16_t>(-PEAK_CEIL);
        return static_cast<int16_t>(x);
    }

    // Pure integer C1-smooth quadratic soft-limiter (zero float, zero division):
    // - Transparent linear below knee (|x| <= 16384 = -6 dBFS)
    // - Smooth soft-knee saturation for 16384 < |x| < 49152 (y = 16384 + d - d^2/65536, slope 1->0)
    // - Smoothly kisses +-32767 at |x| = 49152 (+3.5 dBFS) without harsh digital hard-clipping
    static inline int16_t softLimitSample(int32_t x) {
        const int32_t ax = (x < 0) ? -x : x;
        if (ax <= 16384) {
            return static_cast<int16_t>(x);
        }
        int32_t out;
        if (ax >= 49152) {
            out = PEAK_CEIL;
        } else {
            const uint32_t d = static_cast<uint32_t>(ax - 16384);  // 0..32767
            out = 16384 + static_cast<int32_t>(d) - static_cast<int32_t>((d * d) >> 16);
            if (out > PEAK_CEIL) out = PEAK_CEIL;
        }
        return static_cast<int16_t>((x < 0) ? -out : out);
    }

    bool flushBatch() {
        const size_t totalBytes = batchCount_ * sizeof(uint32_t);
        if (pendingOffsetBytes_ >= totalBytes) {
            batchCount_ = 0;
            pendingOffsetBytes_ = 0;
            return true;
        }

        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(batchWords_) + pendingOffsetBytes_;
        const size_t remaining = totalBytes - pendingOffsetBytes_;
        size_t written = 0;
        i2s_channel_write(_tx_handle, ptr, remaining, &written, 0);
        pendingOffsetBytes_ += written;

        if (pendingOffsetBytes_ >= totalBytes) {
            batchCount_ = 0;
            pendingOffsetBytes_ = 0;
            return true;
        }
        return false;
    }

    uint32_t batchWords_[BATCH_FRAMES] = {0};
    size_t batchCount_ = 0;
    size_t pendingOffsetBytes_ = 0;
    uint32_t rampFrames_ = 0;
    int32_t boostQ8_ = 256;      // Default 1.0x
    int32_t totalGainQ8_ = 128;  // Default 50% * 1.0x
};
#elif defined(AUDIO_MODE_NODAC)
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
// AudioManager — owns MP3 playback (I2S MAX98357A / NoDAC) and Status LED (GPIO 8)
// ============================================================================
class AudioManager {
public:
    void begin(ConfigManager* cfgMgr) {
        cfgMgr_ = cfgMgr;
        if (!cmdMutex_) {
            cmdMutex_ = xSemaphoreCreateMutex();
        }
#if !defined(BOARD_WS2812_LED)
        pinMode(PIN_STATUS_LED, OUTPUT);
#endif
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
        return "I2S DAC (BCLK=0, LRC=1, DIN=10)";
#else
        return "I2SNoDAC 64x (GPIO 10 -> RCA)";
#endif
    }

    // Thread-safe non-blocking commands (safe to call from WebServer or CloudSync FreeRTOS task!)
    void requestPlay(int stationIndex = -1) {
        lockCmd();
        cancelAdhanLocked();
        if (stationIndex < 0 && paused_ && pausedUrl_.length() > 8) {
            // Resume exactly where we paused instead of restarting from 00:00!
            restorePausedLocked();
            pendingAction_ = PendingAction::PLAY;
            unlockCmd();
            return;
        }
        clearPausedLocked();
        if (stationIndex >= 0 && stationIndex < static_cast<int>(cfgMgr_->cfg.stations.size())) {
            cfgMgr_->cfg.currentStation = stationIndex;
            usingCustomStream_ = false;
        } else if (stationIndex >= 0) {
            usingCustomStream_ = false;
        }
        durationHintSec_ = 0;
        measuredBytesPerSec_ = 0;
        lastKnownFileSize_ = 0;
        liveStartMs_ = 0;
        prematureReconnects_ = 0;
        resumePosBytes_ = 0;
        lastStartFailed_ = false;
        pendingAction_ = PendingAction::PLAY;
        unlockCmd();
    }

    void requestPlayCustom(const String& url, const String& title, const String& subtitle = "Direct Stream", int durationHintSec = 0) {
        String cleanUrl = url;
        cleanUrl.trim();
        if (!cleanUrl.startsWith("http://") && !cleanUrl.startsWith("https://")) {
            return;
        }
        lockCmd();
        cancelAdhanLocked();
        clearPausedLocked();
        customUrl_ = cleanUrl;
        customTitle_ = title.length() ? title : "Custom Audio";
        customSubtitle_ = subtitle.length() ? subtitle : "Direct Stream";
        durationHintSec_ = (durationHintSec > 0) ? static_cast<uint32_t>(durationHintSec) : 0;
        measuredBytesPerSec_ = 0;
        lastKnownFileSize_ = 0;
        liveStartMs_ = 0;
        usingCustomStream_ = true;
        prematureReconnects_ = 0;
        resumePosBytes_ = 0;
        lastStartFailed_ = false;
        pendingAction_ = PendingAction::PLAY;
        unlockCmd();
    }

    // Thread-safe non-blocking pause command: actual byte-offset capture happens atomically
    // on the audio owner thread (loop()) so we NEVER capture 0 or tear down mid-read!
    void requestPause() {
        lockCmd();
        pendingAction_ = PendingAction::PAUSE;
        unlockCmd();
    }

    void requestResume() {
        lockCmd();
        cancelAdhanLocked();
        if (paused_ && pausedUrl_.length() > 8) {
            restorePausedLocked();
            pendingAction_ = PendingAction::PLAY;
            unlockCmd();
            return;
        }
        unlockCmd();
        requestPlay(-1);
    }

    // Built-In Adhan Player trigger (saves current Quran playback & restores after Adhan EOF)
    void requestPlayAdhan(const String& url, const String& prayerName, int adhanVol, bool allowResume) {
        String cleanUrl = url;
        cleanUrl.trim();
        if (!cleanUrl.startsWith("http://") && !cleanUrl.startsWith("https://")) {
            Serial.println("[Adhan] Ignored requestPlayAdhan (invalid URL)");
            return;
        }
        lockCmd();
        pendingAdhanUrl_ = cleanUrl;
        pendingAdhanPrayer_ = prayerName.length() ? prayerName : "Adhan";
        pendingAdhanVol_ = constrain(adhanVol, 0, 100);
        pendingAdhanResume_ = allowResume;
        pendingAction_ = PendingAction::PLAY_ADHAN;
        unlockCmd();
    }

    void requestSeek(int seekSec, int seekPct = -1) {
        if (fileSizeBytes() == 0) {
            Serial.println("[Audio] Ignored seek (current stream is live / unknown size)");
            return;
        }
        lockCmd();
        pendingSeekSec_ = seekSec;
        pendingSeekPct_ = seekPct;
        pendingAction_ = PendingAction::SEEK;
        unlockCmd();
    }

    void requestStop() {
        lockCmd();
        cancelAdhanLocked();
        clearPausedLocked();
        durationHintSec_ = 0;
        measuredBytesPerSec_ = 0;
        lastKnownFileSize_ = 0;
        liveStartMs_ = 0;
        prematureReconnects_ = 0;
        resumePosBytes_ = 0;
        lastStartFailed_ = false;
        pendingAction_ = PendingAction::STOP;
        unlockCmd();
    }

    // Play a pure 440 Hz I2S hardware test tone (no Wi-Fi/CloudSync) to isolate MAX98357A wiring/power
    void requestTestTone(int durationSec = 5) {
        lockCmd();
        testToneSec_ = constrain(durationSec, 1, 10);
        pendingAction_ = PendingAction::TEST_TONE;
        unlockCmd();
    }

    // Aggressively top up both the 12 KB MP3 ring buffer and I2S DMA buffer
    void serviceBurst(int maxLoops = 12) {
        (void)maxLoops;
        // Audio runs on high-priority loopTask; background CloudSync task does not need to drive MP3 decode
    }

    void requestNext() {
        lockCmd();
        pendingAction_ = PendingAction::NEXT;
        unlockCmd();
    }

    void requestPrev() {
        lockCmd();
        pendingAction_ = PendingAction::PREV;
        unlockCmd();
    }

    void setVolume(int volPct) {
        volPct = constrain(volPct, 0, 100);
        lockCmd();
        if (adhanPlaying_) {
            activeVolumeOverride_ = volPct;
        } else {
            cfgMgr_->cfg.volume = volPct;
        }
        pendingVolume_ = volPct;
        unlockCmd();
    }

    void setVolumeBoost(float boost) {
        if (boost < 1.0f) boost = 1.0f;
        if (boost > 2.0f) boost = 2.0f;
        lockCmd();
        if (cfgMgr_) cfgMgr_->cfg.volumeBoost = boost;
        pendingBoost_ = boost;
        unlockCmd();
    }

    // Immediate synchronous stop (used before OTA or Adhan Auto-Pause)
    void stopNow() {
        lockCmd();
        cancelAdhanLocked();
        clearPausedLocked();
        pendingAction_ = PendingAction::NONE;
        unlockCmd();
        wantPlaying_ = false;
        lastStartFailed_ = false;
        cleanupPipeline();
    }

    void loop() {
        // Apply deferred volume / boost changes on the audio owner thread
        int applyVol = -1;
        float applyBoost = -1.0f;
        PendingAction action = PendingAction::NONE;
        int seekSec = -1, seekPct = -1, toneSec = 5;
        lockCmd();
        applyVol = pendingVolume_;
        pendingVolume_ = -1;
        applyBoost = pendingBoost_;
        pendingBoost_ = -1.0f;
        action = pendingAction_;
        pendingAction_ = PendingAction::NONE;
        seekSec = pendingSeekSec_;
        seekPct = pendingSeekPct_;
        toneSec = testToneSec_;
        unlockCmd();

        if ((applyVol >= 0 || applyBoost > 0.0f) && audioOut_) {
            const int v = (applyVol >= 0) ? applyVol : effectiveVolume();
            const float b = (applyBoost > 0.0f) ? applyBoost : effectiveBoost();
#if defined(AUDIO_MODE_I2S)
            audioOut_->setVolumeAndBoost(v, b);
#else
            audioOut_->SetGain(volumeToGain(v));
            (void)b;
#endif
        }

        // Handle deferred play/pause/stop commands outside HTTP response handlers
        if (action == PendingAction::STOP) {
            wantPlaying_ = false;
            lastStartFailed_ = false;
            cleanupPipeline();
            return;
        }

        if (action == PendingAction::PAUSE) {
            // Capture exact decoded byte position & timeline atomically on the audio owner thread
            const uint32_t sz = fileSizeBytes();
            if (!adhanPlaying_ && wantPlaying_ && sz > 0) {
                const uint32_t decPos = decodedPosBytes();
                const uint32_t dur = durationSec();
                const uint32_t el = elapsedSec();
                lockCmd();
                paused_ = true;
                pausedIsCustom_ = usingCustomStream_;
                pausedStationIdx_ = cfgMgr_ ? cfgMgr_->cfg.currentStation : 0;
                pausedUrl_ = usingCustomStream_ ? customUrl_ : activeUrl_;
                pausedTitle_ = currentTitleLocked();
                pausedSubtitle_ = currentSubtitleLocked();
                // Align slightly back if needed, clamped cleanly to [0, sz - 1024]
                pausedBytePos_ = (sz > 1024 && decPos >= sz) ? (sz - 1024) : decPos;
                pausedFileSize_ = sz;
                pausedDurationSec_ = dur;
                pausedElapsedSec_ = min(el, dur);
                unlockCmd();
                Serial.printf("[Audio] Paused \"%s\" at %lus / %lus (byte %lu / %lu, buf=%lu B)\n",
                              pausedTitle_.c_str(),
                              static_cast<unsigned long>(pausedElapsedSec_),
                              static_cast<unsigned long>(pausedDurationSec_),
                              static_cast<unsigned long>(pausedBytePos_),
                              static_cast<unsigned long>(pausedFileSize_),
                              static_cast<unsigned long>(bufferFillBytes()));
                wantPlaying_ = false;
                lastStartFailed_ = false;
                cleanupPipeline();
                setLedState(LedState::IDLE);
            } else {
                // Live radio or Adhan -> clean stop (never stick stale paused_ state)
                lockCmd();
                cancelAdhanLocked();
                clearPausedLocked();
                unlockCmd();
                durationHintSec_ = 0;
                measuredBytesPerSec_ = 0;
                lastKnownFileSize_ = 0;
                liveStartMs_ = 0;
                prematureReconnects_ = 0;
                resumePosBytes_ = 0;
                wantPlaying_ = false;
                lastStartFailed_ = false;
                cleanupPipeline();
                setLedState(LedState::IDLE);
            }
            return;
        }

        if (action == PendingAction::NEXT || action == PendingAction::PREV) {
            stepTrack(action == PendingAction::NEXT ? 1 : -1);
            return;
        }

        if (action == PendingAction::TEST_TONE) {
            wantPlaying_ = false;
            cleanupPipeline();
            runPureI2sToneTest(toneSec);
            return;
        }

        if (action == PendingAction::PLAY_ADHAN) {
            String adhanUrl, prayerName;
            int adhanVol = 80;
            bool allowResume = true;
            lockCmd();
            adhanUrl = pendingAdhanUrl_;
            prayerName = pendingAdhanPrayer_;
            adhanVol = pendingAdhanVol_;
            allowResume = pendingAdhanResume_;
            clearPausedLocked();
            unlockCmd();

            // Save previous Quran playback state (only if not already playing an Adhan)
            if (!adhanPlaying_) {
                savedBeforeAdhan_.valid = true;
                savedBeforeAdhan_.wasPlaying = wantPlaying_ && (isPlaying() || isBuffering());
                savedBeforeAdhan_.isCustom = usingCustomStream_;
                savedBeforeAdhan_.stationIdx = cfgMgr_ ? cfgMgr_->cfg.currentStation : 0;
                savedBeforeAdhan_.customUrl = customUrl_;
                savedBeforeAdhan_.customTitle = customTitle_;
                savedBeforeAdhan_.customSubtitle = customSubtitle_;
                savedBeforeAdhan_.durationSec = durationHintSec_;
                savedBeforeAdhan_.resumePosBytes = (fileSizeBytes() > 0) ? decodedPosBytes() : 0;
            }

            adhanPlaying_ = true;
            adhanPrayerName_ = prayerName;
            adhanResumeAllowed_ = allowResume;
            activeVolumeOverride_ = adhanVol;
            adhanOriginalUrl_ = adhanUrl;
            adhanStartRetries_ = 0;

            // Fast-path: cdn.aladhan.com supports plain HTTP (0 KB TLS RAM, prevents dual-TLS heap spikes!).
            // If HTTP ever fails, retry automatically falls back to the original HTTPS URL and default Makkah Adhan.
            String playUrl = adhanUrl;
            if (playUrl.startsWith("https://cdn.aladhan.com/")) {
                playUrl = String("http://") + playUrl.substring(8);
            }

            usingCustomStream_ = true;
            customUrl_ = playUrl;
            customTitle_ = String("Adhan • ") + prayerName;
            customSubtitle_ = "Built-In Adhan";
            durationHintSec_ = 0;
            measuredBytesPerSec_ = 0;
            lastKnownFileSize_ = 0;
            liveStartMs_ = 0;
            prematureReconnects_ = 0;
            resumePosBytes_ = 0;
            lastStartFailed_ = false;
            wantPlaying_ = true;

            Serial.printf("[Adhan] Playing %s Adhan (vol=%d%%, resumeAfter=%s, savedWasPlaying=%s, savedPos=%lu B, url=%s)\n",
                          prayerName.c_str(), adhanVol,
                          allowResume ? "YES" : "NO",
                          savedBeforeAdhan_.wasPlaying ? "YES" : "NO",
                          static_cast<unsigned long>(savedBeforeAdhan_.resumePosBytes),
                          playUrl.c_str());
            if (!startCurrentStation()) {
                Serial.println("[Adhan] Initial Adhan open failed — scheduling automatic retry/fallback...");
                lastReconnectAttemptMs_ = millis() - 2500;  // Retry in ~1.5s via reconnect loop (up to 3 retries!)
            }
            return;
        }

        if (action == PendingAction::PLAY) {
            wantPlaying_ = true;
            startCurrentStation();
            return;
        }

        if (action == PendingAction::SEEK) {
            const uint32_t sz = fileSizeBytes();
            if (sz > 0) {
                uint32_t targetByte = 0;
                const uint32_t dur = durationSec();
                if (seekSec >= 0 && dur > 0) {
                    const uint32_t clampedSec = min(static_cast<uint32_t>(seekSec), dur > 1 ? dur - 1 : 0);
                    targetByte = static_cast<uint32_t>((static_cast<uint64_t>(clampedSec) * sz) / dur);
                } else if (seekPct >= 0) {
                    const uint32_t clampedPct = static_cast<uint32_t>(constrain(seekPct, 0, 99));
                    targetByte = static_cast<uint32_t>((static_cast<uint64_t>(clampedPct) * sz) / 100ULL);
                }
                if (paused_ && pausedUrl_.length() > 8) {
                    lockCmd();
                    restorePausedLocked();
                    unlockCmd();
                }
                Serial.printf("[Audio] Seeking to byte %lu / %lu (sec=%d pct=%d)\n",
                              static_cast<unsigned long>(targetByte),
                              static_cast<unsigned long>(sz),
                              seekSec, seekPct);
                resumePosBytes_ = targetByte;
                prematureReconnects_ = 0;
                wantPlaying_ = true;
                startCurrentStation();
                ++seekGeneration_;
            }
            return;
        }

        if (!wantPlaying_) {
            return;
        }

        if (WiFi.status() != WL_CONNECTED) {
            cleanupPipeline();
            return;
        }

        if (mp3_ && mp3_->isRunning()) {
            // Aggressively top up the 22 KB MP3 ring buffer on every tick so buf stays pinned at 96-99%
            if (audioBuffer_) {
                for (int r = 0; r < 4 && bufferFillPct() < 96; ++r) {
                    const uint32_t before = audioBuffer_->getFillLevel();
                    audioBuffer_->loop();
                    if (audioBuffer_->getFillLevel() == before) break;
                }
            }
            if (!mp3_->loop()) {
                const uint32_t pos = netStream_ ? netStream_->getPos() : 0;
                const uint32_t sz  = netStream_ ? netStream_->getSize() : 0;
                const unsigned long playedMs = millis() - streamStartMs_;
                const bool reachedFiniteEof = (sz > 0) &&
                                              ((pos >= sz) || (pos + 8192U >= sz && playedMs >= 5000UL));

                if (reachedFiniteEof) {
                    Serial.printf("[Audio] Track finished cleanly (%lu / %lu bytes, %lus).\n",
                                  static_cast<unsigned long>(pos),
                                  static_cast<unsigned long>(sz),
                                  static_cast<unsigned long>(playedMs / 1000UL));
                    if (adhanPlaying_) {
                        finishAdhanAndResume();
                    } else {
                        handleNaturalTrackEnd();
                    }
                } else if (usingCustomStream_) {
                    // Finite cached MP3 (Content-Length > 0): up to 5 Range-resumes from exact byte offset!
                    // Unknown-size live stream (sz == 0): up to 2 automatic reconnects.
                    const int maxRetries = adhanPlaying_ ? 2 : ((sz > 0) ? 5 : 2);
                    if (prematureReconnects_ < maxRetries) {
                        ++prematureReconnects_;
                        resumePosBytes_ = (sz > 0 && pos > 0 && pos < sz) ? pos : 0;
                        Serial.printf("[Audio] Premature EOF on custom stream (%lu / %lu B); Range-resuming (#%d/%d)...\n",
                                      static_cast<unsigned long>(pos),
                                      static_cast<unsigned long>(sz),
                                      prematureReconnects_, maxRetries);
                        cleanupPipeline();
                        lastReconnectAttemptMs_ = millis() - 3200;  // Fast retry (~800ms)
                    } else {
                        Serial.printf("[Audio] Custom stream stopped after %d retries (%lu / %lu B).\n",
                                      maxRetries,
                                      static_cast<unsigned long>(pos),
                                      static_cast<unsigned long>(sz));
                        if (adhanPlaying_) {
                            finishAdhanAndResume();
                        } else {
                            wantPlaying_ = false;
                            resumePosBytes_ = 0;
                            cleanupPipeline();
                        }
                    }
                } else {
                    Serial.println("[Audio] Live radio stream dropped; scheduling reconnect...");
                    resumePosBytes_ = 0;
                    cleanupPipeline();
                    lastReconnectAttemptMs_ = millis();
                }
            } else {
                // Measure real decoded byte rate after 5s so MP3s of any bitrate (64..320 kbps) report exact duration
                if (durationHintSec_ == 0 && measuredBytesPerSec_ == 0 && netStream_ && netStream_->getSize() > 0) {
                    const unsigned long elapsedMs = millis() - streamStartMs_;
                    if (elapsedMs >= 5000) {
                        const uint32_t decPos = decodedPosBytes();
                        if (decPos > startDecodedPosBytes_ + 8192) {
                            const uint32_t bps = static_cast<uint32_t>(
                                (static_cast<uint64_t>(decPos - startDecodedPosBytes_) * 1000ULL) / elapsedMs);
                            measuredBytesPerSec_ = constrain(bps, 4000U, 40000U);
                        }
                    }
                }
                if (prematureReconnects_ > 0 && (millis() - streamStartMs_ > 25000)) {
                    // Stream stayed healthy >25s after reconnect -> allow another recovery if needed later
                    prematureReconnects_ = 0;
                }
            }
        } else {
            if (millis() - lastReconnectAttemptMs_ >= 4000) {
                lastReconnectAttemptMs_ = millis();
                if (adhanPlaying_) {
                    ++adhanStartRetries_;
                    if (adhanStartRetries_ == 2 && adhanOriginalUrl_.length() > 8 && customUrl_ != adhanOriginalUrl_) {
                        Serial.printf("[Adhan] Retry #2 using original URL: %s\n", adhanOriginalUrl_.c_str());
                        customUrl_ = adhanOriginalUrl_;
                    } else if (adhanStartRetries_ == 3) {
                        Serial.println("[Adhan] Retry #3 using verified Supabase Makkah Adhan fallback (64k mono 44.1kHz)...");
                        customUrl_ = "https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/01-makkah-al-haram-al-makki.mp3";
                    } else if (adhanStartRetries_ > 3) {
                        Serial.println("[Adhan] All 3 Adhan start attempts failed — restoring previous state.");
                        finishAdhanAndResume();
                        return;
                    }
                }
                startCurrentStation();
            }
        }
    }

    bool isPlaying() const { return wantPlaying_ && mp3_ && mp3_->isRunning(); }
    bool isPaused() const { return paused_ && !wantPlaying_; }
    bool isBuffering() const { return wantPlaying_ && (!mp3_ || !mp3_->isRunning()); }
    bool isAdhanPlaying() const { return adhanPlaying_; }
    String adhanPrayerName() const {
        lockCmd();
        String out = adhanPrayerName_;
        unlockCmd();
        return out;
    }
    bool consumeAdhanFinished() {
        const bool v = adhanFinishedEvent_;
        adhanFinishedEvent_ = false;
        return v;
    }
    bool isOpeningStream() const { return openingStream_; }
    bool tlsYieldRequested() const { return tlsYieldRequested_; }
    void ackTlsYielded() { tlsYieldRequested_ = false; }
    bool isCustomStream() const { return usingCustomStream_; }
    bool lastOpenFailed() const { return lastStartFailed_; }
    uint32_t bufferUnderflows() const { return bufferUnderflows_; }
    bool isHttpsStream() const {
        return (netStream_ && netStream_->isHttps()) || activeIsHttps_;
    }
    uint32_t fileSizeBytes() const {
        if (netStream_ && netStream_->getSize() > 0) return netStream_->getSize();
        if (paused_ && pausedFileSize_ > 0) return pausedFileSize_;
        return lastKnownFileSize_;
    }
    bool isLive() const {
        return fileSizeBytes() == 0;
    }
    uint32_t durationSec() const {
        if (paused_ && pausedDurationSec_ > 0) return pausedDurationSec_;
        const uint32_t sz = fileSizeBytes();
        if (sz == 0) return 0;
        if (durationHintSec_ > 0) return durationHintSec_;
        uint32_t bps = measuredBytesPerSec_;
        if (bps == 0) {
            // Default CBR estimates: 128 kbps (16000 B/s) for MP3Quran, 64 kbps (8000 B/s) for YouTube/other
            bps = (activeUrl_.indexOf("mp3quran.net") >= 0) ? 16000U : 8000U;
        }
        return max(1UL, static_cast<unsigned long>((sz + bps / 2) / bps));
    }
    uint32_t elapsedSec() const {
        if (paused_ && !wantPlaying_) return pausedElapsedSec_;
        if (!wantPlaying_) return 0;
        const uint32_t sz = fileSizeBytes();
        if (sz > 0) {
            const uint32_t dur = durationSec();
            if (dur == 0) return 0;
            const uint32_t decPos = decodedPosBytes();
            const uint32_t sec = static_cast<uint32_t>((static_cast<uint64_t>(decPos) * dur) / sz);
            return min(sec, dur);
        }
        if (liveStartMs_ == 0 || !isPlaying()) return 0;
        return static_cast<uint32_t>((millis() - liveStartMs_) / 1000UL);
    }
    int progressPct() const {
        if (paused_ && !wantPlaying_) {
            return (pausedDurationSec_ > 0)
                       ? constrain(static_cast<int>((static_cast<uint64_t>(pausedElapsedSec_) * 100ULL) / pausedDurationSec_), 0, 100)
                       : 0;
        }
        const uint32_t sz = fileSizeBytes();
        if (!wantPlaying_ || sz == 0) return 0;
        const uint32_t decPos = decodedPosBytes();
        return constrain(static_cast<int>((static_cast<uint64_t>(decPos) * 100ULL) / sz), 0, 100);
    }
    uint32_t seekGeneration() const { return seekGeneration_; }
    uint32_t bufferFillBytes() const { return audioBuffer_ ? audioBuffer_->getFillLevel() : 0; }
    int bufferFillPct() const {
        return audioBuffer_ ? static_cast<int>((audioBuffer_->getFillLevel() * 100UL) / AUDIO_RING_BUFFER_BYTES) : 0;
    }

    String currentTitle() const {
        lockCmd();
        String out = currentTitleLocked();
        unlockCmd();
        return out;
    }

    String currentSubtitle() const {
        lockCmd();
        String out = currentSubtitleLocked();
        unlockCmd();
        return out;
    }

private:
    enum class PendingAction { NONE, PLAY, PAUSE, PLAY_ADHAN, STOP, NEXT, PREV, SEEK, TEST_TONE };

    String currentTitleLocked() const {
        if (paused_ && pausedTitle_.length() > 0) return pausedTitle_;
        if (usingCustomStream_ && customTitle_.length() > 0) return customTitle_;
        if (cfgMgr_ && !cfgMgr_->cfg.stations.empty()) {
            const int idx = constrain(cfgMgr_->cfg.currentStation, 0,
                                      static_cast<int>(cfgMgr_->cfg.stations.size()) - 1);
            return cfgMgr_->cfg.stations[idx].name;
        }
        return "No Station";
    }

    String currentSubtitleLocked() const {
        if (paused_ && pausedSubtitle_.length() > 0) return pausedSubtitle_;
        if (usingCustomStream_ && customSubtitle_.length() > 0) return customSubtitle_;
        if (cfgMgr_ && !cfgMgr_->cfg.stations.empty()) {
            const int idx = constrain(cfgMgr_->cfg.currentStation, 0,
                                      static_cast<int>(cfgMgr_->cfg.stations.size()) - 1);
            return cfgMgr_->cfg.stations[idx].subtitle;
        }
        return "";
    }

    void clearPausedLocked() {
        paused_ = false;
        pausedIsCustom_ = false;
        pausedStationIdx_ = 0;
        pausedUrl_ = "";
        pausedTitle_ = "";
        pausedSubtitle_ = "";
        pausedBytePos_ = 0;
        pausedFileSize_ = 0;
        pausedElapsedSec_ = 0;
        pausedDurationSec_ = 0;
    }

    void restorePausedLocked() {
        usingCustomStream_ = pausedIsCustom_;
        if (pausedIsCustom_) {
            customUrl_ = pausedUrl_;
            customTitle_ = pausedTitle_;
            customSubtitle_ = pausedSubtitle_;
        } else if (cfgMgr_ && pausedStationIdx_ >= 0 && pausedStationIdx_ < static_cast<int>(cfgMgr_->cfg.stations.size())) {
            cfgMgr_->cfg.currentStation = pausedStationIdx_;
        }
        durationHintSec_ = pausedDurationSec_;
        lastKnownFileSize_ = pausedFileSize_;
        resumePosBytes_ = pausedBytePos_;
        measuredBytesPerSec_ = 0;
        liveStartMs_ = 0;
        prematureReconnects_ = 0;
        lastStartFailed_ = false;
        Serial.printf("[Audio] Resuming \"%s\" at %lus / %lus (byte %lu)\n",
                      pausedTitle_.c_str(),
                      static_cast<unsigned long>(pausedElapsedSec_),
                      static_cast<unsigned long>(pausedDurationSec_),
                      static_cast<unsigned long>(pausedBytePos_));
        clearPausedLocked();
    }

    void stepTrack(int dir) {
        if (!cfgMgr_) return;
        const String refUrl = paused_ ? pausedUrl_ : activeUrl_;
        lockCmd();
        cancelAdhanLocked();
        clearPausedLocked();
        unlockCmd();
        resumePosBytes_ = 0;
        prematureReconnects_ = 0;
        measuredBytesPerSec_ = 0;
        lastKnownFileSize_ = 0;
        liveStartMs_ = 0;

        // 1. Inside My MP3 Library -> jump prev/next across uploaded tracks
        if (!cfgMgr_->library.empty()) {
            int matchIdx = -1;
            for (size_t i = 0; i < cfgMgr_->library.size(); ++i) {
                if (cfgMgr_->library[i].url == refUrl) {
                    matchIdx = static_cast<int>(i);
                    break;
                }
            }
            if (matchIdx >= 0) {
                const int n = static_cast<int>(cfgMgr_->library.size());
                const size_t targetIdx = static_cast<size_t>((matchIdx + dir + n) % n);
                const LibraryTrack& tr = cfgMgr_->library[targetIdx];
                const String sub = tr.reciter.length() ? (tr.reciter + " • Supabase") : String("Uploaded MP3 • Supabase");
                Serial.printf("[Skip] Library #%d -> #%u \"%s\"\n", matchIdx, static_cast<unsigned>(targetIdx), tr.title.c_str());
                lockCmd();
                usingCustomStream_ = true;
                customUrl_ = tr.url;
                customTitle_ = tr.title;
                customSubtitle_ = sub;
                durationHintSec_ = tr.durationSec;
                unlockCmd();
                wantPlaying_ = true;
                startCurrentStation();
                return;
            }
        }

        // 2. Inside 114 Surahs (.../DDD.mp3) -> jump prev/next Surah cleanly
        const int len = refUrl.length();
        if (len >= 8 && refUrl.endsWith(".mp3")) {
            const int slashPos = refUrl.lastIndexOf('/');
            if (slashPos >= 0 && (len - slashPos - 1) == 7) {
                const char d0 = refUrl.charAt(slashPos + 1);
                const char d1 = refUrl.charAt(slashPos + 2);
                const char d2 = refUrl.charAt(slashPos + 3);
                if (isDigit(d0) && isDigit(d1) && isDigit(d2)) {
                    const int curNum = (d0 - '0') * 100 + (d1 - '0') * 10 + (d2 - '0');
                    if (curNum >= 1 && curNum <= 114) {
                        const int nextNum = ((curNum - 1 + dir + 114) % 114) + 1;
                        char pad[4];
                        snprintf(pad, sizeof(pad), "%03d", nextNum);
                        const String nextUrl = refUrl.substring(0, slashPos + 1) + String(pad) + ".mp3";
                        const String nextTitle = String("Surah ") + SURAH_NAMES_114[nextNum - 1] + " (" + pad + ")";
                        const String keptSub = usingCustomStream_ ? customSubtitle_ : String("Direct MP3Quran");
                        Serial.printf("[Skip] Surah %03d -> %03d (%s)\n", curNum, nextNum, nextTitle.c_str());
                        lockCmd();
                        usingCustomStream_ = true;
                        customUrl_ = nextUrl;
                        customTitle_ = nextTitle;
                        customSubtitle_ = keptSub;
                        durationHintSec_ = 0;
                        unlockCmd();
                        wantPlaying_ = true;
                        startCurrentStation();
                        return;
                    }
                }
            }
        }

        // 3. Fallback -> step through saved stations
        if (!cfgMgr_->cfg.stations.empty()) {
            const int n = static_cast<int>(cfgMgr_->cfg.stations.size());
            lockCmd();
            usingCustomStream_ = false;
            durationHintSec_ = 0;
            cfgMgr_->cfg.currentStation = (cfgMgr_->cfg.currentStation + dir + n) % n;
            unlockCmd();
            wantPlaying_ = true;
            startCurrentStation();
        }
    }

    struct SavedPlayback {
        bool valid = false;
        bool wasPlaying = false;
        bool isCustom = false;
        int stationIdx = 0;
        String customUrl;
        String customTitle;
        String customSubtitle;
        uint32_t durationSec = 0;
        uint32_t resumePosBytes = 0;
    };

    int effectiveVolume() const {
        if (activeVolumeOverride_ >= 0) return activeVolumeOverride_;
        return cfgMgr_ ? cfgMgr_->cfg.volume : 50;
    }

    float effectiveBoost() const {
        const float b = cfgMgr_ ? cfgMgr_->cfg.volumeBoost : 1.0f;
        return constrain(b, 1.0f, 2.0f);
    }

    void cancelAdhanLocked() {
        adhanPlaying_ = false;
        adhanPrayerName_ = "";
        activeVolumeOverride_ = -1;
        savedBeforeAdhan_.valid = false;
    }

    void finishAdhanAndResume() {
        const bool allowResume = adhanResumeAllowed_;
        SavedPlayback saved = savedBeforeAdhan_;
        lockCmd();
        adhanPlaying_ = false;
        adhanPrayerName_ = "";
        activeVolumeOverride_ = -1;
        savedBeforeAdhan_.valid = false;
        unlockCmd();

        adhanFinishedEvent_ = true;
        resumePosBytes_ = 0;
        prematureReconnects_ = 0;
        cleanupPipeline();

        if (allowResume && saved.valid && saved.wasPlaying) {
            Serial.printf("[Adhan] Adhan finished — resuming previous Quran playback (custom=%s, byte=%lu)\n",
                          saved.isCustom ? "YES" : "NO",
                          static_cast<unsigned long>(saved.resumePosBytes));
            usingCustomStream_ = saved.isCustom;
            if (saved.isCustom) {
                customUrl_ = saved.customUrl;
                customTitle_ = saved.customTitle;
                customSubtitle_ = saved.customSubtitle;
                durationHintSec_ = saved.durationSec;
                resumePosBytes_ = saved.resumePosBytes;
            } else if (cfgMgr_ && saved.stationIdx >= 0 && saved.stationIdx < static_cast<int>(cfgMgr_->cfg.stations.size())) {
                cfgMgr_->cfg.currentStation = saved.stationIdx;
                durationHintSec_ = 0;
                resumePosBytes_ = 0;
            }
            measuredBytesPerSec_ = 0;
            lastKnownFileSize_ = 0;
            liveStartMs_ = 0;
            wantPlaying_ = true;
            startCurrentStation();
        } else {
            Serial.println("[Adhan] Adhan finished — returning to idle.");
            wantPlaying_ = false;
        }
    }

    void handleNaturalTrackEnd() {
        const String mode = cfgMgr_ ? cfgMgr_->cfg.autoNextMode : String("next");
        resumePosBytes_ = 0;
        prematureReconnects_ = 0;

        if (mode == "repeat") {
            Serial.printf("[AutoNext] Repeat mode — replaying \"%s\"\n", currentTitle().c_str());
            measuredBytesPerSec_ = 0;
            wantPlaying_ = true;
            startCurrentStation();
            return;
        }

        if (mode == "next") {
            // 1. Check 114-Surah direct MP3 URL pattern (.../DDD.mp3 where DDD is 001..114)
            const String url = activeUrl_;
            const int len = url.length();
            if (len >= 8 && url.endsWith(".mp3")) {
                const int slashPos = url.lastIndexOf('/');
                if (slashPos >= 0 && (len - slashPos - 1) == 7) {
                    const char d0 = url.charAt(slashPos + 1);
                    const char d1 = url.charAt(slashPos + 2);
                    const char d2 = url.charAt(slashPos + 3);
                    if (isDigit(d0) && isDigit(d1) && isDigit(d2)) {
                        const int curNum = (d0 - '0') * 100 + (d1 - '0') * 10 + (d2 - '0');
                        if (curNum >= 1 && curNum <= 114) {
                            const int nextNum = (curNum % 114) + 1;
                            char pad[4];
                            snprintf(pad, sizeof(pad), "%03d", nextNum);
                            const String nextUrl = url.substring(0, slashPos + 1) + String(pad) + ".mp3";
                            const String nextTitle = String("Surah ") + SURAH_NAMES_114[nextNum - 1] + " (" + pad + ")";
                            const String keptSub = usingCustomStream_
                                                       ? customSubtitle_
                                                       : (currentSubtitle().length() ? currentSubtitle() : String("Direct MP3Quran"));

                            Serial.printf("[AutoNext] Surah %03d -> %03d (%s)\n", curNum, nextNum, nextTitle.c_str());
                            lockCmd();
                            usingCustomStream_ = true;
                            customUrl_ = nextUrl;
                            customTitle_ = nextTitle;
                            customSubtitle_ = keptSub;
                            durationHintSec_ = 0;
                            measuredBytesPerSec_ = 0;
                            lastKnownFileSize_ = 0;
                            liveStartMs_ = 0;
                            unlockCmd();
                            wantPlaying_ = true;
                            startCurrentStation();
                            return;
                        }
                    }
                }
            }

            // 2. Check My MP3 Library (Supabase tracks synced to cfgMgr_->library)
            if (cfgMgr_ && !cfgMgr_->library.empty()) {
                int matchIdx = -1;
                for (size_t i = 0; i < cfgMgr_->library.size(); ++i) {
                    if (cfgMgr_->library[i].url == url) {
                        matchIdx = static_cast<int>(i);
                        break;
                    }
                }
                if (matchIdx >= 0) {
                    const size_t nextIdx = static_cast<size_t>((matchIdx + 1) % static_cast<int>(cfgMgr_->library.size()));
                    const LibraryTrack& nextTr = cfgMgr_->library[nextIdx];
                    const String sub = nextTr.reciter.length()
                                           ? (nextTr.reciter + " • Supabase")
                                           : String("Uploaded MP3 • Supabase");
                    Serial.printf("[AutoNext] Library #%d -> #%u \"%s\"\n",
                                  matchIdx, static_cast<unsigned>(nextIdx), nextTr.title.c_str());
                    lockCmd();
                    usingCustomStream_ = true;
                    customUrl_ = nextTr.url;
                    customTitle_ = nextTr.title;
                    customSubtitle_ = sub;
                    durationHintSec_ = nextTr.durationSec;
                    measuredBytesPerSec_ = 0;
                    lastKnownFileSize_ = 0;
                    liveStartMs_ = 0;
                    unlockCmd();
                    wantPlaying_ = true;
                    startCurrentStation();
                    return;
                }
            }
        }

        // Default / "off" / one-off track -> stop cleanly
        wantPlaying_ = false;
        cleanupPipeline();
    }

    void lockCmd() const {
        if (cmdMutex_) xSemaphoreTake(cmdMutex_, portMAX_DELAY);
    }
    void unlockCmd() const {
        if (cmdMutex_) xSemaphoreGive(cmdMutex_);
    }

    void runPureI2sToneTest(int seconds) {
#if defined(AUDIO_MODE_I2S)
        Serial.printf("[AudioTest] Playing pure 440 Hz I2S tone for %ds (BCLK=%d LRC=%d DIN=%d, auto_clear=true)...\n",
                      seconds, PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DIN);
        AudioOutputI2SClean out;
        out.SetBuffers(14, 1024);
        out.SetPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DIN);
        out.SetChannels(2);
        out.SetRate(44100);
        out.setVolumeAndBoost(30, 1.0f);
        if (!out.begin()) {
            Serial.println("[AudioTest] I2S begin() failed!");
            return;
        }
        const uint32_t totalFrames = static_cast<uint32_t>(seconds) * 44100UL;
        const float phaseStep = 2.0f * static_cast<float>(M_PI) * 440.0f / 44100.0f;
        float phase = 0.0f;
        for (uint32_t i = 0; i < totalFrames; ++i) {
            const int16_t v = static_cast<int16_t>(sinf(phase) * 18000.0f);
            phase += phaseStep;
            if (phase >= 2.0f * static_cast<float>(M_PI)) phase -= 2.0f * static_cast<float>(M_PI);
            int16_t s[2] = { v, v };
            while (!out.ConsumeSample(s)) {
                delay(1);
            }
            if ((i & 0x3FF) == 0) yield();
        }
        out.stop();
        Serial.println("[AudioTest] 440 Hz pure I2S tone finished cleanly.");
#else
        (void)seconds;
#endif
    }

    uint32_t decodedPosBytes() const {
        if (!netStream_) return 0;
        const uint32_t pos = netStream_->getPos();
        const uint32_t buf = bufferFillBytes();
        return (pos > buf) ? (pos - buf) : 0;
    }

    static float volumeToGain(int volPct) {
#if defined(AUDIO_MODE_I2S)
        return (static_cast<float>(volPct) / 100.0f) * 0.85f;
#else
        // 0..100% mapped cleanly to 0.00..0.85 for 1-bit delta-sigma headroom without clipping
        return (static_cast<float>(volPct) / 100.0f) * 0.85f;
#endif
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
        openingStream_ = true;
        cleanupPipeline();
        if (!cfgMgr_ || WiFi.status() != WL_CONNECTED) {
            openingStream_ = false;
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
                openingStream_ = false;
                return false;
            }
            const int idx = constrain(cfgMgr_->cfg.currentStation, 0, static_cast<int>(cfgMgr_->cfg.stations.size()) - 1);
            const Station& st = cfgMgr_->cfg.stations[idx];
            targetUrl = st.url;
            targetName = st.name;
            Serial.printf("[Audio] Starting #%d \"%s\" -> %s\n", idx, targetName.c_str(), targetUrl.c_str());
        }

        activeUrl_ = targetUrl;
        activeIsHttps_ = targetUrl.startsWith("https://");
        setLedState(LedState::BUFFERING);

        // CRITICAL (ESP32-C3 NO-PSRAM): Before opening an HTTPS audio stream, ask CloudSync to close its
        // idle ~42 KB Keep-Alive Google TLS socket so we NEVER run two TLS handshakes simultaneously
        // (eliminates the 196-byte heap trough that killed autonomous Adhan & HTTPS Schedule starts!).
        if (activeIsHttps_ && ESP.getFreeHeap() < 155000) {
            tlsYieldRequested_ = true;
            const unsigned long yStart = millis();
            // Wait up to 2.8s (longer than CloudSync's 1.2s/2.5s HTTP timeouts) so its Google TLS socket
            // ALWAYS closes and frees RAM before we start an HTTPS audio TLS handshake.
            while (tlsYieldRequested_ && (millis() - yStart < 2800)) {
                vTaskDelay(pdMS_TO_TICKS(15));
            }
            const bool acked = !tlsYieldRequested_;
            tlsYieldRequested_ = false;
            Serial.printf("[Audio] Pre-HTTPS freeHeap=%lu B after CloudSync TLS yield (acked=%s, wait=%lums)\n",
                          static_cast<unsigned long>(ESP.getFreeHeap()),
                          acked ? "YES" : "NO",
                          millis() - yStart);
        }

        // Skip slow redirect re-probing when we have a cached resolved URL for this station
        String openUrl = targetUrl;
        bool usedCachedRedirect = false;
        if (resumePosBytes_ == 0 && cachedInputUrl_ == targetUrl && cachedResolvedUrl_.length() > 0 &&
            cachedResolvedUrl_ != targetUrl) {
            openUrl = cachedResolvedUrl_;
            usedCachedRedirect = true;
            Serial.printf("[Audio] Fast-start via cached URL -> %s\n", openUrl.c_str());
        }

        netStream_ = new AudioFileSourceHTTPSStream();
        bool opened = netStream_->openAt(openUrl.c_str(), resumePosBytes_);
        if (!opened && usedCachedRedirect) {
            // Cached redirect expired; fall back cleanly to original URL
            cachedInputUrl_ = "";
            cachedResolvedUrl_ = "";
            opened = netStream_->openAt(targetUrl.c_str(), resumePosBytes_);
        }
        if (!opened) {
            Serial.println("[Audio] Failed to open stream URL!");
            cleanupPipeline();
            lastStartFailed_ = true;
            lastReconnectAttemptMs_ = millis();
            openingStream_ = false;
            return false;
        }
        if (!usingCustomStream_ && netStream_->resolvedUrl().length() > 0) {
            cachedInputUrl_ = targetUrl;
            cachedResolvedUrl_ = netStream_->resolvedUrl();
        }
        activeIsHttps_ = netStream_->isHttps();
        if (netStream_->getSize() > 0) {
            lastKnownFileSize_ = netStream_->getSize();
        } else {
            lastKnownFileSize_ = 0;
        }
        resumePosBytes_ = 0;

        audioBuffer_ = new AudioFileSourceBuffer(netStream_, AUDIO_RING_BUFFER_BYTES);

#if defined(AUDIO_MODE_I2S)
        audioOut_ = new AudioOutputI2SClean();
        audioOut_->SetBuffers(12, 1024);  // 12 x 256 frames = ~70 ms DMA headroom @ 44.1 kHz
        audioOut_->SetPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DIN);
        audioOut_->SetChannels(2);
        audioOut_->setVolumeAndBoost(effectiveVolume(), effectiveBoost());
#else
        audioOut_ = new AudioOutputI2SNoDACNonBlocking(PIN_NODAC_OUT);
        audioOut_->SetBuffers(6, 1024);
        audioOut_->SetOversampling(NODAC_OVERSAMP);
        audioOut_->SetGain(volumeToGain(effectiveVolume()));
#endif

        // Prime ring buffer BEFORE starting MP3 decode so startup never triggers a false underflow
        {
            const unsigned long primeStart = millis();
            while (bufferFillPct() < 60 && (millis() - primeStart < 550)) {
                const uint32_t before = audioBuffer_->getFillLevel();
                audioBuffer_->loop();
                if (audioBuffer_->getFillLevel() == before) delay(4);
            }
        }

        mp3_ = new AudioGeneratorMP3();
        if (!mp3_->begin(audioBuffer_, audioOut_)) {
            Serial.println("[Audio] mp3->begin() failed!");
            cleanupPipeline();
            lastStartFailed_ = true;
            lastReconnectAttemptMs_ = millis();
            openingStream_ = false;
            return false;
        }

        // Kick off first frame cleanly before enabling mid-playback underflow monitor
        if (mp3_->isRunning()) {
            mp3_->loop();
        }

        // Register underflow monitor AFTER initial startup priming + first frame so uflow tracks real mid-playback glitches only
        audioBuffer_->RegisterStatusCB(onBufferStatus, this);

        streamStartMs_ = millis();
        startDecodedPosBytes_ = decodedPosBytes();
        if (lastKnownFileSize_ == 0 && liveStartMs_ == 0) {
            liveStartMs_ = streamStartMs_;
        }
        lastStartFailed_ = false;
        openingStream_ = false;
        setLedState(LedState::PLAYING);
        Serial.printf("[Audio] Playing \"%s\" | Buf=%d%% | Vol=%d%% (Boost=%.1fx) | Size=%lu B | Dur=%lus | FreeHeap=%lu B\n",
                      targetName.c_str(), bufferFillPct(), effectiveVolume(), effectiveBoost(),
                      static_cast<unsigned long>(lastKnownFileSize_),
                      static_cast<unsigned long>(durationSec()),
                      static_cast<unsigned long>(ESP.getFreeHeap()));
        return true;
    }

    static void onBufferStatus(void* cbData, int code, const char* str) {
        auto* self = static_cast<AudioManager*>(cbData);
        if (self && code == AudioFileSourceBuffer::STATUS_UNDERFLOW) {
            ++self->bufferUnderflows_;
            Serial.printf("[Audio] WARN: Ring buffer underflow (#%lu) | freeHeap=%lu B\n",
                          static_cast<unsigned long>(self->bufferUnderflows_),
                          static_cast<unsigned long>(ESP.getFreeHeap()));
        }
        (void)str;
    }

    ConfigManager* cfgMgr_ = nullptr;
    AudioFileSourceHTTPSStream* netStream_ = nullptr;
    AudioFileSourceBuffer* audioBuffer_ = nullptr;
    AudioGeneratorMP3* mp3_ = nullptr;
#if defined(AUDIO_MODE_I2S)
    AudioOutputI2SClean* audioOut_ = nullptr;
#else
    AudioOutputI2SNoDACNonBlocking* audioOut_ = nullptr;
#endif

    PendingAction pendingAction_ = PendingAction::NONE;
    int pendingVolume_ = -1;
    float pendingBoost_ = -1.0f;
    int testToneSec_ = 5;
    mutable SemaphoreHandle_t cmdMutex_ = nullptr;
    LedState lastLedState_ = LedState::UNKNOWN;
    bool wantPlaying_ = false;
    bool lastStartFailed_ = false;
    unsigned long lastReconnectAttemptMs_ = 0;

    bool usingCustomStream_ = false;
    bool activeIsHttps_ = false;
    volatile bool openingStream_ = false;
    volatile bool tlsYieldRequested_ = false;
    int prematureReconnects_ = 0;
    uint32_t bufferUnderflows_ = 0;
    uint32_t resumePosBytes_ = 0;
    uint32_t durationHintSec_ = 0;
    uint32_t measuredBytesPerSec_ = 0;
    uint32_t lastKnownFileSize_ = 0;
    uint32_t startDecodedPosBytes_ = 0;
    unsigned long liveStartMs_ = 0;
    int pendingSeekSec_ = -1;
    int pendingSeekPct_ = -1;
    uint32_t seekGeneration_ = 0;
    String activeUrl_;
    String cachedInputUrl_;
    String cachedResolvedUrl_;
    String customUrl_;
    String customTitle_;
    String customSubtitle_;
    unsigned long streamStartMs_ = 0;

    // True Pause / Resume state
    bool paused_ = false;
    bool pausedIsCustom_ = false;
    int pausedStationIdx_ = 0;
    String pausedUrl_;
    String pausedTitle_;
    String pausedSubtitle_;
    uint32_t pausedBytePos_ = 0;
    uint32_t pausedFileSize_ = 0;
    uint32_t pausedElapsedSec_ = 0;
    uint32_t pausedDurationSec_ = 0;

    // Built-In Adhan Player state
    bool adhanPlaying_ = false;
    bool adhanResumeAllowed_ = true;
    bool adhanFinishedEvent_ = false;
    int activeVolumeOverride_ = -1;
    int adhanStartRetries_ = 0;
    String adhanOriginalUrl_;
    String adhanPrayerName_;
    SavedPlayback savedBeforeAdhan_;
    String pendingAdhanUrl_;
    String pendingAdhanPrayer_;
    int pendingAdhanVol_ = 80;
    bool pendingAdhanResume_ = true;
};
