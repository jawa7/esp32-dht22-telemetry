# Ubiquitous Language

## Terms

- **Sensor Node**: A battery-powered ESP32 paired with a physical sensor. It measures its local environment and emits telemetry.
- **Gateway**: The always-powered ESP32 in the home network that receives telemetry from Sensor Nodes and forwards it beyond the local network.
- **Telemetry Event**: One timestamped measurement emitted by a Sensor Node, carrying a device identity and sensor readings.
- **Dashboard**: The interactive view of current and historical telemetry, opened as a Telegram Mini App.
- **Control Bot**: The Telegram bot that opens the Dashboard, answers concise current-value commands, and sends alerts.
