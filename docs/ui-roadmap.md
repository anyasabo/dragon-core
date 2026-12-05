# Web UI roadmap: the DragonBreath control page

**Replaced on 2026-12-05.** A new UI for DragonBreath only replaces this page. The plan is `docs/ui-roadmap.md` in the DragonBreath fork (`fork` 2aec122). This file stays as research: its findings and measurements are inputs to that plan.

## Goal and use

This roadmap tells the order of the work on the web UI of the chamber heater. The UI is one file, `components/dc_ui/www/app.html`. The DragonBreath firmware serves it from flash as one gzip file.

The priorities come from the brief in `CLAUDE.md`. They rule the order of the phases:

1. A correct state and safety.
2. Accessibility: WCAG 2.2 AA in the light and the dark theme.
3. Maintainability.
4. A plain, familiar appearance.

Phase 1 comes first, but it is not priority 1. It gives the tests and the tools that make each later change safe to review.

How to use the roadmap:

- Commit each item on the `fork` branch, as one or more commits. Do the items of a phase in the order of their IDs, unless the dependencies of an item allow a different order. The items are not pull requests.
- Before you start an item, read its dependencies and its owner decision. If the owner did not make the decision, stop and ask.
- Write the test of the item first. Make sure that the test fails. Then make the change.
- Each line reference is to `app.html` at fork commit [6d01297][app-root], unless the reference names a different file. After the source split (F3), find the code by the function name.
- The measurements are in the section "Measurements". The IDs M1 to M6 refer to them.
- If two agents work at the same time, each uses its own branch `anya/ui-ITEM` (for example `anya/ui-f1`) and merges it into `fork`.
- Never send a request to the real heater or to a different LAN device. Use the fixtures and the mocks. Only the owner captures new fixtures from the heater.

Sizes: S is less than one day of work, M is one to three days, L is more than three days.

The research base is the review of 2026-12-05 (`~/dotfiles/todo/prusa/dragonbreath/ui-review.md`, 26 findings). This roadmap includes the findings that the code and the measurements confirm.

## Owner decisions

These decisions block items. The item that each decision blocks is in parentheses. If the owner agrees, the recommendation is the default.

| ID | Decision | Recommendation | Blocks |
|----|----------|----------------|--------|
| OD1 | Merge `anya/boot-mode` of DragonBreath into the fork branch and flash it. | Decided (Anya, 2026-12-05): yes. It is in DragonBreath `fork` f304f50. Anya flashes it after the current print. | S8 |
| OD2 | Keep the build output `www/app.html` in git, or run Node in the ESP-IDF build. | Keep it in git. If it is not current, CI fails. Then the firmware build does not need Node. | F3 |
| OD3 | The bundler: Vite or esbuild. | Vite with `vite-plugin-singlefile`. It gives the build and the dev server in one tool. | F3, F4 |
| OD4 | The view layer: plain TypeScript with DOM calls, or Preact (about 4 to 5 KB gzip). | Preact with TSX for new DragonBreath components. A view made from the state stops the stale texts. | S2 |
| OD5 | The other four products (DragonVent, DragonStatus, DragonWheeze, DragonPWR) stay in the bundle, or the build makes a DragonBreath-only file. | Keep them in the bundle for now. Give them no new work. | F3 |
| OD6 | The dashboard temperature presets: a confirmation dialog, or remove them. | A confirmation dialog. | S6 |
| OD7 | The release check in the browser (a request to `api.github.com`): remove it, or make it a setting that is off by default. | Decided (Anya, 2026-12-05): a setting, on by default. The page checks at most once a day, not at each load. | V4 |
| OD8 | The transport of the read token: a session cookie, as the review proposes. | The session cookie (`HttpOnly`, `SameSite=Strict`). `EventSource` cannot send a header. | V3 |
| OD9 | The hosts in `frame-ancestors` for the Fluidd iframe. | Decided (Anya, 2026-12-05): not now. Send `frame-ancestors 'none'` and remove the iframe CSS. Later, for Klipper users: a setting with a list of hosts that can embed the page. | V2 |
| OD10 | The redesign to one main screen with a mode control (Off, Auto, Manual, Dry). | Yes, after the accessibility phase. | D3 |
| OD11 | A short temperature history on the device (for example 30 min at 10 s). | Decided (Anya, 2026-12-05): no. The chart shows only the live data since the page opened. The page does not link to Grafana. | D2 |
| OD12 | The languages after English, and where the catalogs go (in the gzip file or as separate files). | English only until a translator volunteers. Keep each catalog as a separate file. | I4 |

## Phase 1: foundations

These items do not change the behavior of the page. They make each later change safe.

### F1. Real-browser tests with fixtures

- **Problem:** The tests cut JavaScript out of the HTML with string markers and run it in `node:vm` with a fake DOM ([check_ui_auto_labels.mjs][t-check_ui_auto_labels-file]). They cannot find an error in the layout, the CSS, the focus or the accessibility. A move of the code breaks them.
- **Evidence:** All seven `tests/check_ui*.mjs` files use string markers. The bugs that M4 shows passed these tests.
- **Change:**
  - Add a Node project in `components/dc_ui/web/` with `package.json`, `package-lock.json` and `.node-version`. Use the latest stable Node and `@playwright/test`.
  - Add fixtures in `web/fixtures/`. Start from the scrubbed capture in Appendix A. Add one fixture for each scenario: OFF after a boot while the printer heats the bed, AUTO armed, AUTO engaged, Manual timed, Dry, fault latched, inhibited.
  - Add a mock layer that answers each request with `page.route()`. It answers each GET from the fixtures. It records each POST. It refuses each request to a different host.
  - Add a capture script `web/scripts/capture-fixtures.mjs HOST`. It sends GET requests only and scrubs `device_id` and `boot_id`. Only the owner runs it.
  - Add the npm scripts `e2e` and `check`. Add a job `ui` to `.github/workflows/host-tests.yml`. It runs `npm ci` and `npm run check`.
  - In the devspace, use Chrome for Testing from `$DEVSPACE_DEPS` through the environment variable `CHROME_PATH`. In CI, use the Chromium of Playwright.
- **Acceptance:**
  - For each fixture, a test opens the page and asserts the visible text of `#db-status`, `#db-summary` and `#db-target`.
  - A test asserts the body of the `power_on` command that a click on a preset sends.
  - If the page sends a request to a host that is not the mock host, a test fails.
  - `npm run check` passes locally and in CI. The job reads the Node version from `.node-version`.
- **Test first:** A test of the current dashboard text for the fixture "OFF while the printer heats the bed". It expects "Idle" (M4). The test documents the current behavior, so it passes at once. Later items change the expectation.
- **Depends on:** nothing.
- **Repos:** dragon-core.
- **Size:** M.

### F2. Accessibility gate with axe-core

- **Problem:** No check finds an accessibility error before a merge. M2 shows 4 rule violations on each page and 1 more on two pages.
- **Change:**
  - Add `@axe-core/playwright` to the F1 tests. Scan each page (Dashboard, Manual, AUTO, Dry, Settings) in the light and the dark theme, at 1280 px and at 390 px. Use the tags `wcag2a`, `wcag2aa`, `wcag21a`, `wcag21aa` and `wcag22aa`.
  - Keep the current violations in `web/e2e/axe-baseline.json`, with the node count of each rule on each page.
  - If a new rule fails, or if the node count of a rule increases, fail the test. If a count decreases and the baseline file stays the same, also fail the test. Then the baseline goes down with each fix.
- **Acceptance:** The gate fails on a page with a new `<input>` that has no label. The baseline file agrees with M2.
- **Test first:** Add an input with no label to a test copy of the page. The gate must fail.
- **Depends on:** F1.
- **Repos:** dragon-core.
- **Size:** S.

### F3. Source split and a build step

- **Problem:** One file of 3555 lines has the CSS, the markup and the script of five products. The script is ES5 `var` code in one closure. The products share the global state (`product`, `last`, `rev`).
- **Evidence:** M1: the script is 120,050 bytes (34,849 gzip), the CSS is 42,873 bytes. The DragonBreath markup is 34,719 bytes.
- **Owner decision:** OD2, OD3, OD5.
- **Change:**
  - Move the code to `web/src/` without a change of behavior: one CSS file, one HTML template, and ES modules. Make one module for the shared transport and one module for each product.
  - The build writes one file, `components/dc_ui/www/app.html`, with the script and the CSS inline. Keep `components/dc_ui/CMakeLists.txt` as it is. It gzips that file.
  - Add the npm scripts `build` and `check:built`. The second script builds. If `www/app.html` is different from the file in git, it fails.
  - Add a size budget. If the output is more than 64 KiB after `gzip -9 -n`, fail. Print the change in bytes in the CI log. The current size is 58,402 bytes (M1).
  - Port each `tests/check_ui_*.mjs` test to a Playwright test (behavior) or a unit test of a module (logic). Then delete the old files and the `node tests/check_ui.mjs` step.
  - Keep `npm audit` as a warning. It must not fail the build.
- **Acceptance:**
  - All F1 and F2 tests pass before and after the move, with no change to the tests.
  - If a person edits `www/app.html` by hand, or forgets the build, CI fails.
  - If the gzip size is more than the budget, CI fails.
  - No test reads the HTML with a string marker.
- **Test first:** The `check:built` step on a branch with a changed source and an old `www/app.html`. It must fail.
- **Depends on:** F1, F2.
- **Repos:** dragon-core.
- **Size:** L.

### F4. Dev server with mocks

