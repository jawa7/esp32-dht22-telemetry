#pragma once

#include <Arduino.h>

constexpr uint32_t TELEMETRY_PROTOCOL_VERSION = 1;
constexpr size_t SENSOR_ID_CAPACITY = 24;

// This is the ESP-NOW wire format for the first release. The gateway owns the
// UTC timestamp: a sleeping node does not need a real-time clock or NTP.
struct __attribute__((packed)) TelemetryEvent {
  uint32_t protocolVersion;
  char sensorId[SENSOR_ID_CAPACITY];
  uint32_t bootId;
  uint32_t sequence;
  float temperatureC;
  float humidityPercent;
  uint32_t sampleUptimeMs;
};

static_assert(sizeof(TelemetryEvent) <= 250, "ESP-NOW payload must be <= 250 bytes");
