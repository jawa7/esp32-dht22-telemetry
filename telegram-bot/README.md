# Telegram control bot

The bot responds to `/start` and `/dashboard` with a Telegram Mini App button.
It intentionally does not read Firebase: the Dashboard performs Firebase login
and RTDB Rules protect the telemetry.

## Configure

1. Create a bot with [@BotFather](https://t.me/BotFather) and copy its token.
2. Copy `.env.example` to `.env`, then set `TELEGRAM_BOT_TOKEN` and the final
   HTTPS GitHub Pages URL.
3. Start it on a machine that stays online:

   ```sh
   set -a
   source .env
   set +a
   npm start
   ```

4. Send `/start` to the bot. Its console prints the numeric chat ID; then set
   `TELEGRAM_ALLOWED_CHAT_ID` and restart it to make
   the bot private.

Do not commit `.env` or send the token in chat.