- **Problem:** The only way to see a change is a firmware flash or a one-off script. An agent must never use the real heater.
- **Change:**
  - Add the npm script `dev`. It starts the dev server of the bundler on `127.0.0.1` only.
  - Add MSW handlers in `web/mocks/` that answer from the F1 fixtures. Select the fixture with a query parameter, for example `?fixture=off-printing`.
  - The event stream sends the fixture as a `state` event, then a `telemetry` event each 2 s. If the installed version of MSW supports server-sent events, use it. Otherwise, serve the stream from a dev-server middleware.
  - Use the same handlers in the Playwright tests. Then the dev server and the tests use one mock.
  - Add a fixture that stops the stream, and a fixture that fails each request. S3 needs them.
- **Acceptance:** `npm run dev` shows each fixture in a browser. The Chrome DevTools MCP of the project (`.mcp.json`) can open the page. The Playwright tests use the MSW handlers.
- **Test first:** A Playwright test that loads `?fixture=fault` and expects the text "Fault".
- **Depends on:** F3.
- **Repos:** dragon-core.
- **Size:** M.

### F5. Strict types and a schema of the state

- **Problem:** No type describes `/api/v2/state`. The code reads fields that the firmware does not always send, for example `s.environment.auto_engaged`. A missing field gives `undefined` with no error.
- **Change:**
  - Add a JSON Schema of the state that the UI reads: `web/schema/dragonbreath-state.schema.json`.
  - Generate `web/src/api/state.d.ts` from the schema with `json-schema-to-typescript`. Keep the generated file in git. If it is not current, CI fails.
  - Check each fixture against the schema with `ajv` in the unit tests.
  - Add `tsconfig.json` with `strict`, `noUncheckedIndexedAccess`, `exactOptionalPropertyTypes`, `noImplicitOverride` and `noFallthroughCasesInSwitch`. Add the npm script `typecheck` (`tsc --noEmit`).
  - Change the shared transport and the DragonBreath modules to TypeScript. Keep the other four product modules as JavaScript with no type check (OD5). List them in `tsconfig.json` as excluded.
- **Acceptance:** `npm run typecheck` passes with no `any` and no `@ts-ignore` in the DragonBreath modules. A fixture with a wrong field type fails the unit test.
- **Test first:** A unit test that checks a fixture with `"mode": 3`. It must fail.
- **Depends on:** F3.
- **Repos:** dragon-core.
- **Size:** L.

### F6. Linters

- **Problem:** No linter runs on the UI code. M4 shows swallowed errors. The AUTO settings form uses the classes `form-control` and `form-text`, and no CSS rule defines them ([app.html:860-868][a-app-860-868]).
- **Change:**
  - ESLint in `eslint.config.js` with `typescript-eslint` `strictTypeChecked`. Turn on `@typescript-eslint/no-empty-function` and `@typescript-eslint/no-floating-promises`. Then an empty `.catch(function(){})` fails.
  - `eslint-plugin-no-unsanitized` for `innerHTML` and `insertAdjacentHTML`. The current code has 11 `innerHTML` assignments.
  - `eslint-plugin-compat` with the Browserslist query `baseline widely available`.
  - Stylelint with `stylelint-config-standard`.
  - `html-validate` for the HTML template.
  - A unit test for classes. If the template uses a class that no CSS rule defines, the test fails. Keep a short list of the classes that only the script uses.
  - Keep the current findings in a baseline, as F2 does. A new finding fails CI.
- **Acceptance:** `npm run lint` runs all the linters. A new empty `catch` handler fails. The class test finds `form-control`.
- **Test first:** The class test. It must fail on `form-control` and `form-text`.
- **Depends on:** F3, F5.
- **Repos:** dragon-core.
- **Size:** M.

## Phase 2: correct state and safety

We own the firmware and the page. If the API does not fit what the page needs, change the API. Do not make the page guess. Change the firmware, `docs/api-v2.md`, the contract check and the page in the same item. We also own the metrics and the Grafana dashboards. If a metric name or label does not make sense, change it, and change the dashboard (`~/dotfiles/homeserver/files/monitoring/dashboards/dragonbreath.json`) at the same time.

### S1. Firmware: action, reason and printer state in `/api/v2/state`

- **Problem:** The page guesses what the heater does and why from many fields ([app.html:1928-1971][a-app-1928-1971]). The guesses gave stale texts. The firmware does not send the print state. When AUTO is not armed, the firmware does not send the source of the target.
- **Change:** Add these fields to `state_json()` ([pb_httpd.c:257-447 in DragonBreath fork 72a29ff][dbf-pb_httpd-257-447]) and to `docs/api-v2.md`:
  - `status.action`: `idle`, `waiting`, `heating`, `holding`, `cooling_down`, `filtering`, `drying` or `fault`.
  - `status.reason`: one code, or `null` while the heater heats. Examples: `mode_off`, `no_print`, `printer_offline`, `no_printer_target`, `target_below_follow_min`, `target_above_follow_max`, `fault_latched`, `inhibited`, `helper_owns_heat`, `at_target`.
  - `environment.printer_state`: `printing`, `paused`, `idle`, `offline` or `unknown`.
  - `environment.printer_chamber_target`: a boolean in all modes. If the printer sends a chamber target, it is `true`.
- **Acceptance:** The host tests of the policy cover each action and each reason. `tests/check_api_v2_contract.sh` checks the new fields. The F5 schema in dragon-core adds the fields as optional.
- **Test first:** A host test of a pure function `pb_status_from_snapshot()`. For mode OFF with the printer printing, it expects `idle` and `mode_off`.
- **Depends on:** nothing. Start it early, in parallel with phase 1.
- **Repos:** DragonBreath (fork branch), dragon-core (schema only).
- **Size:** M.

### S2. One status model and a mode line

- **Problem:** The dashboard does not show the mode. Mode OFF shows "Idle", and AUTO armed shows "Waiting". The two screens differ only in the color of a dot and in one row.
- **Evidence:** M4: the fixture "OFF while the printer heats the bed to 110 °C" shows "Idle" and "Heater disabled. Monitoring remains active.". The controller row shows a dash. [app.html:1928-1956][a-app-1928-1956].
- **Owner decision:** OD4.
- **Change:**
  - Add a pure, typed function `deriveStatus(state)`. It returns `mode`, `action`, `target` (value and source) and `reason`. If the state has the S1 fields, use them. If not, derive the values as `displayState()` does now.
  - At the top of the status card, show four rows with labels: Mode, Action, Target, Reason. Examples: "Mode: Off", "Action: idle", "Target: none", "Reason: the mode is Off".
  - Put the action line in a `role="status"` element, so that a screen reader announces a change.
  - Remove the progress bar. It starts at 0 °C, so 27 °C of 60 °C shows 45 % ([app.html:2599-2603][a-app-2599-2603]).
- **Acceptance:**
  - For each fixture, a unit test of `deriveStatus()` gives the expected four values.
  - For each fixture, a Playwright test reads the four rows by their labels.
  - The word "Idle" is never the only text for mode OFF.
- **Test first:** Change the F1 test of the fixture "OFF while the printer heats the bed". Expect "Mode: Off". It must fail.
- **Depends on:** F5. S1 is optional: the function works without it.
- **Repos:** dragon-core.
- **Size:** M.

### S3. Stale and offline data

- **Problem:** The page shows old data with no mark. If the event stream stops with no error, the page shows "Online" and "Heating" for as long as the stream stays open. If the device is offline, the page keeps the old temperature and status. Only the dot changes color, and the text "Offline" is hidden by CSS.
- **Evidence:** M4, probes "stale stream" and "offline". The code has no timer for the age of the data ([app.html:2745-2751][a-app-2745-2751]). `.connection span{ display: none; }` ([app.html:127][a-app-127]).
- **Change:**
  - Keep the time of the last state or telemetry event. If no event comes for 10 s (5 telemetry periods), mark the data stale.
  - When the data is stale, show a banner: "No data from the heater since 21:30:05. The values below are old." Show the values in a muted style with the label "last known".
  - Then close the event stream and start the poll fallback.
  - Show the connection state as visible text in the rail or the header: "Online", "No data for 25 s", "Offline".
  - When the data is stale, keep Stop active. Disable the other commands until fresh data comes.
- **Acceptance:**
  - With the stream fixture that stops, the banner shows within 12 s. The status text does not say "Heating" without the label "last known".
  - With the fixture that fails each request, the visible text says "Offline".
  - When data comes again, the banner goes away and the commands are active.
- **Test first:** The M4 probe "stale stream" as a Playwright test with a fake clock (`page.clock`). Expect the banner after 10 s. It must fail.
- **Depends on:** F4, S2.
- **Repos:** dragon-core.
- **Size:** M.

### S4. Feedback for each command

- **Problem:** A failed command shows nothing. The user does not know that the heater did not change.
- **Evidence:** M4, probe "failed command": Clear fault, a preset and Filter with HTTP 500 change no visible text. The code: `zoneSet()` ignores `r.ok` ([app.html:2010-2017][a-app-2010-2017]), Clear fault ([app.html:2827][a-app-2827]), Filter ([app.html:2833-2835][a-app-2833-2835]), `powerOn()` ([app.html:2651-2654][a-app-2651-2654]) and `setOff()` ([app.html:2655-2661][a-app-2655-2661]) have empty `catch` handlers.
- **Change:**
  - Add one helper `runCommand(control, promise)`. It disables the control and shows "Sending…" next to it. On success, it waits for a state that shows the change, then shows the result. On an error, it shows the `message` of the API next to the control, and how to fix it.
  - Use the helper for each command and each save in the DragonBreath surface.
  - Use a `role="status"` element for the result and `role="alert"` for an error.
