const express = require("express");
const path = require("path");

const app = express();
const PORT = process.env.PORT || 3000;

app.use(express.json({ limit: "32kb" }));
app.use(express.static(path.join(__dirname, "public")));

let latest = null;
const history = [];
const MAX_HISTORY = 1000;

app.post("/api/telemetry", (req, res) => {
  const body = req.body || {};

  // Basic validation: do not accept empty/unstructured telemetry.
  if (!body.device_id || !body.point1 || !body.point2 || !body.tracker) {
    return res.status(400).json({ ok: false, message: "Payload telemetry tidak lengkap" });
  }

  const record = {
    ...body,
    received_at: new Date().toISOString(),
  };

  latest = record;
  history.push(record);
  if (history.length > MAX_HISTORY) history.shift();

  res.status(201).json({ ok: true, received_at: record.received_at });
});

app.get("/api/latest", (_req, res) => {
  if (!latest) return res.status(404).json({ ok: false, message: "Belum ada data dari ESP32" });
  res.json(latest);
});

app.get("/api/history", (req, res) => {
  const limit = Math.min(Math.max(Number(req.query.limit) || 60, 1), 500);
  res.json(history.slice(-limit));
});

app.get("/api/health", (_req, res) => {
  res.json({ ok: true, service: "SolarNet Access API", hasTelemetry: Boolean(latest) });
});

app.listen(PORT, "0.0.0.0", () => {
  console.log(`SolarNet API running at http://0.0.0.0:${PORT}`);
});
