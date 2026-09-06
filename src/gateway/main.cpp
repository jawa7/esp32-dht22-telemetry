#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <time.h>
#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif

#include "project_config.h"
#include "telemetry_event.h"

namespace {

constexpr time_t MINIMUM_VALID_UTC = 1704067200;  // 2024-01-01 UTC
constexpr unsigned long PUBLISH_RETRY_DELAY_MS = 30000;
constexpr unsigned long TOKEN_REFRESH_MARGIN_MS = 5UL * 60UL * 1000UL;

portMUX_TYPE pendingEventMux = portMUX_INITIALIZER_UNLOCKED;
TelemetryEvent pendingEvent{};
bool hasPendingEvent = false;
unsigned long nextPublishAttemptAt = 0;
bool firebaseConfigurationWarningShown = false;

bool isValidEvent(const TelemetryEvent &event) {
  return event.protocolVersion == TELEMETRY_PROTOCOL_VERSION &&
         event.sensorId[0] != '\0' &&
         event.sensorId[SENSOR_ID_CAPACITY - 1] == '\0' &&
         !isnan(event.temperatureC) && !isnan(event.humidityPercent) &&
         event.temperatureC >= -40.0f && event.temperatureC <= 85.0f &&
         event.humidityPercent >= 0.0f && event.humidityPercent <= 100.0f;
}

bool isFirebaseConfigured() {
  return strlen(FIREBASE_DATABASE_URL) > 0 && strlen(FIREBASE_API_KEY) > 0 &&
         strlen(FIREBASE_GATEWAY_EMAIL) > 0 && strlen(FIREBASE_GATEWAY_PASSWORD) > 0 &&
         strlen(FIREBASE_ROOT_CA) > 0;
}

String firebaseBaseUrl() {
  String url(FIREBASE_DATABASE_URL);
  while (url.endsWith("/")) url.remove(url.length() - 1);
  return url;
}

bool synchronizeClock() {
  if (time(nullptr) >= MINIMUM_VALID_UTC) return true;

  configTime(0, 0, "time.google.com", "pool.ntp.org");
  const unsigned long deadline = millis() + 15000;
  while (time(nullptr) < MINIMUM_VALID_UTC && millis() < deadline) delay(250);

  if (time(nullptr) < MINIMUM_VALID_UTC) {
    Serial.println("NTP time synchronisation failed; Firebase event deferred.");
    return false;
  }
  return true;
}

bool configureHttpsClient(WiFiClientSecure &client) {
  if (strlen(FIREBASE_ROOT_CA) == 0) return false;
  client.setCACert(FIREBASE_ROOT_CA);
  client.setTimeout(15000);
  return true;
}

class FirebasePublisher {
 public:
  bool begin() {
    if (!isFirebaseConfigured()) return false;
    return synchronizeClock();
  }

  bool publish(const TelemetryEvent &event) {
    if (!begin() || !ensureIdToken()) return false;

    const time_t receivedAt = time(nullptr);
    const String eventId = makeEventId(event);
    const String sensorPath = "/private/v1/sensors/" + String(event.sensorId);

    JsonDocument history;
    history["receivedAtUtc"] = static_cast<uint64_t>(receivedAt) * 1000ULL;
    history["temperatureC"] = event.temperatureC;
    history["humidityPercent"] = event.humidityPercent;
    if (!putJson(sensorPath + "/events/" + eventId, history)) return false;

    JsonDocument current;
    current["eventId"] = eventId;
    current["receivedAtUtc"] = static_cast<uint64_t>(receivedAt) * 1000ULL;
    current["temperatureC"] = event.temperatureC;
    current["humidityPercent"] = event.humidityPercent;
    return putJson(sensorPath + "/current", current);
  }

 private:
  String idToken;
  String refreshToken;
  unsigned long refreshTokenAt = 0;

  bool ensureIdToken() {
    if (idToken.isEmpty()) return signIn();
    if (static_cast<long>(millis() - refreshTokenAt) >= 0) return refreshIdToken();
    return true;
  }

  bool signIn() {
    JsonDocument request;
    request["email"] = FIREBASE_GATEWAY_EMAIL;
    request["password"] = FIREBASE_GATEWAY_PASSWORD;
    request["returnSecureToken"] = true;

    String body;
    serializeJson(request, body);
    const String url = "https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?key=" +
                       String(FIREBASE_API_KEY);
    return authenticate(url, "application/json", body);
  }

  bool refreshIdToken() {
    const String body = "grant_type=refresh_token&refresh_token=" + refreshToken;
    const String url = "https://securetoken.googleapis.com/v1/token?key=" +
                       String(FIREBASE_API_KEY);
    return authenticate(url, "application/x-www-form-urlencoded", body);
  }

  bool authenticate(const String &url, const char *contentType, const String &body) {
    WiFiClientSecure client;
    if (!configureHttpsClient(client)) return false;

    HTTPClient http;
    if (!http.begin(client, url)) return false;
    http.setTimeout(15000);
    http.addHeader("Content-Type", contentType);
    const int status = http.POST(body);
    const String response = status == HTTP_CODE_OK ? http.getString() : String();
    http.end();

    if (status != HTTP_CODE_OK) {
      Serial.printf("Firebase authentication failed: HTTP %d\n", status);
      return false;
    }

    JsonDocument document;
    if (deserializeJson(document, response)) {
      Serial.println("Firebase authentication returned invalid JSON.");
      return false;
    }

    const char *newIdToken = document["idToken"].is<const char *>()
                                  ? document["idToken"].as<const char *>()
                                  : (document["id_token"] | "");
    const char *newRefreshToken = document["refreshToken"].is<const char *>()
                                      ? document["refreshToken"].as<const char *>()
                                      : (document["refresh_token"] | "");
    const JsonVariantConst expiresValue =
        document["expiresIn"].isNull() ? document["expires_in"] : document["expiresIn"];
    const unsigned long expiresIn = expiresValue.as<unsigned long>();
    if (strlen(newIdToken) == 0 || strlen(newRefreshToken) == 0 || expiresIn == 0) {
      Serial.println("Firebase authentication response is incomplete.");
      return false;
    }

    idToken = newIdToken;
    refreshToken = newRefreshToken;
    const unsigned long lifetimeMs = expiresIn * 1000UL;
    refreshTokenAt = millis() +
                     (lifetimeMs > TOKEN_REFRESH_MARGIN_MS ? lifetimeMs - TOKEN_REFRESH_MARGIN_MS
                                                            : lifetimeMs / 2);
    return true;
  }

