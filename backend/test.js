delete process.env.GEMINI_API_KEY;
const assert = require("assert");
const { makeServer } = require("./server");

async function run() {
  const server = makeServer();
  await new Promise(resolve => server.listen(0, "127.0.0.1", resolve));
  const address = server.address();
  const base = `http://127.0.0.1:${address.port}`;

  const health = await fetch(`${base}/health`);
  assert.strictEqual(health.status, 200);
  const healthBody = await health.json();
  assert.strictEqual(healthBody.success, true);

  const session = await fetch(`${base}/api/live/session`, { method: "POST" });
  assert.strictEqual(session.status, 503);
  const sessionBody = await session.json();
  assert.strictEqual(sessionBody.success, false);

  await new Promise(resolve => server.close(resolve));
  console.log("Backend health and secret-not-configured tests passed");
}

run().catch(error => {
  console.error(error);
  process.exit(1);
});
