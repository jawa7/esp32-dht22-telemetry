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
      ? "Неверный email или пароль."
      : "Не удалось войти. Попробуй ещё раз.";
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
  setStatus("Подключение к показаниям…");
  const basePath = `private/v1/sensors/${SENSOR_ID}`;

  stopCurrentListener = onValue(ref(database, `${basePath}/current`), (snapshot) => {
    const reading = snapshot.val();
    if (!reading) {
      elements.temperature.textContent = "—";
      elements.humidity.textContent = "—";
      elements.updated.textContent = "Нет данных";
      setStatus("Датчик ещё не прислал измерение.");
      return;
    }
    elements.temperature.textContent = number(reading.temperatureC);
    elements.humidity.textContent = number(reading.humidityPercent);
    elements.updated.textContent = formatDate(reading.receivedAtUtc);
    const age = Date.now() - Number(reading.receivedAtUtc);
    setStatus(age > 30 * 60 * 1000 ? "Данные устарели: проверь Sensor Node или Gateway." : "Данные поступают из Firebase.", age > 30 * 60 * 1000);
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
  setStatus(error.code === "PERMISSION_DENIED" ? "Нет доступа к данным этого пользователя." : "Не удалось прочитать Firebase. Повтор будет выполнен автоматически.", true);
}

function renderChart(svg, range, readings, field, kind) {
  const points = readings
    .map((reading) => ({ time: Number(reading.receivedAtUtc), value: Number(reading[field]) }))
    .filter((point) => Number.isFinite(point.time) && Number.isFinite(point.value));

  if (!points.length) {
    range.textContent = "Нет данных";
    svg.innerHTML = '<text class="chart-empty" x="360" y="112">Пока нет измерений за 24 часа</text>';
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
    <text class="chart-label" x="28" y="205">24 ч назад</text>
    <text class="chart-label" x="648" y="205">Сейчас</text>`;
}

function setStatus(message, isError = false) {
  elements.status.textContent = message;
  elements.status.classList.toggle("error", isError);
}

function number(value) {
  return Number(value).toLocaleString("ru-RU", { maximumFractionDigits: 1 });
}

function formatDate(timestamp) {
  return new Intl.DateTimeFormat("ru-RU", { dateStyle: "medium", timeStyle: "short" }).format(new Date(Number(timestamp)));
}