  bool putJson(const String &path, const JsonDocument &document) {
    String body;
    serializeJson(document, body);

    WiFiClientSecure client;
    if (!configureHttpsClient(client)) return false;
    HTTPClient http;
    const String url = firebaseBaseUrl() + path + ".json?auth=" + idToken;
    if (!http.begin(client, url)) return false;
    http.setTimeout(15000);
    http.addHeader("Content-Type", "application/json");
    const int status = http.PUT(body);
    http.end();

    if (status < 200 || status >= 300) {
      Serial.printf("Firebase RTDB write failed: HTTP %d\n", status);
      return false;
    }
    return true;
  }

  String makeEventId(const TelemetryEvent &event) const {
    return String(event.sensorId) + "-" + String(event.bootId, HEX) + "-" + String(event.sequence);
  }
};

FirebasePublisher firebase;

void queueTelemetry(const uint8_t *sourceMac, const uint8_t *data, int dataLength) {
  if (dataLength != sizeof(TelemetryEvent)) {
    Serial.printf("Discarded ESP-NOW payload of unexpected size: %d\n", dataLength);
    return;
  }

  TelemetryEvent event{};
  memcpy(&event, data, sizeof(event));
  event.sensorId[SENSOR_ID_CAPACITY - 1] = '\0';
  if (!isValidEvent(event)) {
    Serial.println("Discarded invalid telemetry event.");
    return;
  }

  portENTER_CRITICAL(&pendingEventMux);
  pendingEvent = event;
  hasPendingEvent = true;
  portEXIT_CRITICAL(&pendingEventMux);
  Serial.printf("Queued %s t=%.1f h=%.1f from %02X:%02X:%02X:%02X:%02X:%02X\n", event.sensorId,
                event.temperatureC, event.humidityPercent, sourceMac[0], sourceMac[1], sourceMac[2],
                sourceMac[3], sourceMac[4], sourceMac[5]);
}

// Arduino-ESP32 changed this callback in 3.x. Keep both PlatformIO framework
// generations buildable while the project is being migrated.
#if !defined(ESP_ARDUINO_VERSION_MAJOR) || ESP_ARDUINO_VERSION_MAJOR < 3
void onDataReceived(const uint8_t *sourceMac, const uint8_t *data, int dataLength) {
  queueTelemetry(sourceMac, data, dataLength);
}
#else
void onDataReceived(const esp_now_recv_info_t *info, const uint8_t *data, int dataLength) {
  queueTelemetry(info->src_addr, data, dataLength);
}
#endif

bool connectWiFiIfConfigured() {
  if (strlen(GATEWAY_WIFI_SSID) == 0) {
    Serial.println("Gateway Wi-Fi is not configured; ESP-NOW receiver mode only.");
    return false;
  }

  WiFi.begin(GATEWAY_WIFI_SSID, GATEWAY_WIFI_PASSWORD);
  const unsigned long deadline = millis() + 20000;
  while (WiFi.status() != WL_CONNECTED && millis() < deadline) delay(250);
  const bool connected = WiFi.status() == WL_CONNECTED;
  Serial.println(connected ? WiFi.localIP().toString() : "Wi-Fi connection failed");
  return connected;
}

void publishQueuedTelemetry() {
  if (!hasPendingEvent || static_cast<long>(millis() - nextPublishAttemptAt) < 0) return;
  if (!isFirebaseConfigured()) {
    if (!firebaseConfigurationWarningShown) {
      Serial.println("Firebase is disabled: configure URL, API key, Gateway credentials, and root CA.");
      firebaseConfigurationWarningShown = true;
    }
    return;
  }

  TelemetryEvent event{};
  portENTER_CRITICAL(&pendingEventMux);
  event = pendingEvent;
  portEXIT_CRITICAL(&pendingEventMux);

  if (firebase.publish(event)) {
    portENTER_CRITICAL(&pendingEventMux);
    if (pendingEvent.bootId == event.bootId && pendingEvent.sequence == event.sequence) {
      hasPendingEvent = false;
    }
    portEXIT_CRITICAL(&pendingEventMux);
    Serial.println("Firebase publish succeeded.");
    return;
  }

  nextPublishAttemptAt = millis() + PUBLISH_RETRY_DELAY_MS;
  Serial.println("Firebase publish deferred; retrying in 30 seconds.");
}

}  // namespace

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  const bool wifiConnected = connectWiFiIfConfigured();
  if (wifiConnected && WiFi.channel() != ESPNOW_CHANNEL) {
    Serial.printf("ESP-NOW channel mismatch: Wi-Fi is on %d, config expects %d.\n", WiFi.channel(),
                  ESPNOW_CHANNEL);
    return;
  }
  if (!wifiConnected) esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW initialisation failed.");
    return;
  }
  esp_now_register_recv_cb(onDataReceived);
  Serial.printf("Gateway ready; MAC=%s; channel=%d\n", WiFi.macAddress().c_str(), ESPNOW_CHANNEL);
}

void loop() {
  publishQueuedTelemetry();
}