- **Acceptance:** For each command button, a Playwright test with HTTP 500 finds an error text next to the button. A test with HTTP 200 finds "Sending…", then the result. The F6 rule finds no empty `catch` handler in the DragonBreath modules.
- **Test first:** The M4 probe "failed command" for Clear fault, as a Playwright test. It must fail.
- **Depends on:** F6, S2.
- **Repos:** dragon-core.
- **Size:** M.

### S5. Dialogs and the sign-in form

- **Problem:** The page uses `prompt()` and `confirm()`. These native dialogs stop the script and the event handlers. On a LAN with a control token, each page load opens a token prompt, because `GET /api/v1/provisioning` gives 403. A Cancel deletes the stored token.
- **Evidence:** M4, probe "403 at load": one `prompt` "Control token". `prompt()` at [app.html:1571][a-app-1571], [app.html:1736][a-app-1736] and [app.html:2629][a-app-2629]. `localStorage.removeItem('db_tok')` before the prompt at [app.html:1570][a-app-1570] and [app.html:2628][a-app-2628]. The page loads the provisioning data at each start ([app.html:3520-3522][a-app-3520-3522]). `confirm()` at [app.html:1768][a-app-1768], [app.html:3379][a-app-3379], [app.html:3416][a-app-3416], [app.html:3423-3424][a-app-3423-3424] and [app.html:3434][a-app-3434].
- **Change:**
  - Add one dialog component on `<dialog>` with `showModal()`. It has a title, a text, a cancel button and a button that names the action.
  - On a 403, show a sign-in form in the page. Use a password input with a visible label and `autocomplete="current-password"`. Allow paste (WCAG 3.3.8). After the sign-in, send the first request again, once.
  - A Cancel keeps the stored token.
  - Load `/api/v1/provisioning` only in two cases: the setup panel opens, or `/api/v2/info` says that the device is in AP mode.
  - Replace each `confirm()` with the dialog. A factory reset needs the typed word "reset".
- **Acceptance:** No `prompt(` or `confirm(` is in the source (an ESLint `no-restricted-globals` rule). A page load with a 403 on provisioning opens no dialog. A command with a 403 shows the sign-in form. After the sign-in, the command goes once. Axe finds no violation in the open dialog.
- **Test first:** The M4 probe "403 at load" as a Playwright test. Expect zero dialogs. It must fail.
- **Depends on:** F6.
- **Repos:** dragon-core.
- **Size:** M.

### S6. No heat from one tap, and a real Filter toggle

- **Problem:**
  - One tap on a temperature preset starts Manual heat at once. From AUTO, it ends AUTO and starts a run of 12 h, with no question and no feedback.
  - The Filter button only turns on. After the first tap it is disabled. Only Stop turns the filter off, and Stop also ends AUTO.
- **Evidence:** M4, probe "preset from AUTO": one tap sends `{"name":"power_on","target_c":60,"hours":12}` with no dialog. [app.html:2771-2773][a-app-2771-2773]. Filter: [app.html:2532-2544][a-app-2532-2544] and [app.html:2655-2661][a-app-2655-2661].
- **Owner decision:** OD6.
- **Change:**
  - Label the preset row "Manual heat". A tap on a preset opens the S5 dialog. Its question is `Start Manual heat at 60 °C for 12 h?`. If AUTO is armed, the dialog also says `This turns AUTO off.`. The confirm button says "Start Manual heat".
  - Make Filter a toggle with `aria-pressed`: "Filter on" and "Filter off". A tap sends `filter` with 100 or 0. Stop does not change the filter.
  - If the device does not allow the filter now (heating or cooldown), keep the button active. Show the reason next to it after a tap.
- **Acceptance:** A tap on a preset sends no command until the user confirms. Escape and Cancel send nothing. A second tap on Filter sends `percent: 0`. Stop sends only `off`.
- **Test first:** The M4 probe "preset from AUTO" as a Playwright test. Expect no POST before the confirmation. It must fail.
- **Depends on:** S4, S5.
- **Repos:** dragon-core.
- **Size:** M.

### S7. Attention banners

- **Problem:** Nothing told the owner that the heater was OFF after a power loss while the printer printed ASA (the incident of 2026-12-04). A fault shows only in a detail row.
- **Evidence:** M4: the fixture "OFF while the printer heats the bed to 110 °C" shows no warning. The state has `reset_reason` ([pb_httpd.c:265-266 in DragonBreath fork 72a29ff][dbf-pb_httpd-265-266]) and `environment.bed_target_c`. `GET /api/v2/health` has `uptime_ms`.
- **Change:** Add one banner area at the top of the main area. Each banner has a text and one fix button. Use `role="alert"` for a fault and `role="status"` for the others. Banners:
  - Fault latched: "The heater stopped: REASON." Button: "Clear fault".
  - The printer prints and the heater is not in AUTO: "The printer prints ASA, but the heater is Off." Button: "Arm AUTO". Until S1 is on the device, use the data that the state has: "The printer bed heats to 110 °C, but the heater is Off." Do not guess a print.
  - A restart in the last 30 min: "The heater restarted at 21:30 (power loss). It started in Off." Use `reset_reason`, `uptime_ms` and `params.boot_mode`.
  - Stale data (from S3).
- **Acceptance:** For each banner, a Playwright test with a fixture finds the banner text and the button. A click on "Arm AUTO" sends the `auto` command through the S4 helper. A state with no attention shows no banner.
- **Test first:** The fixture "OFF while the printer heats the bed" expects the banner. It must fail.
- **Depends on:** S2, S3, S4. Optional: S1.
- **Repos:** dragon-core.
- **Size:** M.

### S8. Boot mode setting

- **Problem:** The firmware has a boot mode setting, `boot_mode`, with the values `off`, `auto` and `last`. `GET` and `POST /settings` have it ([pb_httpd.c:895-903 in DragonBreath anya/boot-mode 04ce0d6][dbm-pb_httpd-895-903]). The state has it in `params.boot_mode` ([pb_httpd.c:259 in DragonBreath anya/boot-mode 04ce0d6][dbm-pb_httpd-259]). The UI has no control for it.
- **Owner decision:** OD1.
- **Change:**
  - Add a group "After a power loss" in Settings. It has three radio buttons:
    - "Stay off" (`off`, the default).
    - "Arm AUTO" (`auto`).
    - "Arm AUTO again after a power loss in AUTO" (`last`).
  - Add one sentence under the group: "Manual and Dry never start again after a restart. A latched fault keeps the heater off."
  - Save with `POST /settings?boot_mode=VALUE` through the S4 helper. Show the value that the device sends back.
  - If `GET /settings` has no `boot_mode`, hide the group.
- **Acceptance:** A fixture with `boot_mode` shows the group with the correct value. A fixture without it hides the group. A save sends one POST with the correct query. An error shows next to the group. Axe finds no violation in the group.
- **Test first:** A Playwright test that expects the group with the value "Stay off". It must fail.
- **Depends on:** S4, OD1.
- **Repos:** dragon-core.
- **Size:** S.

### S9. AUTO texts and labels that agree with the source

- **Problem:** On this printer, AUTO follows the chamber target of the printer. The AUTO page tells about filament zones and the bed preheat, which never apply then. The button "Preheat from bed, then follow filament" arms AUTO, but its label is wrong. The Filament zones card says "zones apply only in AUTO". The AUTO text says that the zones are "on the dashboard", but they are in Settings.
- **Evidence:** M4: in all fixtures that are not AUTO, the AUTO button says "Preheat from bed, then follow filament". [app.html:826][a-app-826], [app.html:867-869][a-app-867-869], [app.html:937][a-app-937].
- **Change:**
  - Select the AUTO text from `environment.printer_chamber_target` (S1). If the printer sends a chamber target, say: "AUTO heats to the chamber target of the printer during a print."
  - Name the buttons "Arm AUTO" and "Turn AUTO off". Use the same names in the banners, the dialogs and the results.
  - When the bed preheat option and the zone note do not apply, hide them.
- **Acceptance:** A fixture with a printer chamber target shows the chamber text and the button "Arm AUTO". A fixture without it shows the filament text. No text says "on the dashboard" for the zones.
- **Test first:** A Playwright test with the fixture "AUTO, printer chamber target". It expects "Arm AUTO". It must fail.
- **Depends on:** S1, S2.
- **Repos:** dragon-core.
- **Size:** S.

## Phase 3: accessibility (WCAG 2.2 AA)

Each item removes rules from the F2 baseline. At the end of the phase, the baseline is empty.

### A1. Text contrast

- **Problem:** `--muted-foreground` is `rgb(26 28 31 / 49.4%)` in the light theme ([app.html:31][a-app-31]). On the card, the contrast is 3.17:1. The minimum for normal text is 4.5:1 (WCAG 1.4.3). The headings, hints and notes use it.
- **Evidence:** M2: 8 to 20 `color-contrast` nodes on each page in the light theme. The dark theme passes.
- **Change:** Change the light value to an opaque color with at least 4.5:1 on the card and on the page background. An alpha of 62 % gives about 4.6:1. Check the borders and the focus ring for 3:1 (WCAG 1.4.11).
- **Acceptance:** Zero `color-contrast` nodes in the F2 scan, in both themes, on all pages.
- **Test first:** Remove `color-contrast` from the baseline. The gate must fail.
- **Depends on:** F2.
- **Repos:** dragon-core.
- **Size:** S.

### A2. Navigation with visible labels

- **Problem:**
  - The rail has icons only, with no visible text ([app.html:704-708][a-app-704-708]). The icon of AUTO is the usual "refresh" icon.
  - The rail buttons use `aria-selected`, which a plain button does not support (WCAG 4.1.2).
  - The connection `div` has an `aria-label` and no role ([app.html:703][a-app-703]).
  - The SVG icons in the buttons have no `aria-hidden`, so the accessibility tree shows an unnamed image in each button.
