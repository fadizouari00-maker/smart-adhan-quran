# Smart Adhan & Quran — Autonomous ESP32-C3 I2S Cloud Speaker

[![Firmware](https://img.shields.io/badge/Firmware-v3.5.2--i2s-0D5C48?style=flat-square)](#firmware-architecture-src)
[![Web App](https://img.shields.io/badge/Cloud_PWA-v18_(ES_Modules)-D4AF37?style=flat-square)](https://smart-adhan-quran.web.app)
[![MCU](https://img.shields.io/badge/MCU-ESP32--C3_(No_PSRAM)-115E72?style=flat-square)](#hardware--wiring)
[![Audio](https://img.shields.io/badge/Audio-MAX98357A_Digital_I2S-2A7B62?style=flat-square)](#hardware--wiring)

An autonomous, cloud-connected **Adhan clock and continuous Quran speaker** built on a single-core **ESP32-C3 (320 KB SRAM, 4 MB Flash, zero PSRAM)** driving a **MAX98357A digital Class-D I2S amplifier** — paired with a trilingual (**Arabic RTL · French · English**) Progressive Web App on **Firebase Hosting**, **Firebase Realtime Database**, **Supabase Storage**, and a **FastAPI Cloud OTA / YouTube Relay**.

> **Live Web Controller:** [https://smart-adhan-quran.web.app](https://smart-adhan-quran.web.app) *(locked to the station owner's Google account)*

---

## Highlights

- **Pure Digital I2S Audio (Zero Relay):** Direct 16-bit I2S DMA streaming into a MAX98357A Class-D amplifier (`BCLK=GPIO0`, `LRC=GPIO1`, `DIN=GPIO10`) — no mechanical relay clicks, no analog hum, and an integer C1-smooth quadratic soft-limiter (`0.75×` peak ceiling + `250 ms` soft-start ramp) engineered to prevent 5 V USB brownouts on 4 Ω speakers.
- **Glitch-Free Dual-Task FreeRTOS Engine:** Priority-2 MP3 decode & I2S DMA task preempts a dedicated Priority-1 Firebase `cloud_sync` task so HTTPS/TLS network waits never starve the audio pipeline.
- **Autonomous Offline Prayer Times & Built-In Adhan Player:** Computes daily prayer times locally on the ESP32-C3 across all **24 Tunisian Governorates** (Monastir, Tunis, Sousse, Sfax, etc. — `TUNISIA` 18°/18° plus `MWL`, `EGYPT`, `ISNA`, `MAKKAH`). Plays Adhan automatically at prayer time (dedicated Fajr Adhan & Fajr volume, HTTP fast-path + 3-tier fallback, NVS-persisted `lastAdhanKey` anti-double-trigger across reboots) and resumes Quran recitation from the exact byte offset afterward.
- **200+ Quran Reciters (Hafs, Qaloon & Warsh) + Live Radios:** Integrated with **MP3Quran API v3** plus an instant curated catalog featuring Maghrebi **Qaloon** (*Al-Hussary, Al-Hudhaify, Al-Trabulsi, Addokali*) and **Warsh** (*Al-Qazabri, Al-Koushi, Yassin Al-Jazaery, Al-Hussary*), 24/7 Quran & Adhkar live radios, and autonomous 114-Surah `Auto-Next`.
- **Personal Cloud MP3 Library (Supabase Storage):** Upload custom Quran recitations, Duas, or Adhkar MP3s from your phone directly to the `quran` Supabase bucket with live upload progress, geometric Islamic SVG cover art, byte-range seeking, and recurring schedule support.
- **Authenticated Remote Cloud OTA with SHA-256 Verification:** Upload a compiled `firmware.bin` from anywhere via the Web App (verified with the owner's Firebase Auth ID token). The ESP32-C3 stops active audio to reclaim ~180 KB heap, streams the image, and verifies `/ota.sha256` before `Update.end()` activates the new OTA partition.

---

## Verified Engineering Benchmarks

Measured on physical **ESP32-C3 (160 MHz RISC-V, 0 KB PSRAM) + MAX98357A** hardware over a continuous **205-second HTTPS streaming & active cloud-control soak test**:

| Metric | Before (Single-Loop TLS) | Verified (`v3.5.x-i2s` Dual-Task) |
| :--- | :--- | :--- |
| **Worst-case Audio `loop()` Jitter** | `124 ms` (audible stutter) | **`9 – 31 ms`** (zero audible glitches) |
| **22 KB MP3 Ring-Buffer Fill** | `63%` (periodic dips) | **`98.8%`** steady-state (`96–99%` pinned) |
| **Cloud Command → Speaker Latency** | `1.5 – 3.0 s` | **`47 – 328 ms`** (warm Keep-Alive TLS) |
| **I2S DMA Buffer Underflows** | Frequent during RTDB sync | **`0` underflows** across 205 s soak test |
| **Flash / Static RAM Footprint** | — | **`77.4%` Flash** (1.52 / 1.97 MB OTA) · **`13.4%` RAM** (43.9 / 327.7 KB) |

---

## System Architecture

```mermaid
flowchart LR
  subgraph Client["Trilingual Cloud PWA (v18)"]
    UI["ES Modules Web App<br/>Arabic RTL • French • English"]
  end

  subgraph Cloud["Cloud Backend"]
    AUTH["Firebase Auth<br/>Google Owner + ESP32 Device Token"]
    RTDB["Firebase Realtime DB<br/>/devices/adhan-clock-1"]
    SB["Supabase Storage<br/>Public MP3 Bucket (quran)"]
    CDN["MP3Quran API v3 &<br/>Aladhan / Archive Audio CDNs"]
    PROXY["FastAPI Cloud Relay (Render)<br/>Owner-Verified OTA & YouTube MP3"]
  end

  subgraph Device["ESP32-C3 Smart Clock (v3.5.2-i2s)"]
    SYNC["Task P1: CloudSync<br/>Keep-Alive TLS + Heap Guards"]
    AUDIO["Task P2: AudioManager + Scheduler<br/>22 KB Buffer • Offline Prayer Calc • NVS"]
    AMP["MAX98357A Class-D I2S<br/>4Ω / 3W Speaker"]
  end

  UI <-->|"Google ID Token"| AUTH
  UI <-->|"Control • Config • Telemetry"| RTDB
  UI -->|"Upload / Manage MP3s"| SB
  UI -->|"Bearer ID Token + firmware.bin"| PROXY
  SYNC <-->|"Device ID Token (<1s Poll)"| RTDB
  PROXY -->|"SHA-256 Verified OTA"| SYNC
  CDN -->|"HTTPS / HTTP Byte-Range MP3"| AUDIO
  SB -->|"HTTPS Byte-Range MP3"| AUDIO
  SYNC <-->|"Lock-Free Requests"| AUDIO
  AUDIO -->|"BCLK=0, LRC=1, DIN=10"| AMP
```

---

## Hardware & Wiring

No external DAC board, PSRAM chip, or mechanical relay is required.

| ESP32-C3 Pin | MAX98357A / Peripheral | Signal Description |
| :--- | :--- | :--- |
| **`GPIO 0`** | `BCLK` | I2S Bit Clock |
| **`GPIO 1`** | `LRC` (`WS`) | I2S Left/Right Word Select (44.1 kHz) |
| **`GPIO 10`** | `DIN` | I2S Serial PCM Data Out |
| **`GPIO 8`** | Onboard LED | Status LED (WS2812 RGB on DevKitM-1 / Active-LOW Blue on SuperMini) |
| **`5V` (`VBUS`)** | `VIN` | 5 V USB Supply *(≥470 µF decoupling capacitor across `VIN`–`GND` recommended)* |
| **`GND`** | `GND` | Common Ground |
| *(Unconnected / `VIN`)* | `SD` & `GAIN` | Default stereo `(L+R)/2` mix, standard 9 dB gain |

---

## Repository Structure

```text
smart-adhan-quran/
├── src/                        # ESP32-C3 Firmware (v3.5.2-i2s, Arduino + ESP-IDF I2S)
│   ├── main.cpp                # Boot sequence, SNTP auto-retry watchdog & FreeRTOS dual-task launch
│   ├── audio_manager.h         # 22 KB buffered HTTP/HTTPS MP3 pipeline, HTTP Range resume & I2S soft-limiter
│   ├── prayer_times.h          # Offline astronomical prayer calculator (TUNISIA / MWL / EGYPT / ISNA / MAKKAH)
│   ├── scheduler.h             # 1 Hz Adhan trigger (NVS anti-replay key), post-Adhan resume & recurring schedules
│   ├── cloud_sync.h            # Firebase Device Auth REST login/refresh, Keep-Alive RTDB polling & TLS heap guards
│   ├── ota_manager.h           # Streaming SHA-256 verified Remote Cloud OTA updater
│   ├── config_manager.h        # LittleFS JSON persistence (/config.json & /library.json)
│   ├── surah_names.h           # 114 Surah metadata for autonomous hardware Auto-Next
│   └── web_server.h            # Optional local LAN REST API & mDNS (http://quran.local)
├── include/
│   └── secrets.example.h       # Template for Wi-Fi & ESP32 Firebase Device Auth credentials (secrets.h is gitignored)
├── web/                        # Modular Cloud PWA (v18 — deployed to Firebase Hosting)
│   ├── index.html              # Responsive smart-home shell, persistent splash & modals
│   ├── sw.js                   # Network-first Service Worker for instant updates & offline shell
│   ├── css/styles.css          # Emerald & gold Islamic geometric design system (dark/light + RTL)
│   └── js/
│       ├── app.js              # Reactive UI store, player timeline, schedules, library & Cloud OTA controller
│       ├── data.js             # 24 Tunisian governorates, Hafs/Qaloon/Warsh catalog, MP3Quran API v3 & 12 Adhans
│       ├── i18n.js             # Complete 222-key Arabic (RTL), French & English translation dictionary
│       └── firebase-api.js     # Firebase Auth/RTDB SDK layer, Owner UID gate & Supabase Storage XHR client
├── yt-proxy/                   # Optional Docker microservice (Render) for Cloud OTA staging & YouTube-to-MP3
│   ├── app.py                  # FastAPI v2.3.0 — Firebase Bearer token OTA verification & 64 kbps mono MP3 cache
│   ├── Dockerfile              # Python 3.12 + ffmpeg + yt-dlp + Deno/Node JS runtimes
│   └── requirements.txt
├── database.rules.json         # Zero-trust Firebase RTDB rules (Owner UID + ESP32 Device UID; /ota Owner-only)
├── firebase.json               # Firebase Hosting & RTDB rules configuration
├── platformio.ini              # PlatformIO build environments (esp32-c3-devkitm-nodac & esp32-c3-supermini)
└── render.yaml                 # Render Blueprint for smart-adhan-yt-proxy
```

---

## Security Model

1. **Locked Firebase Realtime Database (`database.rules.json`):**
   - Default `.read: false` and `.write: false` across the entire database.
   - `/devices/adhan-clock-1` is readable only by the **Owner Google UID** and the dedicated **ESP32 Device Auth UID** (`authMode: "token"`, automatic 50-minute JWT refresh).
   - The ESP32 device account can write **only** `/state` and `/config`; **`/ota` is strictly writable only by the Owner Google UID**.
2. **Authenticated & Hash-Verified Remote Cloud OTA:**
   - `POST /ota/upload` on `yt-proxy` verifies the caller's live **Firebase Auth Bearer ID token** against Google Identity Toolkit (`accounts:lookup`) and enforces the Owner UID allowlist — zero hardcoded OTA keys in client code.
   - Both browser Web Crypto and the ESP32-C3 (`Update.setSHA256()`) verify the 64-character **SHA-256** digest of `firmware.bin` before `Update.end()` switches the active boot partition.
3. **Heap-Safe Single-TLS Guards on 320 KB RAM:**
   - `MIN_HEAP_NEW_TLS = 54,000 B` and `MIN_HEAP_HTTPS_AUDIO = 50,000 B` prevent concurrent mbedTLS handshakes from ever colliding with active HTTPS audio decoding, while `https://cdn.aladhan.com` Adhans use a zero-TLS plain-HTTP fast path with automatic HTTPS fallback.

---

## Quick Start

### 1. Build & Flash Firmware (PlatformIO)

```bash
# 1. Copy credentials template and fill in Wi-Fi + ESP32 Firebase Device Auth user
cp include/secrets.example.h include/secrets.h

# 2. Compile ESP32-C3 + MAX98357A I2S firmware
pio run -e esp32-c3-devkitm-nodac

# 3. Flash first time over USB (subsequent updates work over Remote Cloud OTA!)
pio run -e esp32-c3-devkitm-nodac -t upload
pio device monitor -b 115200
```

### 2. Deploy Firebase Database Rules & Cloud Web App

```bash
# Deploy locked RTDB rules and modular v18 PWA
firebase deploy --only database,hosting
```

---

## License

Designed and engineered for reliable daily prayer & Quran recitation at home. Feel free to fork and adapt your own `include/secrets.h`, Firebase project, and Owner UID.
