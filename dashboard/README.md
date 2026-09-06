# Dashboard

Static Firebase Dashboard for `sensor-01`. It uses Firebase Email/Password
Authentication in the browser; no password is stored by the app.

## Local preview

Run any static HTTP server from the `dashboard/` directory, then open the
displayed local URL. Firebase Auth may require adding the local hostname to
Authentication → Settings → Authorized domains during development.

## Deployment

Publish this directory on GitHub Pages. Before deployment, add the final
`<account>.github.io` domain in Firebase Authentication → Settings → Authorized
domains. Copy `firebase-config.example.js` to `firebase-config.js` for a local
preview. The real configuration is ignored by Git; for Pages, supply it as the
`FIREBASE_CONFIG_JSON` repository secret. Firebase RTDB Rules remain responsible
for access control.

The Dashboard expects the exact Firebase paths:

```text
private/v1/sensors/sensor-01/current
private/v1/sensors/sensor-01/events/{eventId}
```
