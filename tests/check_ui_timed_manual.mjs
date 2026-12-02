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

// A device that advertises timed_power_on gets power_on with "hours": the run
// has a device deadline and no lease, so the page sends no heartbeat. A device
// without the capability gets the old lease run.
const code = section("  function request(path, body, retried){", "  /* ---- Live data")
  + "\n" + section("  function renderManual(s){", "  function renderAuto(s){")
  + "\n" + section("  function renderManualHours(){", "  function renderAuto(s){");

let clock = 1000000;
const posts = [];
let reply = null;
const els = {};
function el(id) {
  if (!els[id]) els[id] = { id, hidden: true, disabled: false, textContent: "", innerHTML: "",
                            listeners: {}, addEventListener(n, fn) { this.listeners[n] = fn; } };
  return els[id];
}
const context = {
  lease: null, last: null, rev: 7, actor: "web-me",
  fields: { man: { val: 55 }, manH: { val: 12 } },
  $: el,
  hdr: () => ({}),
  rid: () => "rid",
  apply: () => {},
  prompt: () => null,
  localStorage: { removeItem() {}, setItem() {}, getItem() { return null; } },
  Date: { now: () => clock },
  fetch: (path, opts) => {
    const body = JSON.parse(opts.body);
    posts.push({ path, body });
    return reply(path, body);
  },
  manualStartAllowed: () => true,
  setStatus: (id, text) => { el(id).textContent = text; },
  fmtDur: (sec) => { const h = Math.floor(sec / 3600), m = Math.floor((sec % 3600) / 60);
                     return h > 0 ? h + " h " + m + " min" : m + " min"; },
  Promise, JSON, Object, Math, Number, String, isFinite,
};
vm.runInNewContext(code, context, { filename: "dc_ui-timed.js" });

const settle = () => new Promise((r) => setTimeout(r, 0));
const respond = (status, json) => () => Promise.resolve({
  ok: status >= 200 && status < 300, status, json: () => Promise.resolve(json) });
const commands = () => posts.filter((p) => p.path === "/api/v2/command").map((p) => p.body.command);
const beats = () => posts.filter((p) => p.path === "/api/v2/heartbeat");
const run = (lease, remaining) => ({ mode: "power_on", target: { effective_c: 55 },
  power_on: { remaining_seconds: remaining }, control: { lease },
  safety: { fault_latched: false, inhibited: false, reason: "" } });

// 1. No capability (old firmware): power_on without hours, and the page keeps
//    the lease that the response gives.
assert.equal(context.timedPowerOn, false, "default is the lease run");
reply = respond(200, { ok: true, lease_id: "L1" });
context.powerOn(55);
await settle();
assert.deepEqual(commands().at(-1), { name: "power_on", target_c: 55 });
assert.equal(context.lease, "L1");

// 2. Capability: power_on with the hours of the Manual tab. No lease comes back,
//    and no heartbeat goes out, also after the lease time.
context.timedPowerOn = true;
context.fields.manH.val = 12;
posts.length = 0;
reply = respond(200, { ok: true });
context.powerOn(60);
await settle();
assert.deepEqual(commands().at(-1), { name: "power_on", target_c: 60, hours: 12 });
assert.equal(context.lease, null, "a timed run has no lease");
context.last = run({ active: false }, 12 * 3600);
clock += 10 * 60 * 1000;
context.heartbeat();
context.maybeHeartbeat();
context.checkLease(context.last, context.last);
assert.equal(beats().length, 0, "no heartbeat for a timed run");
assert.ok(el("db-lease-warn").hidden, "a timed run is not a lost lease");

// 2b. This tab has a lease run. Another client replaces it with a timed run.
//     The lease of this tab is gone, but the new run has a deadline and no
//     lease, so it does not stop with a fault: no warning.
context.timedPowerOn = false;
reply = respond(200, { ok: true, lease_id: "L9" });
context.powerOn(55);
await settle();
assert.equal(context.lease, "L9");
context.last = run({ active: false }, 12 * 3600);
context.checkLease(run({ active: true, owner: "web-me" }, 0), context.last);
assert.equal(context.lease, null);
assert.ok(el("db-lease-warn").hidden, "a timed run of another client is not a lost lease");
// The same loss in a lease run (no deadline) still warns.
reply = respond(200, { ok: true, lease_id: "L10" });
context.powerOn(55);
await settle();
context.last = run({ active: false }, 0);
context.checkLease(run({ active: true, owner: "web-me" }, 0), context.last);
assert.equal(el("db-lease-warn").hidden, false, "a lost lease with no deadline warns");
el("db-lease-warn").hidden = true;
context.timedPowerOn = true;

// 3. The Manual tab shows the time left of a run with a deadline.
context.renderManual(run({ active: false }, 11 * 3600 + 5 * 60));
assert.match(el("m-status").textContent, /Heating to 55 °C/);
assert.match(el("m-status").textContent, /11 h 5 min/);
// A lease run has no deadline: no time left.
context.renderManual(run({ active: true, owner: "web-me" }, 0));
assert.doesNotMatch(el("m-status").textContent, /left|min/);

// 4. The hours control shows only with the capability, and the text says the
//    limit. Without the capability, the text says that the page must stay open.
context.renderManualHours();
assert.equal(el("m-hours-group").hidden, false);
assert.match(el("m-desc").innerHTML, /until you stop it, or for at most 12 hours/);
context.timedPowerOn = false;
context.renderManualHours();
assert.equal(el("m-hours-group").hidden, true);
assert.doesNotMatch(el("m-desc").innerHTML, /at most/);
assert.match(el("m-desc").innerHTML, /open/);

// 5. Wiring: the capability comes from /api/v2/info, the field is 1..24 with a
//    default of 12, and the Start button and the quick presets use powerOnArgs().
assert.match(html, /timedPowerOn\s*=\s*Array\.isArray\(i\.capabilities\)\s*&&\s*i\.capabilities\.indexOf\('timed_power_on'\)\s*>=\s*0/);
assert.match(html, /manH:\s*\{\s*val:12,/);
assert.match(section("  function renderField(k){", "  function setField("), /k==='manH'\) renderManualHours\(\)/);
assert.match(html, /id="m-hours-range"[^>]*min="1"[^>]*max="24"/);
assert.match(section("  $('m-start').addEventListener('click'", "  $('a-action').addEventListener('click'"),
             /command\('power_on', powerOnArgs\(fields\.man\.val\)\)/);

console.log("dc_ui timed manual run: PASS");
