import assert from "node:assert/strict";
import fs from "node:fs";
import vm from "node:vm";

const html = fs.readFileSync(new URL("../components/dc_ui/www/app.html", import.meta.url), "utf8");

function section(start, end) {
  const a = html.indexOf(start);
  const b = html.indexOf(end, a);
  assert.ok(a !== -1 && b > a, `missing UI section: ${start}`);
  return html.slice(a, b);
}

// Run the real request, command and lease code of the SPA against a fake fetch,
// a fake clock and a mock DOM. No network and no heater.
const code = section("  function request(path, body, retried){", "  /* ---- Live data");

let clock = 1000000;
const posts = [];       // every POST: {path, body}
let reply = null;       // (path, body) -> Promise<Response-like>
const els = {};
function el(id) {
  if (!els[id]) els[id] = { id, hidden: true, textContent: "", listeners: {},
                            addEventListener(n, fn) { this.listeners[n] = fn; } };
  return els[id];
}
const context = {
  lease: null, last: null, rev: 7, actor: "web-me",
  $: el,
  hdr: () => ({}),
  rid: () => "rid",
  apply: (s) => { context.applied.push(s); },
  applied: [],
  prompt: () => null,
  localStorage: { removeItem() {}, setItem() {}, getItem() { return null; } },
  Date: { now: () => clock },
  fetch: (path, opts) => {
    const body = JSON.parse(opts.body);
    posts.push({ path, body });
    return reply(path, body);
  },
  Promise, JSON, Object, Math, Number, String, isFinite,
};
vm.runInNewContext(code, context, { filename: "dc_ui-lease.js" });

const settle = () => new Promise((r) => setTimeout(r, 0));
const respond = (status, json) => () => Promise.resolve({
  ok: status >= 200 && status < 300, status, json: () => Promise.resolve(json) });
const reset = () => () => Promise.reject(new TypeError("Failed to fetch"));

const ownLease = { active: true, owner: "web-me" };
const heating = (lease = ownLease) => ({ mode: "power_on", control: { lease },
  safety: { fault_latched: false, inhibited: false, reason: "" } });
const off = () => ({ mode: "off", control: { lease: { active: false } },
  safety: { fault_latched: false, inhibited: false, reason: "" } });
const tripped = (reason) => ({ mode: "off", control: { lease: { active: false } },
  safety: { fault_latched: true, inhibited: false, reason } });

const beats = () => posts.filter((p) => p.path === "/api/v2/heartbeat");
const warning = () => (el("db-lease-warn").hidden ? "" : el("db-lease-warn-text").textContent);

// Start a manual run: this tab receives the lease from the POWER_ON response.
async function start(id) {
  reply = respond(200, { ok: true, lease_id: id });
  context.powerOn(55);
  await settle();
  context.last = heating();
  assert.equal(context.lease, id, "power_on response gives the lease");
}

// 1. A connection reset (httpd "error in send : 104") or a 5xx keeps the lease.
//    The next tick tries again. This is the bug of 2026-12-02.
await start("L1");
posts.length = 0;
clock += 60000;
reply = reset();
context.heartbeat();
await settle();
assert.equal(context.lease, "L1", "network error must keep the lease");
assert.equal(warning(), "", "network error alone is not a lost lease");
reply = respond(503, { ok: false, error: "busy" });
clock += 60000;
context.heartbeat();
await settle();
assert.equal(context.lease, "L1", "5xx must keep the lease");
reply = respond(200, { ok: true });
clock += 60000;
context.heartbeat();
await settle();
assert.equal(beats().length, 3, "each tick sends a heartbeat again");
assert.ok(beats().every((p) => p.body.lease_id === "L1"));

// 2. Other 409 errors and auth errors also keep the lease (the device did not say
//    that the lease is stale).
for (const [status, error] of [[409, "revision_conflict"], [403, "auth_failed"], [429, "auth_locked"]]) {
  reply = respond(status, { ok: false, error });
  context.heartbeat();
  await settle();
  assert.equal(context.lease, "L1", `${status} ${error} must keep the lease`);
}

// 3. The heartbeat period is short enough for several tries in one 5 min lease,
//    and a heartbeat goes out on each state snapshot (SSE is not timer-throttled)
//    when the period has passed.
const period = Number(html.match(/var LEASE_BEAT_MS\s*=\s*(\d+)/)?.[1]);
assert.ok(period > 0 && period <= 20000, `heartbeat period ${period} ms`);
posts.length = 0;
context.heartbeat();
await settle();
context.maybeHeartbeat();
clock += period - 1;
context.maybeHeartbeat();
assert.equal(beats().length, 1, "no extra heartbeat inside the period");
clock += 1;
context.maybeHeartbeat();
await settle();
assert.equal(beats().length, 2, "heartbeat when the period has passed");

// 4. HTTP 409 stale_lease drops the lease. The run continues on the device with
//    no live lease, so the page shows a warning.
reply = respond(409, { ok: false, error: "stale_lease", state: heating({ active: true, owner: "web-me" }) });
context.heartbeat();
await settle();
assert.equal(context.lease, null, "409 stale_lease drops the lease");
assert.match(warning(), /lost its Manual heat lease/);
assert.match(warning(), /fault/);
posts.length = 0;
clock += 60000;
context.heartbeat();
assert.equal(beats().length, 0, "no heartbeat without a lease");

// 5. A new Start takes a new lease and removes the old warning.
await start("L2");
assert.equal(warning(), "", "new lease clears the warning");

// 6. The state shows that the lease is gone while the device still runs POWER_ON.
let prev = context.last;
context.last = heating({ active: false });
context.checkLease(prev, context.last);
assert.equal(context.lease, null);
assert.match(warning(), /lost its Manual heat lease/, "inactive lease in power_on warns");

// 7. Another controller took over with its own live lease: drop, no warning.
await start("L3");
prev = context.last;
context.last = heating({ active: true, owner: "web-other" });
context.checkLease(prev, context.last);
assert.equal(context.lease, null);
assert.equal(warning(), "", "a live lease of another controller is not a warning");

// 8. The user stops the run: drop, no warning.
await start("L4");
prev = context.last;
context.last = off();
context.checkLease(prev, context.last);
assert.equal(context.lease, null);
assert.equal(warning(), "", "Stop is not a warning");

// 9. The device trips: show a warning with the reason.
await start("L5");
prev = context.last;
context.last = tripped("Web controller lease expired");
context.checkLease(prev, context.last);
assert.match(warning(), /fault: Web controller lease expired/);
// The same latched fault on the next snapshot does not count as a new trip.
el("db-lease-warn").hidden = true;
context.checkLease(context.last, context.last);
assert.equal(warning(), "", "a fault that stays latched is not a new trip");

// 10. Wiring in the page: a heartbeat at once when the tab becomes visible, the
//     interval timer, the lease check in apply(), and the warning element.
assert.match(html, /addEventListener\('visibilitychange', function\(\)\{\s*if\(document\.visibilityState==='visible'\) heartbeat\(\);/);
assert.match(html, /setInterval\(maybeHeartbeat, /);
assert.ok(!/setInterval\(heartbeat, 30000\)/.test(html), "old 30 s interval removed");
assert.match(html, /checkLease\(prev, s\);/);
assert.match(html, /id="db-lease-warn"[^>]*role="alert"[^>]*hidden/);
assert.match(html, /id="db-lease-warn-text"/);
assert.ok(!section("  function heartbeat(){", "  function maybeHeartbeat(){").includes("lease=null"),
          "heartbeat() must not drop the lease on any failure");

console.log("dc_ui manual lease heartbeat regression: PASS");