- **Evidence:** M2: `aria-allowed-attr` (critical, 5 nodes) and `aria-prohibited-attr` (serious, 1 node) on each page. M5: the rail has no visible text.
- **Change:** Put a text label under each icon: Dashboard, Manual, AUTO, Dry, Settings. Use `aria-current="page"` on the active button. Remove `aria-label` from the connection element and give it visible text (S3). Add `aria-hidden="true"` to each decorative SVG.
- **Acceptance:** Zero `aria-allowed-attr` and `aria-prohibited-attr` nodes. A test reads the visible label of each rail button. The accessibility snapshot has no unnamed `img` in a button.
- **Test first:** A Playwright test that finds the button by its visible text "Manual". It must fail.
- **Depends on:** F2, S3.
- **Repos:** dragon-core.
- **Size:** S.

### A3. Labels for each input and button

- **Problem:**
  - The six zone inputs have no label ([app.html:2024-2028][a-app-2024-2028]).
  - The four preset inputs have only an `aria-label` ("Preset 1").
  - At a width of 600 px or less, CSS hides the text of the Filter button, so the button has no name ([app.html:244-247][a-app-244-247]).
  - The zone inputs remove the focus outline ([app.html:447][a-app-447]).
- **Evidence:** M2: `label` (critical, 6 nodes) on Settings, and `button-name` (critical, 1 node) on the Dashboard at 390 px.
- **Change:** Connect each zone name to its input with `<label for>`. Give each preset input a visible label. Keep the Filter text visible at all widths. Use the shared `:focus-visible` outline on the zone inputs.
- **Acceptance:** Zero `label` and `button-name` nodes. A keyboard test finds a visible outline on each zone input.
- **Test first:** Remove `label` from the baseline. The gate must fail.
- **Depends on:** F2.
- **Repos:** dragon-core.
- **Size:** S.

### A4. Headings, landmarks and the chart text

- **Problem:** The page has no `<h1>`. All headings on the Dashboard are `<h3>` (M5). The chart is an image with a fixed label, so a screen reader user does not get the trend ([app.html:726-736][a-app-726-736]).
- **Change:**
  - Add one `<h1>` with the device name. Use `<h2>` for the cards.
  - Give each page a heading.
  - Give the chart a text summary next to it, for example "Last 4 min: 27.1 to 48.9 °C, rising".
  - If the navigation becomes longer than the rail of five buttons, add a skip link.
- **Acceptance:** A test reads the heading tree: one `h1`, then `h2`. The chart has a visible or a visually hidden text summary that changes with the data.
- **Test first:** A Playwright test that expects one `h1`. It must fail.
- **Depends on:** F2.
- **Repos:** dragon-core.
- **Size:** S.

### A5. Manual accessibility check

- **Problem:** Automatic tools find only a part of the barriers. A score of 100 is not WCAG conformance.
- **Change:** Do the manual checks of the accessibility skill on the Dashboard, a command, a dialog and Settings:
  - Use the keyboard only.
  - Use VoiceOver on iOS or TalkBack on Android.
  - Zoom the text to 200 %.
  - Turn on reduced motion.
  - Use the forced-colors mode of Windows or the emulation of Chrome.

  Write the steps and the results in `components/dc_ui/web/ACCESSIBILITY.md`. Repeat the check after D3.
- **Acceptance:** The file lists each check, the date, the device and the result. Each failure has an issue or a follow-up item.
- **Test first:** Not applicable. This item is a manual audit. The automated tests in F2 stay the gate.
- **Depends on:** A1 to A4, S2 to S7.
- **Repos:** dragon-core.
- **Size:** S.

## Phase 4: translation support

### I1. One message catalog

- **Problem:** All text is English in the HTML and in the script, for example `summary()` ([app.html:1961-1971][a-app-1961-1971]). A translation is not possible.
- **Change:**
  - Move each user text of the DragonBreath surface to `web/src/i18n/en.json`. Use keys and named values, for example `"banner.offWhilePrinting": "The printer prints {material}, but the heater is Off."`
  - Add a function `t(key, values)`. Use `Intl.PluralRules` for plurals.
  - Select the catalog from `navigator.languages`, with English as the fallback.
  - Add an ESLint rule that fails on a string literal in a DOM text call, for example `eslint-plugin-i18next` `no-literal-string` in markup mode.
- **Acceptance:** The lint rule passes on the DragonBreath modules. If a key is missing in `en.json`, or if `en.json` has a key that no code uses, a unit test fails.
- **Test first:** The unit test for missing keys, with one key used in code and absent from the catalog. It must fail.
- **Depends on:** F6, S2 to S9.
- **Repos:** dragon-core.
- **Size:** M.

### I2. `Intl` for numbers, units, times and durations

- **Problem:**
  - Numbers use `toFixed()`, so the decimal mark is always a period. The code has 11 calls of `toFixed()`.
  - The event log shows the time since boot in ms ([app.html:3391-3395][a-app-3391-3395]), not a clock time.
  - Only °C is possible.
- **Change:**
  - Use `Intl.NumberFormat` with `style: "unit"` and `unit: "celsius"` or `"fahrenheit"`.
  - Use `Intl.DateTimeFormat` for clock times and `Intl.RelativeTimeFormat` for "2 min ago".
  - Use `Intl.DurationFormat` for the remaining time. It is Baseline 2025, not "widely available". If the F6 compat rule rejects it, use `Intl.NumberFormat` with the units `hour` and `minute`.
  - Calculate the clock time of a log entry from `uptime_ms` and the time of the response.
  - Add a setting "Temperature unit". Convert only for the display. Send °C to the device.
- **Acceptance:** With the browser locale `de-DE`, a test finds "48,9 °C". With °F, the target 60 °C shows "140 °F". The command still sends `target_c: 60`.
- **Test first:** A Playwright test with `locale: "de-DE"` that expects "48,9". It must fail.
- **Depends on:** I1.
- **Repos:** dragon-core.
- **Size:** M.

### I3. Codes from the firmware, not English sentences

- **Problem:** The firmware sends English text that the page shows as it is, for example `safety.reason` ([app.html:1962][a-app-1962], [app.html:2596-2597][a-app-2596-2597]). A translated page cannot translate it.
- **Change:**
  - DragonBreath: send `safety.code` and the values, for example `{"code": "ptc_over_temp", "value_c": 105}`. Keep `safety.reason` for old clients.
  - dragon-core: map each code to a catalog message. If a code is not known, show `safety.reason`.
- **Acceptance:** Each code of the firmware has a message in `en.json`. A test of the contract compares the list of codes in `docs/api-v2.md` with the catalog keys.
- **Test first:** A Playwright test with the fixture "fault" and a code. It expects the catalog text. It must fail.
- **Depends on:** I1, S1.
- **Repos:** DragonBreath, dragon-core.
- **Size:** M.

### I4. A second language

- **Owner decision:** OD12.
- **Change:** Add a language setting that overrides `navigator.languages`. Load each catalog that is not English as a separate file from the device. Connect the catalogs to a web tool for translators, for example Weblate.
- **Acceptance:** With the setting, all DragonBreath text is in the second language. The gzip size of `app.html` does not change by more than the loader code.
- **Test first:** A Playwright test that selects the language and expects one translated text.
- **Depends on:** I1 to I3, OD12.
- **Repos:** dragon-core. If the device must serve the catalog files, also DragonBreath.
- **Size:** M.

## Phase 5: design changes

The brief asks for a plain, familiar page: Fluidd, Mainsail, Home Assistant and a thermostat. Do not add decoration, animation or a new visual style. The writing rules of the frontend-design skill apply. A button says what it does. An action keeps one name. An error tells what went wrong and how to fix it.

### D1. Consistent controls and screenshot tests

- **Problem:**
  - The AUTO settings inputs show the browser defaults, because `form-control` and `form-text` have no CSS ([app.html:860-868][a-app-860-868]).
  - The two Stop buttons look different: black on the Dashboard ([app.html:758][a-app-758]) and orange on the Manual page ([app.html:818][a-app-818]).
- **Change:**
  - Style the AUTO settings with the shared input classes.
  - Use one style for each kind of action: primary, normal and destructive. Turn off is always the same style.
  - Add `toHaveScreenshot()` for the Dashboard, AUTO and Settings, in the light and the dark theme. Run the screenshot tests in the official Playwright container image, pinned by digest, in CI and locally. The fonts are then the same.
- **Acceptance:** The F6 class test passes with no exception for `form-control`. The screenshot tests pass in CI.
- **Test first:** The F6 class test without its exception for `form-control`. It must fail.
- **Depends on:** F6.
- **Repos:** dragon-core.
- **Size:** S.

### D2. A clear chart

- **Problem:** The chart is empty after each page load. It keeps 4 min in the browser only ([app.html:1885-1925][a-app-1885-1925]). The chamber and the PTC share one axis, so the PTC at 95 °C flattens the chamber line. The axis has no clock times.
- **Owner decision:** OD11 (the history on the device).
- **Change:**
  - Show the chamber line and the target as a dashed step line on one axis. Show the PTC only as a number, or on a separate axis that the user turns on.
  - Show clock times on the time axis (I2).
  - If OD11 is yes: DragonBreath keeps a ring buffer, and `GET /api/v2/history` returns it. The page draws it at load.
- **Acceptance:** A unit test of the scale function shows that the PTC value does not change the chamber axis. A screenshot test of the chart passes. If OD11 is yes, the chart has data at the first paint after a load.
- **Test first:** The unit test of the scale function with a PTC of 95 °C and a chamber of 27 to 49 °C. It must fail.
- **Depends on:** D1, I2.
- **Repos:** dragon-core. If OD11 is yes, also DragonBreath.
- **Size:** M (L with OD11).

