const token = process.env.TELEGRAM_BOT_TOKEN;
const dashboardUrl = process.env.DASHBOARD_URL;
const allowedChatId = process.env.TELEGRAM_ALLOWED_CHAT_ID;

if (!token || !dashboardUrl) {
  throw new Error("Set TELEGRAM_BOT_TOKEN and DASHBOARD_URL before starting the bot.");
}

const api = `https://api.telegram.org/bot${token}`;
let offset = 0;

async function telegram(method, body = {}) {
  const response = await fetch(`${api}/${method}`, {
    method: "POST",
    headers: { "content-type": "application/json" },
    body: JSON.stringify(body)
  });
  const payload = await response.json();
  if (!payload.ok) throw new Error(`${method}: ${payload.description ?? "unknown error"}`);
  return payload.result;
}

function isAllowed(chatId) {
  return !allowedChatId || String(chatId) === allowedChatId;
}

async function answer(message) {
  const chatId = message.chat?.id;
  if (!chatId || !isAllowed(chatId)) return;

  console.log(`Received message from chat ${chatId}.`);

  const command = message.text?.trim().split(/\s+/, 1)[0]?.toLowerCase();
  if (command !== "/start" && command !== "/dashboard") return;

  await telegram("sendMessage", {
    chat_id: chatId,
    text: "Климат дома: открой показатели в Mini App.",
    reply_markup: {
      inline_keyboard: [[{
        text: "📈 Показатели",
        web_app: { url: dashboardUrl }
      }]]
    }
  });
}

async function run() {
  console.log("Telegram bot started. Waiting for /start or /dashboard.");
  while (true) {
    try {
      const updates = await telegram("getUpdates", { offset, timeout: 30, allowed_updates: ["message"] });
      for (const update of updates) {
        offset = update.update_id + 1;
        await answer(update.message);
      }
    } catch (error) {
      console.error(error.message);
      await new Promise((resolve) => setTimeout(resolve, 3000));
    }
  }
}

run();
