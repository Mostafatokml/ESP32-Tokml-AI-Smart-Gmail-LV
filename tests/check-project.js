const fs = require("fs");
const assert = require("assert");

const firmwarePath = "firmware/TOKML_AI_SMART_Firmware/TOKML_AI_SMART_Firmware.ino";
const firmware = fs.readFileSync(firmwarePath, "utf8");

function extractEmbeddedScript(source) {
  const start = source.indexOf("<script>");
  const end = source.indexOf("</script>", start);
  assert(start >= 0 && end > start, "Embedded UI script is missing");
  return source.slice(start + "<script>".length, end);
}

const script = extractEmbeddedScript(firmware);
new Function(script);
console.log("Embedded JavaScript syntax: passed");

const requiredRoutes = [
  "/api/health",
  "/api/login",
  "/api/system",
  "/api/settings",
  "/api/chat",
  "/api/providers",
  "/api/live-providers",
  "/api/live/status",
  "/api/live/session",
  "/api/wifi",
  "/api/sensors",
  "/api/home/action"
];

for (const route of requiredRoutes) {
  assert(firmware.includes(`"${route}"`), `Missing route registration: ${route}`);
}
console.log("API route registrations: passed");

assert(!firmware.includes("startLivePreview(){.*random"), "Unexpected live preview matcher");
assert(firmware.includes("s.connected"), "Live UI must check the real connected state");
assert(firmware.includes("No valid Live AI provider configured"), "Live provider validation is missing");
assert(!firmware.includes('lvKey'), "Live UI must not contain an API-key field");

const liveProviderIndex = firmware.indexOf("class LiveAiManager");
assert(liveProviderIndex >= 0, "LiveAiManager is missing");
const liveClass = firmware.slice(liveProviderIndex, firmware.indexOf("class ChatManager", liveProviderIndex));
assert(liveClass.includes("CONNECTION_CONNECTED"), "Live connected state is missing");
assert(liveClass.includes("WStype_CONNECTED"), "Live WebSocket connected handler is missing");
assert(liveClass.includes("/api/live/session"), "Live session issuance call is missing");

console.log("Live AI safety checks: passed");
console.log("Project static checks: passed");
