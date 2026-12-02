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

// Run the real AUTO renderer against a mock DOM. The slider label and the
// engaged status must tell the user which value is which: the slider is the
// preheat target (target.requested_c), and the status names the source of
// target.effective_c (a filament zone or the bed preheat).
const code = section("  function isBedFollow(s){", "  function summary(st, s){")
  + "\n" + section("  function renderAuto(s){", "  function renderDry(s){");

const els = {};
function el(id) {
  if (!els[id]) {
    els[id] = {
      id, hidden: false, disabled: false, checked: false, textContent: "", innerHTML: "",
      className: "", attrs: {},
      setAttribute(k, v) { this.attrs[k] = v; },
      closest() { return el(id + ":group"); },
      querySelector() { return el(id + ":child"); },
      classList: { toggle() {} },
    };
  }
  return els[id];
}
const context = {
  $: el,
  document: { getElementById: el },
  setAction: () => {},
  setStatus: (id, text) => { el(id).textContent = text; },
  Math, Number, String,
};
vm.runInNewContext(code, context, { filename: "dc_ui-auto.js" });

function state({ source = "prusa", filament = true, engaged = true, requested = 60,
                 effective = 60, material, bambuFilament, targetSource }) {
  const environment = { control_source: source, source_has_filament: filament,
                        auto_engaged: engaged, moonraker_connected: true,
                        klipper_helper_present: false };
  if (material) environment.material = material;
  if (bambuFilament) { environment.bambu_printing = true; environment.bambu_filament = bambuFilament; }
  const target = { requested_c: requested, effective_c: effective };
  if (targetSource) target.source = targetSource;
  return { mode: "auto", environment, params: {}, target };
}
// The status reads the armed option from the state (params.auto_follow_bed).
function render(s, followBed) {
  s.params.auto_follow_bed = followBed;
  el("a-follow-bed").checked = followBed;
  context.renderAuto(s);
  return { label: el("a-target-label").textContent, status: el("a-status").textContent,
           aria: el("a-range").attrs["aria-label"] };
}

// The bug report: preheat target 60, PETG zone 55. Both numbers are on screen,
// so each must say what it is.
let r = render(state({ requested: 60, effective: 55, material: "PETG" }), true);
assert.equal(r.label, "Preheat target");
assert.equal(r.aria, "Preheat target");
assert.match(r.status, /55 °C/);
assert.match(r.status, /PETG filament zone/);
assert.doesNotMatch(r.status, /preheat/i);

// Bed preheat: no filament yet, so the chamber uses the preheat target.
r = render(state({ requested: 60, effective: 60 }), true);
assert.match(r.status, /60 °C/);
assert.match(r.status, /bed preheat/);

// No preheat: AUTO engages only on a zone. Bambu reports bambu_filament.
r = render(state({ requested: 60, effective: 45, material: "PLA" }), false);
assert.match(r.status, /45 °C/);
assert.match(r.status, /PLA filament zone/);
r = render(state({ source: "bambu", requested: 60, effective: 50, bambuFilament: "ASA" }), true);
assert.match(r.status, /ASA filament zone/);

// Same value from both sources: the state cannot tell which one, so say both.
r = render(state({ requested: 55, effective: 55, material: "PETG" }), true);
assert.match(r.status, /55 °C/);
assert.match(r.status, /PETG filament zone/);
assert.match(r.status, /bed preheat/);

// A bed-follow source (no filament type): the slider is the chamber target.
r = render(state({ filament: false, requested: 50, effective: 50 }), false);
assert.equal(r.label, "Chamber target");
assert.equal(r.aria, "Chamber target");
assert.match(r.status, /50 °C/);

// The texts under the slider refer to the preheat target, not "chamber target".
const autoPage = section('<section class="page-only mode-controls" data-page-content="auto"', "</section>");
assert.ok(autoPage.includes('id="a-target-label"'), "slider label needs an id");
assert.ok(!/chamber target (shown )?above/i.test(section("  function renderAuto(s){", "  function renderDry(s){")),
          "renderAuto texts must say preheat target");
assert.ok(!/chamber target (shown )?above/i.test(autoPage), "AUTO page texts must say preheat target");

// Firmware that reports target.source: the page uses it and does not guess.
// The printer's own chamber target (PrusaLink target_chamber) replaces the zone.
r = render(state({ requested: 60, effective: 50, material: "ASA", targetSource: "printer_chamber" }), true);
assert.match(r.status, /50 °C/);
assert.match(r.status, /printer’s chamber target/);
assert.doesNotMatch(r.status, /zone|preheat/);
// Effective target 0 with the printer as source: no target, or no print (the
// firmware follows the printer target only during a print). AUTO is armed and
// waits. The text must not claim that the printer has no target.
r = render(state({ engaged: false, requested: 60, effective: 0, material: "ASA",
                   targetSource: "printer_chamber" }), true);
assert.match(r.status, /^Armed/);
assert.match(r.status, /waiting for a print with a chamber target/);
assert.doesNotMatch(r.status, /printer has no chamber target/);
// Equal values: target.source tells the two sources apart.
r = render(state({ requested: 55, effective: 55, material: "PETG", targetSource: "bed_preheat" }), true);
assert.match(r.status, /from bed preheat\.$/);
r = render(state({ requested: 55, effective: 55, material: "PETG", targetSource: "filament_zone" }), true);
assert.match(r.status, /PETG filament zone\.$/);
assert.doesNotMatch(r.status, /preheat/);
// With a printer chamber target, the description names the printer, not the zones.
render(state({ requested: 60, effective: 50, targetSource: "printer_chamber" }), false);
assert.match(el("a-desc").innerHTML, /printer sends its own chamber target/);

// The hook for more target sources is one function.
assert.ok(html.includes("function autoTargetSource(s){"), "missing autoTargetSource()");

console.log("dc_ui AUTO target labels: PASS");