### D3. One main screen with a mode control

- **Problem:** The modes are separate pages. Mode is a state, not a place. The pages use a 540 px column in a 1200 px frame, so half of a desktop screen is empty.
- **Owner decision:** OD10.
- **Change:**
  - On the Dashboard, add a segmented control "Off | Auto | Manual | Dry", as a thermostat has. Use radio buttons in a `fieldset`, with the S5 dialog for a choice that starts heat.
  - A choice of Manual or Dry shows its values (target, hours) and one Start button. Off is always visible.
  - Keep three places in the navigation: Dashboard, History, Settings. Use a top bar on a desktop and a bottom bar on a phone, with text labels.
  - Use the desktop width with two columns.
- **Acceptance:** All S, A and F tests pass after a change of their selectors only. The F2 gate passes. The A5 manual check passes again. Each mode starts from the Dashboard with at most one dialog.
- **Test first:** A Playwright test that arms AUTO from the mode control on the Dashboard. It must fail.
- **Depends on:** phase 2, phase 3, D1.
- **Repos:** dragon-core.
- **Size:** L.

### D4. Settings in groups with one save model

- **Problem:** Some settings save at once. Others need a Save button. The groups do not follow a clear order.
- **Change:**
  - Make these groups: AUTO (follow range, boot mode from S8), Safety, Calibration, Network and security (token, read access from V3), Device (firmware, restart, reset).
  - Make each group a `<form>`. The Save button is active only after a change. The S4 helper shows the result.
- **Acceptance:** A test changes a value and finds the Save button active. A Save sends one request. A Playwright test checks that no setting saves without the Save button.
- **Test first:** The test for the presets, which save on `change` now ([app.html:2821][a-app-2821]). It must fail.
- **Depends on:** S4, S8, D3.
- **Repos:** dragon-core.
- **Size:** M.

## Phase 6: server side and security

These items need changes in the firmware: dragon-core (`dc_portal`) or DragonBreath (`pb_httpd`).

### V1. 404 JSON for an unknown API route

- **Problem:** An unknown GET route gives the page HTML with status 200, for example `GET /api/v2/nothing`. An API client gets HTML, not an error.
- **Evidence:** The catch-all route `/*` sends the SPA for each GET ([dc_portal.c:715][p-dc_portal-715]).
- **Change:** Before the catch-all, register `/api/*` for GET. It answers `404` with `{"error":"not_found"}`. Put the decision in a pure function `dc_portal_route_is_api(uri)`.
- **Acceptance:** A host test of the pure function covers `/api/`, `/api/v2/x`, `/apix` and `/`. On a dev board, `curl` of an unknown `/api/` route gives 404 JSON.
- **Test first:** The host test for `/api/v2/x`. It must fail.
- **Depends on:** nothing.
- **Repos:** dragon-core.
- **Size:** S.

### V2. Security headers and a CSP

- **Problem:** The device sends no `Content-Security-Policy`, no `X-Content-Type-Options` and no `Permissions-Policy` ([dc_portal.c:144-175][p-dc_portal-144-175]). The page writes data from GitHub into `innerHTML` with no escape ([app.html:1764][a-app-1764]).
- **Evidence:** M3: Lighthouse "No CSP found in enforcement mode".
- **Owner decision:** OD9.
- **Change:**
  - The build (F3) calculates the SHA-256 hash of the inline script. It writes the CSP value into a generated C header next to `app.html`. CI checks that the header is current.
  - `spa_get()` sends:
    - `Content-Security-Policy: default-src 'none'; script-src 'sha256-…'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self'; base-uri 'none'; form-action 'self'; frame-ancestors HOSTS`
    - `X-Content-Type-Options: nosniff`
    - `Referrer-Policy: no-referrer`
    - `Permissions-Policy: camera=(), microphone=(), geolocation=()`
  - Read `frame-ancestors` from a setting (OD9).
  - When F6 finds no `innerHTML` in the source, add `require-trusted-types-for 'script'`.
- **Acceptance:** A Playwright test serves the page with the generated headers and finds no CSP violation in the console. If the script changes and the hash stays the same, a test fails.
- **Test first:** A Playwright test that serves the CSP and expects no violation. It fails with a wrong hash.
- **Depends on:** F3, F6, V4.
- **Repos:** dragon-core.
- **Size:** M.

### V3. A setting to require the token for reads

- **Problem:** The token protects only the writes ([pb_httpd.c:112-206 in DragonBreath fork 72a29ff][dbf-pb_httpd-112-206]). All reads are open, except `GET /api/v1/provisioning` on the LAN ([dc_portal.c:185-190][p-dc_portal-185-190]). Thus the page asks for a token at each load (S5), and no setting protects the reads.
- **Owner decision:** OD8. The owner decided on 2026-12-05: a setting "Require the token to read", off by default.
- **Change:**
  - Off: all reads are open, also `/api/v1/provisioning` with no secrets in it.
  - On: each read needs the token. The page shows the S5 sign-in form before the Dashboard. A sign-in gives a session cookie (`HttpOnly`, `SameSite=Strict`, `Path=/`). API clients keep the header. Prometheus sends the token as a bearer token.
  - Add the setting to the group "Network and security" (D4).
  - Without TLS, the token and the cookie are clear text on the LAN. Write this in the help text of the setting.
- **Acceptance:** Host tests of the auth decision cover each route with the setting on and off. A Playwright test with the setting on shows the sign-in form, then the Dashboard. The event stream works with the cookie.
- **Test first:** The host test "read with the setting on and no token gives 403". It must fail.
- **Depends on:** S5, OD8.
- **Repos:** DragonBreath, dragon-core.
- **Size:** L.

### V4. No request to the internet by default

- **Problem:** With a tagged firmware, the browser sends a request to `api.github.com` at each load ([app.html:1750-1767][a-app-1750-1767]). The brief says that the page works with no internet. The answer goes into `innerHTML` with no escape.
- **Evidence:** M4, probe "release check": one request to `https://api.github.com/repos/…/releases/latest`.
- **Owner decision:** OD7.
- **Change:** Add a setting "Check for firmware updates on GitHub", off by default. If it is on, build the notice with `textContent`. If the setting is on, add `https://api.github.com` to `connect-src`.
- **Acceptance:** With the setting off, a test finds no request to a host that is not the device. With the setting on, a release name with `<img src=x onerror=…>` shows as text.
- **Test first:** The M4 probe "release check" as a Playwright test. Expect zero external requests. It must fail.
- **Depends on:** F1, D4.
- **Repos:** dragon-core, DragonBreath (the setting).
- **Size:** S.

## Measurements

All measurements are of `app.html` at [6d01297][app-root], on 2026-12-05. A mock answered each request. No request went to the heater. The fixture is a state that the owner captured from the heater (fork 72a29ff) with a GET. Appendix A has the scripts.

Tools: Chrome for Testing 158.0.8127.107 (headless, `--no-sandbox`), Playwright 1.65.2, axe-core 4.14.1, Lighthouse 13.7.0, Node 26.13.1.

### M1. Sizes

| Part | Lines | Bytes | Bytes after `gzip -9 -n` |
|------|-------|-------|--------------------------|
| Whole file | 1-3555 | 231,111 | 58,402 |
| CSS | 18-671 | 42,873 | 10,391 |
| SVG sprite | 672-697 | 3,272 | 1,095 |
| DragonBreath markup | 698-1166 | 34,719 | 6,921 |
| DragonVent markup | 1167-1318 | 11,495 | 2,644 |
| DragonStatus markup | 1319-1378 | 6,340 | 1,689 |
| DragonWheeze markup | 1379-1439 | 3,882 | 1,055 |
| DragonPWR and setup markup | 1440-1518 | 6,559 | 1,937 |
| Script | 1519-3555 | 120,050 | 34,849 |

The parts are compressed one at a time, so their sum is more than the whole file. The performance skill gives a budget of 300 KB of JavaScript after compression for a usual page. This page is far below it. The limit here is the flash of the device, so F3 sets a budget of 64 KiB.

### M2. axe-core, WCAG 2.2 AA tags

Fixture "OFF while the printer heats the bed". Pages: Dashboard, Manual, AUTO, Dry, Settings. Viewports 1280 × 860 and 390 × 844.

| Rule | Impact | Light theme | Dark theme | Where |
|------|--------|-------------|------------|-------|
| `aria-allowed-attr` | critical | 5 nodes | 5 nodes | All pages: `aria-selected` on the rail buttons |
| `aria-prohibited-attr` | serious | 1 node | 1 node | All pages: the connection `div` |
| `color-contrast` | serious | 8 to 20 nodes | 0 | All pages |
| `label` | critical | 6 nodes | 6 nodes | Settings: the zone inputs |
| `button-name` | critical | 1 node | 1 node | Dashboard at 390 px: `#db-filter` |

The `color-contrast` nodes in the light theme, at 1280 px: Dashboard 20, Manual 11, AUTO 13, Dry 10, Settings 20. At 390 px: 20, 9, 11, 8, 18.

No violation of `target-size` (WCAG 2.5.8).

### M3. Lighthouse

Lighthouse 13.7.0, mobile preset (simulated slow 4G and a CPU slowdown of 4 ×). The server was a local Node server on `127.0.0.1` with the same gzip, ETag and `Cache-Control` as the device.

| Category | Score |
|----------|-------|
| Performance | 100 |
| Accessibility | 78 |
| Best practices | 96 |
| SEO | 90 |
| Agentic browsing | 50 |

