import { initializeApp } from "https://www.gstatic.com/firebasejs/10.8.0/firebase-app.js";
import { getAuth, onAuthStateChanged, signInWithEmailAndPassword, signOut } from "https://www.gstatic.com/firebasejs/10.8.0/firebase-auth.js";
import { getDatabase, onValue, orderByChild, query, ref, startAt } from "https://www.gstatic.com/firebasejs/10.8.0/firebase-database.js";
import { firebaseConfig } from "./firebase-config.js";

const SENSOR_ID = "sensor-01";
const DAY_MS = 24 * 60 * 60 * 1000;
const app = initializeApp(firebaseConfig);
const auth = getAuth(app);
const database = getDatabase(app);

const elements = {
  loginView: document.querySelector("#login-view"),
  dashboardView: document.querySelector("#dashboard-view"),
  form: document.querySelector("#login-form"),
  email: document.querySelector("#email"),
  password: document.querySelector("#password"),
  loginButton: document.querySelector("#login-button"),
  loginError: document.querySelector("#login-error"),
  logout: document.querySelector("#logout-button"),
  status: document.querySelector("#connection-status"),
  temperature: document.querySelector("#temperature-value"),
  humidity: document.querySelector("#humidity-value"),
  updated: document.querySelector("#last-updated"),
  temperatureChart: document.querySelector("#temperature-chart"),
  humidityChart: document.querySelector("#humidity-chart"),
  temperatureRange: document.querySelector("#temperature-range"),
  humidityRange: document.querySelector("#humidity-range")
};

const TEXT = {
  ru: {
    title: "Климат дома", intro: "Войди, чтобы посмотреть защищённые показания датчика.", password: "Пароль",
    login: "Войти", logout: "Выйти", connecting: "Подключение к Firebase…", current: "Текущие показатели",
    temperature: "Температура", humidity: "Влажность", lastReading: "Последнее измерение", noData: "Нет данных",
    last24: "ПОСЛЕДНИЕ 24 ЧАСА", tempChart: "График температуры", humChart: "График влажности",
    badCredentials: "Неверный email или пароль.", loginFailed: "Не удалось войти. Попробуй ещё раз.",
    connectingReadings: "Подключение к показаниям…", noReadingYet: "Датчик ещё не прислал измерение.",
    stale: "Данные устарели: проверь Sensor Node или Gateway.", live: "Данные поступают из Firebase.",
    denied: "Нет доступа к данным этого пользователя.", readFailed: "Не удалось прочитать Firebase. Повтор будет выполнен автоматически.",
    noReadings24: "Пока нет измерений за 24 часа", ago24: "24 ч назад", now: "Сейчас"
  },
  en: {
    title: "Home climate", intro: "Sign in to see the protected sensor readings.", password: "Password",
    login: "Sign in", logout: "Sign out", connecting: "Connecting to Firebase…", current: "Current readings",
    temperature: "Temperature", humidity: "Humidity", lastReading: "Last reading", noData: "No data",
    last24: "LAST 24 HOURS", tempChart: "Temperature chart", humChart: "Humidity chart",
    badCredentials: "Wrong email or password.", loginFailed: "Could not sign in. Please try again.",
    connectingReadings: "Connecting to readings…", noReadingYet: "The sensor has not sent a reading yet.",
    stale: "Data is stale: check the Sensor Node or the Gateway.", live: "Data is coming in from Firebase.",
    denied: "This user has no access to the data.", readFailed: "Could not read Firebase. It will retry automatically.",
    noReadings24: "No readings in the last 24 hours", ago24: "24 h ago", now: "Now"
  }
};
const LOCALE = { ru: "ru-RU", en: "en-GB" };
let lang = readSavedLang() || (navigator.language?.startsWith("ru") ? "ru" : "en");
const t = (key) => TEXT[lang][key];

function readSavedLang() {
  try { const saved = localStorage.getItem("lang"); return saved in TEXT ? saved : null; } catch { return null; }
}

function applyLanguage() {
  document.documentElement.lang = lang;
  document.querySelectorAll("[data-i18n]").forEach((el) => { el.textContent = t(el.dataset.i18n); });
  document.querySelectorAll("[data-i18n-aria]").forEach((el) => el.setAttribute("aria-label", t(el.dataset.i18nAria)));
  const langButton = document.querySelector("#lang-button");
  langButton.textContent = lang === "ru" ? "EN" : "RU";
  langButton.setAttribute("aria-label", lang === "ru" ? "Switch to English" : "Переключить на русский");
}

document.querySelector("#lang-button").addEventListener("click", () => {
  lang = lang === "ru" ? "en" : "ru";
  try { localStorage.setItem("lang", lang); } catch {}
  applyLanguage();
  // ponytail: re-subscribing re-renders every dynamic string from the cached snapshot
  if (auth.currentUser) subscribeToTelemetry();
});
applyLanguage();

let stopCurrentListener = null;
let stopHistoryListener = null;

if (window.Telegram?.WebApp) {
  window.Telegram.WebApp.ready();
  window.Telegram.WebApp.expand();
}

