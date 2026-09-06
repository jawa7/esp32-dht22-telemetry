# ESP32 DHT22 telemetry

Private temperature and humidity telemetry built from two ESP32 boards:

`DHT22 Sensor Node` → ESP-NOW → `Wi-Fi Gateway` → Firebase Realtime Database → private web dashboard / Telegram Mini App.

The Sensor Node sends one measurement, then enters deep sleep. The Gateway is always on, authenticates to Firebase with its own account, and publishes the current value plus a short history.

## Repository privacy

This public repository intentionally contains no Wi-Fi details, Firebase project identifiers, Firebase user IDs, passwords, tokens, database readings, or Telegram bot token. The files below are ignored by Git and must be created locally from the examples:

- `include/private_config.h`
- `dashboard/firebase-config.js`
- `telegram-bot/.env`

Never commit a service-account key or an ESP32 configuration containing secrets.

## Firmware setup

1. Copy `include/private_config.example.h` to `include/private_config.h` and fill in your own values.
2. Flash the always-on Gateway: `pio run -e gateway -t upload`.
3. Copy the Gateway MAC address and Wi-Fi channel into the same private configuration.
4. Flash the Sensor Node: `pio run -e sensor-node -t upload`.

The Sensor and Gateway use the same ESP-NOW channel. For the Gateway it must equal the router's 2.4 GHz channel.

## Firebase and dashboard

1. In `firebase/database.rules.json`, replace both UID placeholders with your own Firebase Authentication UIDs, then publish the rules in Firebase Console.
2. Copy `dashboard/firebase-config.example.js` to `dashboard/firebase-config.js` and enter your Firebase Web configuration for local testing.
3. For GitHub Pages, create repository secret `FIREBASE_CONFIG_JSON` containing the Firebase Web config as one JSON object. The deployment workflow creates the ignored configuration file only during the build.

Firebase Web configuration is delivered to the browser and therefore is not a credential. Access to readings is protected by Firebase Authentication and the RTDB Rules. Do not make the database readable without authentication.

## Telegram launcher

Copy `telegram-bot/.env.example` to `telegram-bot/.env`, enter the bot token and your deployed dashboard URL, then run `npm install && npm start` inside `telegram-bot/`. The bot only opens the dashboard; it does not access Firebase.