| Metric | Median of 3 | Range |
|--------|-------------|-------|
| First contentful paint | 0.95 s | 0.94 to 0.96 s |
| Largest contentful paint | 1.25 s | 1.24 to 1.26 s |
| Total blocking time | 0 ms | 0 ms |
| Cumulative layout shift | 0.019 | 0.019 |

- No task was longer than 50 ms. The total transfer was 63,956 bytes in 8 requests.
- The layout shift comes from the status rows that show after the first state (`dl.status-detail`).
- The failed accessibility audits are the M2 rules.
- "Best practices" fails `errors-in-console`: two 403 responses of `/api/v1/provisioning`. It also reports "No CSP found in enforcement mode".
- "Agentic browsing" fails only because of the ARIA errors of M2.
- SEO fails `meta-description`. SEO does not apply (see "Items that do not apply").
- The local server answers in less than 1 ms. The ESP32 is slower. This measurement does not show the response time of the device. Measure it on a dev board, not on the heater of the owner.

### M4. Behavior probes

| Probe | Result |
|-------|--------|
| Fixture "OFF while the printer heats the bed to 110 °C" | Status "Idle". Summary "Heater disabled. Monitoring remains active.". Controller: a dash. No warning. |
| Fixture "AUTO armed" | Status "Waiting". Summary "AUTO is armed. Chamber heat is currently off.". The AUTO button says "Disengage". |
| Fixture "Manual heating" | Status "Heating". Progress bar 82 % at 48.9 of 60 °C. |
| Fixture "fault" | Status "Fault". Summary "Fault: " and the English text of the firmware. |
| AUTO button text in the fixtures that are not AUTO | "Preheat from bed, then follow filament". |
| 403 on `/api/v1/provisioning` at load | One `prompt()`: "Control token". |
| Release check (`info.update` and firmware `v1.0.0`) | One request to `https://api.github.com/repos/…/releases/latest`. |
| One tap on the 60 °C preset with AUTO armed | One POST `power_on` with `target_c: 60, hours: 12`. No dialog. |
| Clear fault, a preset and Filter with HTTP 500 | No new visible text. No `role="alert"` text. |
| Stale stream: the event stream stays open and sends nothing | After 20 s: "Online", status "Heating", 48.9 °C. |
| Offline: the stream fails and each poll fails | `data-online="0"`, but the text "Offline" is hidden. Status "Heating", 48.9 °C, target 60 °C. |
| `crypto.randomUUID` on plain HTTP | Not available. The request ID falls back to `Date.now()` and `Math.random()`. |

### M5. Structure and keyboard

- Headings on the Dashboard: three `<h3>`, no `<h1>` and no `<h2>`.
- The rail has no visible text.
- The first 8 Tab stops are the 5 rail buttons, Filter, and two presets. Each has a visible outline of 2 px.
- Reflow at 320 px: the scroll width is 320 px on all five pages. No horizontal scroll (WCAG 1.4.10).

### M6. Not measured

- The response time and the memory of the ESP32 during a page load. The rules forbid requests to the heater.
- A screen reader and a real phone. A5 does these checks.
- Field data (CrUX or RUM). A LAN device has no CrUX data, and RUM is not useful for one user.

## Items from the skills that do not apply

| Skill item | Reason |
|------------|--------|
| SEO: robots.txt, sitemap, canonical URL, meta description, structured data | The page is on a home LAN. No search engine can get to it. |
| HTTPS, HSTS and mixed content | The ESP32 serves plain HTTP on the LAN. TLS needs a certificate for a LAN name and costs RAM. The network decision of the owner accepts clear text. V3 tells the user. |
| Subresource integrity | The page loads no third-party script or style. |
| Image formats, responsive images, `fetchpriority`, lazy loading | The page has no raster image. The icons are an inline SVG sprite. |
| Font loading and `font-display` | The page uses the system font. The brief forbids a web font. |
| CDN, edge cache, HTTP/2, Early Hints, preconnect, speculation rules | One device serves one file to one user on a LAN. The ETag already gives a 304 when the firmware does not change. |
| Code splitting and lazy routes | The page is one gzip file from flash by design. One file is smaller and simpler than many requests to a slow server. |
| Core Web Vitals work (LCP, INP, CLS) | M3 shows LCP 1.25 s, TBT 0 ms and CLS 0.019 with mobile throttling. No item is necessary. If D3 adds work on each event, measure INP again. |
| Real-user monitoring | One user, and no server to collect the data. |
| Source maps in production | The build inlines the code with no source map. Do not add one to the flash. |
| WebMCP and `llms.txt` (agentic browsing) | An agent must not control a heater. The accessibility fixes (A2) give the agentic score. |
| The distinctive aesthetic of the frontend-design skill (typefaces, a bold palette, a hero, motion) | The brief asks for a plain and familiar page with no aesthetic risk. Only its writing and interaction rules apply. |

## Appendix A: measurement scripts

Run these steps in a new scratch directory. They send no request to a device.

```sh
mkdir -p /tmp/ui-measure/out && cd /tmp/ui-measure
git -C /path/to/dragon-core show 6d01297:components/dc_ui/www/app.html > app.html
npm init -y >/dev/null && npm install playwright@1.65.2 @axe-core/playwright@4.14.1
# Write live-state.json, fixtures.mjs, measure.mjs, probe-err.mjs and server.mjs from below.
CHROME="$DEVSPACE_DEPS/chrome-for-testing/chrome/linux-158.0.8127.107/chrome-linux64/chrome"
node measure.mjs                 # M2, M4, M5: writes out/measure.json and screenshots
node probe-err.mjs               # M4: the visible text after a failed command
node server.mjs 8765 &           # M3: mock device on 127.0.0.1 only
CHROME_PATH="$CHROME" npx -y lighthouse@13.7.0 http://127.0.0.1:8765/ \
  --chrome-flags="--headless --no-sandbox" --output=json --output-path=out/lh-mobile.json --quiet
kill %1
gzip -9 -n -c app.html | wc -c   # M1
```

`measure.mjs` and `probe-err.mjs` read the Chrome path from `$DEVSPACE_DEPS`. Run one browser at a time.

<details><summary><code>live-state.json</code></summary>

```json
{"api_version":2,"device_id":"dragonbreath-000000","boot_id":"00000000000000000000000000000000","firmware":"72a29ff","reset_reason":"poweron","state_revision":2,"mode":"power_on","source":"web","target":{"requested_c":60,"effective_c":60,"maximum_c":70,"source":"manual","follow":null},"config":{"max":70,"max_abs":70,"comms_ms":300000},"heater":{"demand":true,"output":true,"commanded_duty":1,"approach_limit":1,"constraint":"none","method":"bangbang"},"fan":{"requested_percent":0,"effective_percent":100,"reason":"heater"},"sensors":{"chamber":{"temperature_c":48.9,"status":"ok"},"ptc":{"temperature_c":97.1,"status":"ok"}},"environment":{"control_source":"prusa","source_has_filament":true,"material":"ASA","moonraker_connected":true,"bed_temperature_c":110,"bed_target_c":110,"auto_engaged":false,"auto_filtering":false,"klipper_helper_present":false,"auto_blocked_by_helper":false,"auto_bed_threshold_c":100},"drying":{"active":false,"remaining_seconds":0},"power_on":{"remaining_seconds":42774},"control":{"lease":{"active":false,"owner":null,"expires_in_ms":0}},"params":{"manual_target_c":60,"auto_target_c":60,"auto_bed_threshold_c":100,"dry_target_c":60,"dry_hours":12,"filter_temp_c":30,"filter_auto_enable":false,"auto_follow_bed":true,"follow_min_c":40,"follow_max_c":70,"follow_above_max":"clamp"},"first_heat":{"state":"pass","ptc_rise_c":4.2,"ch_rise_c":1.6,"on_ms":0,"stored":"pass","stock_hint":"normal","restarts":0,"skipped":0,"uncertain_streak":0,"enforced":true,"advice":null},"safety":{"fault_latched":false,"inhibited":false,"reason":null}}
```

</details>

<details><summary><code>fixtures.mjs</code></summary>

```js
// State fixtures derived from a GET /api/v2/state of the heater (fork 72a29ff),
// captured read-only on 2026-12-05. No request goes to a real device.
import fs from "node:fs";

export const html = fs.readFileSync(new URL("./app.html", import.meta.url));
const live = JSON.parse(fs.readFileSync(new URL("./live-state.json", import.meta.url)));

export function scenario(name) {
  const s = structuredClone(live);
  s.state_revision = 1;
  const idle = () => {
    s.power_on = { remaining_seconds: 0 };
    s.heater = { ...s.heater, demand: false, output: false, commanded_duty: 0 };
    s.fan = { requested_percent: 0, effective_percent: 0, reason: "off" };
    s.target = { requested_c: 60, effective_c: 0, maximum_c: 70, source: "none", follow: null };
    s.sensors.chamber.temperature_c = 27.1;
    s.sensors.ptc.temperature_c = 27.6;
  };
  switch (name) {
    case "off-printing": // the 2026-12-04 incident: boot into OFF while the printer prints ASA
      idle(); s.mode = "off"; s.source = "boot"; break;
    case "auto-armed":
      idle(); s.mode = "auto"; s.source = "button";
      s.target.source = "printer_chamber";
      s.target.follow = { status: "no_target", requested_c: 0, applied_c: 0 }; break;
    case "manual-heating": // live capture as is
      break;
    case "fault":
      idle(); s.mode = "off"; s.source = "safety";
      s.safety = { fault_latched: true, inhibited: false, reason: "PTC over-temperature (105 C)" }; break;
    default: throw new Error(name);
  }
  return s;
}

export const info = (opts = {}) => ({
  firmware: opts.firmware || "72a29ff", device_id: "dragonbreath-000000", boot_id: live.boot_id,
  capabilities: ["power_on", "auto", "drying", "timed_power_on", "auto_follow_range"],
  ui: { schema: 1, product: "dragonbreath", display_name: "DragonBreath" },
  ...(opts.update ? { update: { repo: "example/dragonbreath", asset_prefix: "dragonbreath-" } } : {}),
});

export const settings = {
  max: 70, max_min: 30, max_abs: 70, comms_ms: 300000, comms_ms_min: 10000, comms_ms_max: 300000,
  cool_release: 40, cool_release_min: 30, cool_release_max: 65, fb_cut: 0, fb_cut_default: 99,
  fb_cut_min: 90, fb_cut_max: 104, filter_temp: 30, filter_temp_min: 20, filter_temp_max: 60,
  filter_auto: false, leds_enabled: true, boot_mode: "off",
};

export const zones = {
  custom_max: 8,
  zones: [
    { name: "PLA", target_c: 0, default_c: 0 }, { name: "PETG", target_c: 0, default_c: 0 },
    { name: "ABS", target_c: 55, default_c: 0 }, { name: "ASA", target_c: 60, default_c: 0 },
    { name: "PC", target_c: 65, default_c: 0 }, { name: "PCTG", target_c: 45, custom: true },
  ],
};
```