elements.form.addEventListener("submit", async (event) => {
  event.preventDefault();
  elements.loginError.textContent = "";
  elements.loginButton.disabled = true;
  try {
    await signInWithEmailAndPassword(auth, elements.email.value.trim(), elements.password.value);
  } catch (error) {
    elements.loginError.textContent = error.code === "auth/invalid-credential"
      ? t("badCredentials")
      : t("loginFailed");
  } finally {
    elements.loginButton.disabled = false;
  }
});

elements.logout.addEventListener("click", () => signOut(auth));

onAuthStateChanged(auth, (user) => {
  if (!user) {
    stopListeners();
    elements.loginView.hidden = false;
    elements.dashboardView.hidden = true;
    elements.password.value = "";
    return;
  }
  elements.loginView.hidden = true;
  elements.dashboardView.hidden = false;
  subscribeToTelemetry();
});

function subscribeToTelemetry() {
  stopListeners();
  setStatus(t("connectingReadings"));
  const basePath = `private/v1/sensors/${SENSOR_ID}`;

  stopCurrentListener = onValue(ref(database, `${basePath}/current`), (snapshot) => {
    const reading = snapshot.val();
    if (!reading) {
      elements.temperature.textContent = "—";
      elements.humidity.textContent = "—";
      elements.updated.textContent = t("noData");
      setStatus(t("noReadingYet"));
      return;
    }
    elements.temperature.textContent = number(reading.temperatureC);
    elements.humidity.textContent = number(reading.humidityPercent);
    elements.updated.textContent = formatDate(reading.receivedAtUtc);
    const age = Date.now() - Number(reading.receivedAtUtc);
    setStatus(age > 30 * 60 * 1000 ? t("stale") : t("live"), age > 30 * 60 * 1000);
  }, handleReadError);

  const historyQuery = query(
    ref(database, `${basePath}/events`),
    orderByChild("receivedAtUtc"),
    startAt(Date.now() - DAY_MS)
  );
  stopHistoryListener = onValue(historyQuery, (snapshot) => {
    const readings = [];
    snapshot.forEach((child) => {
      const value = child.val();
      if (Number.isFinite(Number(value?.receivedAtUtc))) readings.push(value);
    });
    readings.sort((a, b) => Number(a.receivedAtUtc) - Number(b.receivedAtUtc));
    renderChart(elements.temperatureChart, elements.temperatureRange, readings, "temperatureC", "temperature");
    renderChart(elements.humidityChart, elements.humidityRange, readings, "humidityPercent", "humidity");
  }, handleReadError);
}

function stopListeners() {
  stopCurrentListener?.();
  stopHistoryListener?.();
  stopCurrentListener = null;
  stopHistoryListener = null;
}

function handleReadError(error) {
  setStatus(error.code === "PERMISSION_DENIED" ? t("denied") : t("readFailed"), true);
}

function renderChart(svg, range, readings, field, kind) {
  const points = readings
    .map((reading) => ({ time: Number(reading.receivedAtUtc), value: Number(reading[field]) }))
    .filter((point) => Number.isFinite(point.time) && Number.isFinite(point.value));

  if (!points.length) {
    range.textContent = t("noData");
    svg.innerHTML = `<text class="chart-empty" x="360" y="112">${t("noReadings24")}</text>`;
    return;
  }

  const values = points.map((point) => point.value);
  const minimum = Math.min(...values);
  const maximum = Math.max(...values);
  const padding = Math.max((maximum - minimum) * 0.15, kind === "humidity" ? 2 : 0.4);
  const low = minimum - padding;
  const high = maximum + padding;
  const oldest = Math.min(Date.now() - DAY_MS, points[0].time);
  const newest = Math.max(Date.now(), points.at(-1).time);
  const x = (time) => 28 + ((time - oldest) / (newest - oldest || 1)) * 664;
  const y = (value) => 18 + (1 - (value - low) / (high - low || 1)) * 158;
  const polyline = points.map((point) => `${x(point.time).toFixed(1)},${y(point.value).toFixed(1)}`).join(" ");
  const className = kind === "humidity" ? "chart-line-humidity" : "chart-line-temperature";
  const unit = kind === "humidity" ? "%" : "°C";
  range.textContent = `${number(minimum)}–${number(maximum)} ${unit}`;
  svg.innerHTML = `
    <line class="chart-grid" x1="28" y1="18" x2="692" y2="18" />
    <line class="chart-grid" x1="28" y1="97" x2="692" y2="97" />
    <line class="chart-grid" x1="28" y1="176" x2="692" y2="176" />
    <polyline class="${className}" points="${polyline}" />
    <text class="chart-label" x="28" y="205">${t("ago24")}</text>
    <text class="chart-label" x="648" y="205">${t("now")}</text>`;
}

function setStatus(message, isError = false) {
  elements.status.textContent = message;
  elements.status.classList.toggle("error", isError);
}

function number(value) {
  return Number(value).toLocaleString(LOCALE[lang], { maximumFractionDigits: 1 });
}

function formatDate(timestamp) {
  return new Intl.DateTimeFormat(LOCALE[lang], { dateStyle: "medium", timeStyle: "short" }).format(new Date(Number(timestamp)));
}
