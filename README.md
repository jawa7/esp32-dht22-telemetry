# ESP32 climate telemetry

This project is being evolved from a local DHT22 web page into a remote telemetry
system. It contains three independent PlatformIO targets:

- `esp32-s3-devkitc-1`: the existing local DHT22 dashboard;
- `sensor-node`: battery-friendly DHT22 sender using ESP-NOW and deep sleep;
- `gateway`: always-on ESP-NOW receiver, ready for a later Firebase publisher.

The private Firebase Dashboard lives in `dashboard/`. It is published from
`master` to GitHub Pages by `.github/workflows/deploy-dashboard.yml`; the
Telegram Mini App launcher is in `telegram-bot/`.

## Local configuration

Copy `include/private_config.example.h` to `include/private_config.h`. The real
file is ignored by Git. Set the Gateway MAC and a shared `ESPNOW_CHANNEL` before
flashing the Sensor Node. If the Gateway connects to Wi-Fi, that channel must be
the router's actual 2.4 GHz channel.

Do not commit Wi-Fi credentials, Firebase URLs containing credentials, Firebase
ID tokens, Telegram bot tokens, or service-account keys. A service-account key
must never be installed on either ESP32.

## Development order

1. Flash the Gateway, record its station MAC address and confirm its ESP-NOW
   channel in serial output.
2. Put the MAC/channel in `private_config.h`, then flash the Sensor Node.
3. Verify that the Gateway prints a valid event before adding Firebase.
4. Provision Firebase Authentication and test Rules from `firebase/`.
5. Only after defining a renewable Gateway credential flow, add Firebase RTDB
   publishing.
6. Implement the Telegram bot and Mini App against the public projection.

The wire format and proposed RTDB shape are documented in
[`docs/telemetry-v1.md`](docs/telemetry-v1.md).
