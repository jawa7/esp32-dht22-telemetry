# Firebase Realtime Database setup

`database.rules.json` is a deployment template, not a safe default to publish
unchanged.

Before deploying it:

1. Create one Firebase Authentication user for the Dashboard owner and a
   separate one for the Gateway.
2. Confirm their UID values are used in the rules.
3. Test that anonymous access is rejected, the owner can only read, and the
   Gateway can only write `sensor-01`.
4. Test that invalid shapes and out-of-range values are rejected.

The rule protects `private/v1`: its Dashboard owner may read it, while the
Gateway may write telemetry. `events` has an index on `receivedAtUtc` to make
the 24-hour Dashboard query efficient.

Firebase rules are not a substitute for TLS, device provisioning, or token
renewal. Gateway firmware performs TLS validation and refreshes its Firebase
ID token in RAM.