</details>

<details><summary><code>measure.mjs</code></summary>

```js
// Measure app.html (dragon-core 6d01297) in Chrome for Testing with a mocked device.
// Every request is answered by page.route(); nothing leaves the browser.
// Usage: node measure.mjs > out/measure.json
import { chromium } from "playwright";
import { AxeBuilder } from "@axe-core/playwright";
import fs from "node:fs";
import { html, scenario, info, settings, zones } from "./fixtures.mjs";

const CHROME = `${process.env.DEVSPACE_DEPS}/chrome-for-testing/chrome/linux-158.0.8127.107/chrome-linux64/chrome`;
const OUT = new URL("./out/", import.meta.url).pathname;
const browser = await chromium.launch({ executablePath: CHROME, args: ["--no-sandbox"] });
const TAGS = ["wcag2a", "wcag2aa", "wcag21a", "wcag21aa", "wcag22aa"];

// opts: scen, provisioning403, update, events: "one" | "hang" | "fail", stateFails, commandStatus
async function open(ctxOpts, opts) {
  const ctx = await browser.newContext(ctxOpts);
  const page = await ctx.newPage();
  const log = { posts: [], dialogs: [], external: [], errors: [] };
  let stateCalls = 0;
  await page.route("**/*", async (route) => {
    const r = route.request();
    const u = new URL(r.url());
    if (u.hostname !== "heater.test") { log.external.push(r.url()); return route.abort(); }
    if (r.method() !== "GET") {
      log.posts.push({ path: u.pathname + u.search, body: r.postData() });
      const st = opts.commandStatus || 200;
      return route.fulfill({ status: st, json: st === 200 ? { ok: true, state: scenario(opts.scen) } : { ok: false, error: "internal", message: "mock failure" } });
    }
    const s = scenario(opts.scen);
    switch (u.pathname) {
      case "/": return route.fulfill({ body: html, contentType: "text/html; charset=utf-8" });
      case "/api/v2/state":
        stateCalls++;
        if (opts.stateFails && stateCalls > 1) return route.abort("connectionrefused");
        return route.fulfill({ json: s });
      case "/api/v2/info": return route.fulfill({ json: info({ update: opts.update, firmware: opts.update ? "v1.0.0" : undefined }) });
      case "/api/v2/presets": return route.fulfill({ json: { presets: [50, 55, 60, 65] } });
      case "/api/v1/provisioning":
        return opts.provisioning403 ? route.fulfill({ status: 403, json: { error: "authorization required" } })
          : route.fulfill({ json: { network_mode: "sta" } });
      case "/settings": return route.fulfill({ json: settings });
      case "/api/v2/zones": return route.fulfill({ json: zones });
      case "/api/v2/calibration": return route.fulfill({ json: { chamber_offset_c: 0, ptc_offset_c: 0, chamber_c: 27.1, ptc_c: 27.6 } });
      case "/api/v2/logs": return route.fulfill({ json: { entries: [{ ms: 1234, text: "boot: reset_reason=poweron" }] } });
      case "/api/v2/events":
        if (opts.events === "hang") return; // never answer: a heater that lost power mid-stream
        if (opts.events === "fail") return route.abort("connectionreset");
        return route.fulfill({ status: 200, contentType: "text/event-stream", body: `event: state\ndata: ${JSON.stringify(s)}\n\n` });
      default: return route.fulfill({ status: 404, body: "" });
    }
  });
  page.on("dialog", (d) => { log.dialogs.push(`${d.type()}: ${d.message()}`); d.dismiss(); });
  page.on("pageerror", (e) => log.errors.push(String(e)));
  page.on("console", (m) => { if (m.type() === "error") log.errors.push(m.text()); });
  await page.goto("http://heater.test/");
  await page.waitForFunction(() => document.getElementById("db-temp")?.textContent !== "--", null, { timeout: 10000 }).catch(() => {});
  await page.waitForTimeout(800);
  return { ctx, page, log };
}
const text = (page, sel) => page.locator(sel).first().textContent().then((t) => (t || "").trim());

const report = { axe: {}, probes: {} };

// 1. axe-core per page, theme and viewport (incident scenario: OFF while printing).
for (const [vp, size] of [["desktop", { width: 1280, height: 860 }], ["phone", { width: 390, height: 844 }]]) {
  for (const scheme of ["light", "dark"]) {
    const { ctx, page } = await open({ viewport: size, colorScheme: scheme, hasTouch: vp === "phone" }, { scen: "off-printing" });
    for (const tab of ["home", "manual", "auto", "dry", "settings"]) {
      await page.locator(`.tab[data-page="${tab}"]`).click();
      await page.waitForTimeout(400);
      if (vp === "desktop") await page.screenshot({ path: `${OUT}${vp}-${scheme}-${tab}.png`, fullPage: true });
      const r = await new AxeBuilder({ page }).include(".app:not([hidden])").withTags(TAGS).analyze();
      report.axe[`${vp}/${scheme}/${tab}`] = Object.fromEntries(r.violations.map((v) => [v.id, { impact: v.impact, nodes: v.nodes.length, sample: v.nodes.slice(0, 2).map((n) => n.target.join(" ")) }]));
    }
    if (vp === "desktop" && scheme === "light") {
      await page.locator('.tab[data-page="home"]').click();
      report.probes.headings = await page.evaluate(() => [...document.querySelectorAll(".app:not([hidden]) :is(h1,h2,h3,h4)")].filter((h) => h.offsetParent).map((h) => h.tagName + " " + h.textContent.trim()));
      report.probes.ariaHome = await page.locator(".app").first().ariaSnapshot();
      // Keyboard: first 8 Tab stops and whether focus is visible.
      await page.mouse.click(5, 850);
      const stops = [];
      for (let i = 0; i < 8; i++) {
        await page.keyboard.press("Tab");
        stops.push(await page.evaluate(() => { const e = document.activeElement; const cs = getComputedStyle(e);
          return `${e.tagName.toLowerCase()}#${e.id || ""}[${e.getAttribute("aria-label") || e.textContent.trim().slice(0, 20)}] outline=${cs.outlineStyle}/${cs.outlineWidth}`; }));
      }
      report.probes.tabStops = stops;
    }
    await ctx.close();
  }
}

// 2. Reflow at 320 CSS px (WCAG 1.4.10) on each page.
{
  const { ctx, page } = await open({ viewport: { width: 320, height: 640 } }, { scen: "off-printing" });
  const r = {};
  for (const tab of ["home", "manual", "auto", "dry", "settings"]) {
    await page.locator(`.tab[data-page="${tab}"]`).click();
    await page.waitForTimeout(300);
    r[tab] = await page.evaluate(() => document.documentElement.scrollWidth);
  }
  report.probes.reflow320_scrollWidth = r;
  await ctx.close();
}

// 3. What the dashboard says in each scenario.
for (const scen of ["off-printing", "auto-armed", "manual-heating", "fault"]) {
  const { ctx, page } = await open({ viewport: { width: 1280, height: 860 } }, { scen });
  report.probes[`dashboard/${scen}`] = {
    status: await text(page, "#db-status"), summary: await text(page, "#db-summary"),
    controller: await text(page, "#db-controller"), target: await text(page, "#db-target"),
    printer: await text(page, "#db-printer"), progress: await page.evaluate(() => document.getElementById("db-progress").style.width),
    autoAction: await page.evaluate(() => document.querySelector("#a-action span").textContent),
  };
  await page.screenshot({ path: `${OUT}dash-${scen}.png` });
  await ctx.close();
}

// 4. A 403 on /api/v1/provisioning at load (control token set, LAN).
{
  const { ctx, log } = await open({}, { scen: "off-printing", provisioning403: true });
  report.probes.provisioning403_dialogs = log.dialogs;
  await ctx.close();
}

// 5. Release check: a tagged firmware with info.update makes the browser call GitHub.
{
  const { ctx, page, log } = await open({}, { scen: "off-printing", update: true });
  await page.waitForTimeout(500);
  report.probes.update_external_requests = log.external;
  await ctx.close();
}

// 6. One-tap quick preset while AUTO is armed.
{
  const { ctx, page, log } = await open({}, { scen: "auto-armed" });
  await page.locator('[data-quick-temp="60"]').click();
  await page.waitForTimeout(500);
  report.probes.quickPresetFromAuto = { posts: log.posts, dialogs: log.dialogs };
  await ctx.close();
}

