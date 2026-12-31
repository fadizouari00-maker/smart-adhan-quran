#pragma once

// Copy this file to include/secrets.h and fill in your credentials.
// include/secrets.h is listed in .gitignore so secrets are NEVER committed.
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASS "YOUR_WIFI_PASSWORD"

// Firebase Auth REST API key (Firebase Console -> Project Settings -> Web API Key)
#define FIREBASE_WEB_API_KEY "YOUR_FIREBASE_WEB_API_KEY"

// Dedicated ESP32 device account (Firebase Console -> Authentication -> Users -> Email/Password)
#define DEVICE_AUTH_EMAIL "esp32-clock@smart-adhan.local"
#define DEVICE_AUTH_PASSWORD "CHANGE_ME_STRONG_DEVICE_PASSWORD"

// Plain-TCP MQTT side-channel (zero TLS RAM during HTTPS audio!)
// Generate random topic prefix + 64-char hex HMAC-SHA256 secret (never commit secrets!)
#define MQTT_BROKER_HOST "broker.emqx.io"
#define MQTT_BROKER_PORT 1883
#define MQTT_TOPIC_PREFIX "saq/CHANGE_ME_RANDOM_24_HEX"
#define MQTT_HMAC_SECRET "CHANGE_ME_64_HEX_CHAR_RANDOM_SECRET"
