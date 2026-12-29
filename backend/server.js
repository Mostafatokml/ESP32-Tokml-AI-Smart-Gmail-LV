const http = require("http");
const crypto = require("crypto");
const { WebSocketServer, WebSocket } = require("ws");

const PORT = Number(process.env.PORT || 3000);
const GEMINI_API_KEY = process.env.GEMINI_API_KEY || "";
const GEMINI_MODEL = process.env.GEMINI_LIVE_MODEL || "gemini-2.5-flash-native-audio-preview-09-2025";
const GEMINI_HOST = "wss://generativelanguage.googleapis.com";
const GEMINI_PATH = "/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent";

const sessions = new Map();
const sessionAttempts = new Map();

function json(res, status, body) {
  res.writeHead(status, {
    "content-type": "application/json; charset=utf-8",
    "cache-control": "no-store",
    "x-content-type-options": "nosniff"
  });
  res.end(JSON.stringify(body));
}

function makeServer() {
  const server = http.createServer((req, res) => {
    res.setHeader("access-control-allow-origin", "*");
    res.setHeader("access-control-allow-methods", "GET,POST,OPTIONS");
    res.setHeader("access-control-allow-headers", "content-type");

    if (req.method === "OPTIONS") {
      res.writeHead(204);
      res.end();
      return;
    }

    if (req.url === "/health" && req.method === "GET") {
      json(res, 200, {
        success: true,
        liveConfigured: Boolean(GEMINI_API_KEY),
        provider: "gemini-live"
      });
      return;
    }

    if (req.url === "/api/live/session" && req.method === "POST") {
      if (!GEMINI_API_KEY) {
        json(res, 503, { success: false, error: "GEMINI_API_KEY is not configured on the server" });
        return;
      }
      const remote = req.socket.remoteAddress || "unknown";
      const now = Date.now();
      const attempts = sessionAttempts.get(remote) || [];
      const recent = attempts.filter(timestamp => now - timestamp < 60 * 1000);
      if (recent.length >= 10) {
        json(res, 429, { success: false, error: "Too many Live session requests" });
        return;
      }
      recent.push(now);
      sessionAttempts.set(remote, recent);
      const session = crypto.randomBytes(24).toString("hex");
      sessions.set(session, { createdAt: Date.now() });
      json(res, 200, { success: true, session, expiresIn: 300 });
      return;
    }

    json(res, 404, { success: false, error: "Endpoint not found" });
  });

  const wss = new WebSocketServer({ noServer: true });

  server.on("upgrade", (req, socket, head) => {
    const url = new URL(req.url, "http://localhost");
    const session = url.searchParams.get("session");
    if (url.pathname !== "/live" || !session || !sessions.has(session)) {
      socket.write("HTTP/1.1 401 Unauthorized\r\n\r\n");
      socket.destroy();
      return;
    }
    sessions.delete(session);
    wss.handleUpgrade(req, socket, head, (client) => {
      wss.emit("connection", client, req);
    });
  });

  wss.on("connection", (client) => {
    if (!GEMINI_API_KEY) {
      client.close(1011, "Live provider is not configured");
      return;
    }

    const upstreamUrl = `${GEMINI_HOST}${GEMINI_PATH}?key=${encodeURIComponent(GEMINI_API_KEY)}`;
    const upstream = new WebSocket(upstreamUrl);
    let setupSent = false;
    const pendingMessages = [];

    upstream.on("open", () => {
      client.send(JSON.stringify({ type: "connected", provider: "gemini-live" }));
      for (const text of pendingMessages.splice(0)) {
        upstream.send(text);
      }
    });

    upstream.on("message", (data) => {
      if (client.readyState === WebSocket.OPEN) {
        client.send(data.toString());
      }
    });

    upstream.on("error", (error) => {
      if (client.readyState === WebSocket.OPEN) {
        client.send(JSON.stringify({ type: "error", error: error.message }));
        client.close(1011, "Gemini Live upstream error");
      }
    });

    upstream.on("close", (code, reason) => {
      if (client.readyState === WebSocket.OPEN) {
        client.close(code === 1000 ? 1000 : 1011, reason.toString());
      }
    });

    client.on("message", (data) => {
      let text;
      try { text = data.toString(); } catch (_) { return; }

      let outbound = text;
      try {
        const message = JSON.parse(text);
        if (message.type === "setup" && !setupSent) {
          setupSent = true;
          outbound = JSON.stringify({
            setup: {
              model: `models/${GEMINI_MODEL}`,
              generationConfig: {
                responseModalities: ["AUDIO"]
              }
            }
          });
        }
      } catch (_) {}

      if (upstream.readyState !== WebSocket.OPEN) {
        pendingMessages.push(outbound);
        return;
      }
      upstream.send(outbound);
    });

    client.on("close", () => {
      if (upstream.readyState === WebSocket.OPEN) upstream.close(1000, "Client closed");
    });
  });

  return server;
}

setInterval(() => {
  const cutoff = Date.now() - 5 * 60 * 1000;
  for (const [token, session] of sessions) {
    if (session.createdAt < cutoff) sessions.delete(token);
  }
  for (const [remote, attempts] of sessionAttempts) {
    const recent = attempts.filter(timestamp => Date.now() - timestamp < 60 * 1000);
    if (recent.length === 0) sessionAttempts.delete(remote);
    else sessionAttempts.set(remote, recent);
  }
}, 60 * 1000).unref();

if (require.main === module) {
  makeServer().listen(PORT, "0.0.0.0", () => {
    console.log(`TOKML Live proxy listening on port ${PORT}`);
  });
}

module.exports = { makeServer };