// 7. Failed commands: Clear fault and a quick preset get HTTP 500.
{
  const { ctx, page, log } = await open({}, { scen: "fault", commandStatus: 500 });
  const before = await page.locator(".app").first().innerText();
  await page.locator("#db-clear").click();
  await page.waitForTimeout(800);
  const after = await page.locator(".app").first().innerText();
  report.probes.clearFault500 = { posts: log.posts.length, visibleTextChanged: before !== after,
    alerts: await page.evaluate(() => [...document.querySelectorAll('[role=alert]:not([hidden]),[role=status]')].map((e) => e.textContent.trim()).filter(Boolean)) };
  await ctx.close();
}
{
  const { ctx, page, log } = await open({}, { scen: "off-printing", commandStatus: 500 });
  const before = await page.locator(".app").first().innerText();
  await page.locator('[data-quick-temp="60"]').click();
  await page.waitForTimeout(800);
  report.probes.quickPreset500 = { posts: log.posts.length, visibleTextChanged: before !== await page.locator(".app").first().innerText() };
  await ctx.close();
}

// 8. Stale data: the event stream hangs (heater lost power, no TCP reset).
{
  const { ctx, page } = await open({}, { scen: "manual-heating", events: "hang" });
  await page.waitForTimeout(20000);
  report.probes.stale_after_20s_hung_stream = { conn: await text(page, "#db-conn"), online: await page.getAttribute(".app", "data-online"),
    status: await text(page, "#db-status"), temp: await text(page, "#db-temp") };
  await ctx.close();
}
// 9. Offline: the stream fails and each later GET /api/v2/state fails.
{
  const { ctx, page } = await open({}, { scen: "manual-heating", events: "fail", stateFails: true });
  await page.waitForTimeout(4000);
  report.probes.offline = { conn: await text(page, "#db-conn"), online: await page.getAttribute(".app", "data-online"),
    status: await text(page, "#db-status"), temp: await text(page, "#db-temp"), target: await text(page, "#db-target"),
    connVisible: await page.locator("#db-conn").isVisible() };
  await page.screenshot({ path: `${OUT}offline.png` });
  await ctx.close();
}
// 10. Rail labels: is any text visible in the rail?
{
  const { ctx, page } = await open({ viewport: { width: 1280, height: 860 } }, { scen: "off-printing" });
  report.probes.railVisibleText = await page.locator("nav.rail").first().innerText();
  report.probes.lang = await page.evaluate(() => [document.documentElement.lang, navigator.language, (1234.5).toLocaleString()]);
  await ctx.close();
}

await browser.close();
fs.writeFileSync(OUT + "measure.json", JSON.stringify(report, null, 2));
console.log("written", OUT + "measure.json");
```

</details>

<details><summary><code>probe-err.mjs</code></summary>

```js
// Diff the visible text of the page before and after a failed command (HTTP 500).
import { chromium } from "playwright";
import { html, scenario, info } from "./fixtures.mjs";
const CHROME = `${process.env.DEVSPACE_DEPS}/chrome-for-testing/chrome/linux-158.0.8127.107/chrome-linux64/chrome`;
const b = await chromium.launch({ executablePath: CHROME, args: ["--no-sandbox"] });
for (const [scen, sel] of [["fault", "#db-clear"], ["off-printing", '[data-quick-temp="60"]'], ["off-printing", "#db-filter"]]) {
  const p = await b.newPage();
  await p.route("**/*", (r) => { const u = new URL(r.request().url());
    if (u.hostname !== "heater.test") return r.abort();
    if (r.request().method() !== "GET") return r.fulfill({ status: 500, json: { ok: false, error: "internal", message: "mock failure" } });
    if (u.pathname === "/") return r.fulfill({ body: html, contentType: "text/html" });
    if (u.pathname === "/api/v2/state") return r.fulfill({ json: scenario(scen) });
    if (u.pathname === "/api/v2/info") return r.fulfill({ json: info() });
    if (u.pathname === "/api/v2/events") return; // hang: keep the page quiet
    return r.fulfill({ status: 404, body: "" }); });
  await p.goto("http://heater.test/"); await p.waitForTimeout(1500);
  const lines = async () => (await p.locator(".app").first().innerText()).split("\n").filter((l) => !/^−?\d+ s$|^\d+°$/.test(l.trim()));
  const a = await lines(); await p.locator(sel).click(); await p.waitForTimeout(1500); const c = await lines();
  console.log(scen, sel, "new lines:", JSON.stringify(c.filter((l) => !a.includes(l))), "gone:", JSON.stringify(a.filter((l) => !c.includes(l))));
  await p.close();
}
await b.close();
```

</details>

<details><summary><code>server.mjs</code></summary>

```js
// Static mock device on 127.0.0.1 for Lighthouse: app.html as the device serves it
// (gzip, ETag, no-cache) plus fixture JSON and an SSE stream with a 2 s telemetry tick.
import http from "node:http";
import zlib from "node:zlib";
import { html, scenario, info, settings, zones } from "./fixtures.mjs";
const gz = zlib.gzipSync(html, { level: 9 });
const port = Number(process.argv[2] || 8765);
http.createServer((req, res) => {
  const u = new URL(req.url, "http://127.0.0.1");
  const json = (o, st = 200) => { res.writeHead(st, { "content-type": "application/json", "cache-control": "no-store" }); res.end(JSON.stringify(o)); };
  const s = scenario("off-printing");
  switch (u.pathname) {
    case "/": res.writeHead(200, { "content-type": "text/html", "content-encoding": "gzip", "cache-control": "no-cache", etag: '"0123456789abcdef"' }); return res.end(gz);
    case "/api/v2/state": return json(s);
    case "/api/v2/info": return json(info());
    case "/api/v2/presets": return json({ presets: [50, 55, 60, 65] });
    case "/api/v1/provisioning": return json({ error: "authorization required" }, 403);
    case "/settings": return json(settings);
    case "/api/v2/zones": return json(zones);
    case "/api/v2/events": {
      res.writeHead(200, { "content-type": "text/event-stream", "cache-control": "no-store" });
      res.write(`event: state\ndata: ${JSON.stringify(s)}\n\n`);
      const t = setInterval(() => res.write(`event: telemetry\ndata: ${JSON.stringify(s)}\n\n`), 2000);
      return req.on("close", () => clearInterval(t));
    }
    default: res.writeHead(404); return res.end();
  }
}).listen(port, "127.0.0.1", () => console.log("listening", port));
```

</details>

[app-root]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html
[t-check_ui_auto_labels-file]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/tests/check_ui_auto_labels.mjs
[a-app-860-868]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L860-L868
[a-app-1928-1971]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L1928-L1971
[dbf-pb_httpd-257-447]: https://github.com/anyasabo/DragonBreath/blob/72a29ffc8e2661e2dec7f3a3f860541f636cc485/components/pb_httpd/pb_httpd.c#L257-L447
[a-app-1928-1956]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L1928-L1956
[a-app-2599-2603]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2599-L2603
[a-app-2745-2751]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2745-L2751
[a-app-127]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L127
[a-app-2010-2017]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2010-L2017
[a-app-2827]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2827
[a-app-2833-2835]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2833-L2835
[a-app-2651-2654]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2651-L2654
[a-app-2655-2661]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2655-L2661
[a-app-1571]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L1571
[a-app-1736]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L1736
[a-app-2629]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2629
[a-app-1570]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L1570
[a-app-2628]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2628
[a-app-3520-3522]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L3520-L3522
[a-app-1768]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L1768
[a-app-3379]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L3379
[a-app-3416]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L3416
[a-app-3423-3424]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L3423-L3424
[a-app-3434]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L3434
[a-app-2771-2773]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2771-L2773
[a-app-2532-2544]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2532-L2544
[dbf-pb_httpd-265-266]: https://github.com/anyasabo/DragonBreath/blob/72a29ffc8e2661e2dec7f3a3f860541f636cc485/components/pb_httpd/pb_httpd.c#L265-L266
[dbm-pb_httpd-895-903]: https://github.com/anyasabo/DragonBreath/blob/04ce0d6ab29dc2d043abb27b74f2c80f3de112d5/components/pb_httpd/pb_httpd.c#L895-L903
[dbm-pb_httpd-259]: https://github.com/anyasabo/DragonBreath/blob/04ce0d6ab29dc2d043abb27b74f2c80f3de112d5/components/pb_httpd/pb_httpd.c#L259
[a-app-826]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L826
[a-app-867-869]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L867-L869
[a-app-937]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L937
[a-app-31]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L31
[a-app-704-708]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L704-L708
[a-app-703]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L703
[a-app-2024-2028]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2024-L2028
[a-app-244-247]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L244-L247
[a-app-447]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L447
[a-app-726-736]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L726-L736
[a-app-1961-1971]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L1961-L1971
[a-app-3391-3395]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L3391-L3395
[a-app-1962]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L1962
[a-app-2596-2597]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2596-L2597
[a-app-758]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L758
[a-app-818]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L818
[a-app-1885-1925]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L1885-L1925
[a-app-2821]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L2821
[p-dc_portal-715]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_portal/dc_portal.c#L715
[p-dc_portal-144-175]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_portal/dc_portal.c#L144-L175
[a-app-1764]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L1764
[dbf-pb_httpd-112-206]: https://github.com/anyasabo/DragonBreath/blob/72a29ffc8e2661e2dec7f3a3f860541f636cc485/components/pb_httpd/pb_httpd.c#L112-L206
[p-dc_portal-185-190]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_portal/dc_portal.c#L185-L190
[a-app-1750-1767]: https://github.com/anyasabo/dragon-core/blob/6d0129756574ab0ec28ebe6e659b4b8906ce8812/components/dc_ui/www/app.html#L1750-L1767
