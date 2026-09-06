#pragma once

#include "firebase_google_roots.h"

// A local private_config.h may override these safe development defaults.
#if __has_include("private_config.h")
#include "private_config.h"
#endif

#ifndef SENSOR_ID
#define SENSOR_ID "sensor-01"
#endif

#ifndef DHT_PIN
#define DHT_PIN 4
#endif

#ifndef ESPNOW_CHANNEL
#define ESPNOW_CHANNEL 1
#endif

#ifndef GATEWAY_MAC
#define GATEWAY_MAC {0x00, 0x00, 0x00, 0x00, 0x00, 0x00}
#endif

#ifndef SENSOR_WAKE_INTERVAL_SECONDS
#define SENSOR_WAKE_INTERVAL_SECONDS 900UL
#endif

#ifndef GATEWAY_WIFI_SSID
#define GATEWAY_WIFI_SSID ""
#endif

#ifndef GATEWAY_WIFI_PASSWORD
#define GATEWAY_WIFI_PASSWORD ""
#endif

#ifndef FIREBASE_DATABASE_URL
#define FIREBASE_DATABASE_URL ""
#endif

#ifndef FIREBASE_API_KEY
#define FIREBASE_API_KEY ""
#endif

#ifndef FIREBASE_GATEWAY_EMAIL
#define FIREBASE_GATEWAY_EMAIL ""
#endif

#ifndef FIREBASE_GATEWAY_PASSWORD
#define FIREBASE_GATEWAY_PASSWORD ""
#endif

// PEM root certificate used to validate HTTPS connections to Google. It is not
// a credential. The default covers Firebase Auth and this RTDB endpoint.
#ifndef FIREBASE_ROOT_CA
#define FIREBASE_ROOT_CA FIREBASE_GOOGLE_ROOT_CA
#endif
