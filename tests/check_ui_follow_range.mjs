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

// The follow range of a printer chamber target: the warning in the AUTO tab
// and the "AUTO settings" form. Run the real code against a mock DOM.
const code = section("  function followWarnText(s){", "  function renderDry(s){")
  + "\n" + section("  $('a-follow-save').addEventListener('click'", "  /* ---- end follow range */");

const els = {};
function el(id) {
  if (!els[id]) els[id] = { id, hidden: true, value: "", textContent: "", listeners: {},
                            addEventListener(n, fn) { this.listeners[n] = fn; } };
  return els[id];
}
const requests = [];
const context = {
  $: el, touched: {}, followRange: false,
  request: (path, body) => { requests.push(path); return Promise.resolve({}); },
  flash: (id, msg, mod) => { el(id).textContent = msg; el(id).mod = mod; },
  Math, Number, String, isFinite, Promise,
};
vm.runInNewContext(code, context, { filename: "dc_ui-follow.js" });

const params = { follow_min_c: 40, follow_max_c: 70, follow_above_max: "clamp" };
const state = (follow) => ({ mode: "auto", params, target: { maximum_c: 70, source: "printer_chamber", follow } });

// 1. Warning texts with the numbers.
assert.equal(context.followWarnText(state({ requested_c: 30, applied_c: 0, status: "below_min" })),
             "Printer asks for 30 °C; below the 40 °C minimum, so no heat.");
assert.equal(context.followWarnText(state({ requested_c: 75, applied_c: 70, status: "above_max_clamped" })),
             "Printer asks for 75 °C; heating to the 70 °C maximum.");
assert.equal(context.followWarnText(state({ requested_c: 75, applied_c: 0, status: "above_max_ignored" })),
             "Printer asks for 75 °C; above the 70 °C maximum, so no heat.");
// A lower max setting is the real maximum.
assert.match(context.followWarnText(Object.assign(state({ requested_c: 65, applied_c: 0, status: "above_max_ignored" }),
                                                  { target: { maximum_c: 60, follow: { requested_c: 65, status: "above_max_ignored" } } })),
             /above the 60 °C maximum/);
// No warning: in range, no target, no follow object (old firmware or other source).
for (const f of [{ requested_c: 50, applied_c: 50, status: "in_range" },
                 { requested_c: 0, applied_c: 0, status: "no_target" }, null, undefined]) {
  assert.equal(context.followWarnText(state(f)), "");
}

// 2. The warning element shows only with a warning.
context.renderAutoFollow(state({ requested_c: 30, applied_c: 0, status: "below_min" }));
assert.equal(el("a-follow-warn").hidden, false);
assert.match(el("a-follow-warn").textContent, /30 °C; below the 40 °C minimum/);
context.renderAutoFollow(state({ requested_c: 50, applied_c: 50, status: "in_range" }));
assert.equal(el("a-follow-warn").hidden, true);

// 3. The settings form shows only with the capability, prefilled from params.
context.followRange = false;
context.renderAutoFollow(state(null));
assert.equal(el("a-follow-group").hidden, true);
context.followRange = true;
context.renderAutoFollow(state(null));
assert.equal(el("a-follow-group").hidden, false);
assert.equal(el("a-follow-min").value, "40");
assert.equal(el("a-follow-max").value, "70");
assert.equal(el("a-follow-above").value, "clamp");
assert.equal(el("a-follow-text").textContent, "Follow the printer’s chamber target when it is between 40 and 70 °C.");

// 4. An edit is kept against new snapshots until Save, and the text follows it.
el("a-follow-min").value = "45";
el("a-follow-min").listeners.input();
assert.equal(context.touched.follow, 1);
assert.match(el("a-follow-text").textContent, /between 45 and 70 °C/);
context.renderAutoFollow(state(null));
assert.equal(el("a-follow-min").value, "45", "a snapshot does not overwrite an edit");

// 5. Save sends the three fields to /settings.
el("a-follow-above").value = "ignore";
el("a-follow-save").listeners.click();
await new Promise((r) => setTimeout(r, 0));
assert.equal(requests.at(-1), "/settings?follow_min=45&follow_max=70&follow_above=ignore");
assert.equal(context.touched.follow, 0);
// The page checks the range before it sends.
requests.length = 0;
el("a-follow-min").value = "60"; el("a-follow-max").value = "50";
el("a-follow-save").listeners.click();
el("a-follow-min").value = "45.5"; el("a-follow-max").value = "70";
el("a-follow-save").listeners.click();
el("a-follow-min").value = "25";
el("a-follow-save").listeners.click();
assert.equal(requests.length, 0, "a bad range is not sent");
assert.match(el("a-follow-msg").textContent, /30/);

// 5b. A rejection shows what the device said, else the HTTP status.
let failWith = null;
context.request = (path) => { requests.push(path); return failWith ? Promise.reject(failWith) : Promise.resolve({}); };
el("a-follow-min").value = "40"; el("a-follow-max").value = "70";
failWith = { http_status: 400 };
el("a-follow-save").listeners.click();
await new Promise((r) => setTimeout(r, 0));
assert.match(el("a-follow-msg").textContent, /HTTP 400/);
assert.doesNotMatch(el("a-follow-msg").textContent, /must not be above/);
failWith = { http_status: 429, error: "auth_locked", message: "too many failed attempts" };
el("a-follow-save").listeners.click();
await new Promise((r) => setTimeout(r, 0));
assert.match(el("a-follow-msg").textContent, /too many failed attempts/);
failWith = new TypeError("Failed to fetch");
el("a-follow-save").listeners.click();
await new Promise((r) => setTimeout(r, 0));
assert.match(el("a-follow-msg").textContent, /Failed to fetch/);

// 6. Wiring: the capability, the markup and syncControls.
assert.match(html, /followRange\s*=\s*Array\.isArray\(i\.capabilities\)\s*&&\s*i\.capabilities\.indexOf\('auto_follow_range'\)\s*>=\s*0/);
for (const id of ["a-follow-warn", "a-follow-group", "a-follow-min", "a-follow-max", "a-follow-above", "a-follow-save", "a-follow-text", "a-follow-msg"])
  assert.ok(html.includes(`id="${id}"`), `missing #${id}`);
assert.match(html, /<span class="form-label">AUTO settings<\/span>/);
assert.match(html, /renderAuto\(s\); renderAutoFollow\(s\);/);

console.log("dc_ui AUTO follow range: PASS");
