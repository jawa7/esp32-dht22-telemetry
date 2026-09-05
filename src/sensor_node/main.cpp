#include <Arduino.h>
#include <DHT.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif

#include "project_config.h"
#include "telemetry_event.h"

namespace {

constexpr uint8_t gatewayMac[6] = GATEWAY_MAC;
DHT dht(DHT_PIN, DHT22);

volatile bool deliveryKnown = false;
volatile bool deliverySucceeded = false;

bool hasGatewayMac() {
  for (const uint8_t byte : gatewayMac) {
    if (byte != 0) return true;
  }
  return false;
}

#if !defined(ESP_ARDUINO_VERSION_MAJOR) || ESP_ARDUINO_VERSION_MAJOR < 3
void onDataSent(const uint8_t *, esp_now_send_status_t status) {
#else
void onDataSent(const wifi_tx_info_t *, esp_now_send_status_t status) {
#endif
  deliverySucceeded = status == ESP_NOW_SEND_SUCCESS;
  deliveryKnown = true;
}

bool initialiseEspNow() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);

  if (esp_now_init() != ESP_OK) return false;
  esp_now_register_send_cb(onDataSent);

  esp_now_peer_info_t peer{};
  memcpy(peer.peer_addr, gatewayMac, sizeof(gatewayMac));
  peer.channel = ESPNOW_CHANNEL;
  peer.encrypt = false;
  return esp_now_add_peer(&peer) == ESP_OK;
}

bool sendEvent(const TelemetryEvent &event) {
  for (uint8_t attempt = 1; attempt <= 3; ++attempt) {
    deliveryKnown = false;
    if (esp_now_send(gatewayMac, reinterpret_cast<const uint8_t *>(&event), sizeof(event)) != ESP_OK) {
      delay(100);
      continue;
    }

    const unsigned long deadline = millis() + 500;
    while (!deliveryKnown && millis() < deadline) delay(10);
    if (deliveryKnown && deliverySucceeded) return true;
  }
  return false;
}

void sleepUntilNextMeasurement() {
  esp_sleep_enable_timer_wakeup(SENSOR_WAKE_INTERVAL_SECONDS * 1000000ULL);
  Serial.flush();
  esp_deep_sleep_start();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(100);

  if (!hasGatewayMac()) {
    Serial.println("Gateway MAC is not configured; event will not be sent.");
    sleepUntilNextMeasurement();
  }

  dht.begin();
  delay(2000);  // DHT22 needs time after power-up.
  const float temperature = dht.readTemperature();
  const float humidity = dht.readHumidity();
  if (isnan(temperature) || isnan(humidity)) {
    Serial.println("DHT22 read failed.");
    sleepUntilNextMeasurement();
  }

  TelemetryEvent event{};
  event.protocolVersion = TELEMETRY_PROTOCOL_VERSION;
  strlcpy(event.sensorId, SENSOR_ID, sizeof(event.sensorId));
  event.bootId = esp_random();
  event.sequence = 1;
  event.temperatureC = temperature;
  event.humidityPercent = humidity;
  event.sampleUptimeMs = millis();

  const bool espNowReady = initialiseEspNow();
  const bool delivered = espNowReady && sendEvent(event);
  Serial.printf("sensor=%s temp=%.1f humidity=%.1f delivery=%s\n", event.sensorId,
                temperature, humidity, delivered ? "ok" : "failed");
  sleepUntilNextMeasurement();
}

void loop() {}
