// roleeditor.js — one device role's full edit affordance, extracted out
// of wizard.js (issue #262 equipment-screen regroup) so the equipment
// cards can offer the exact same experience to change a role after
// setup, not only during the wizard: Alexandre's product/brand picker
// (devicepicker.js, which starts the right driver) paired with the
// device-name field that captures the live name once that driver's
// device actually appears on the bus (buildDeviceNameField, moved here
// unchanged from wizard.js - see roleChoices()/autoPickDevice() in
// indimodel.js for the matching/auto-fill rules it drives).
//
// Deliberately its own file rather than living in wizard.js or
// equipmentrigs.js: both need it, and wizard.js already imports from
// equipmentrigs.js (saveGlobalDatastore), so putting it in either would
// make the two import each other.

import { el } from "./dom.js";
import { t } from "./i18n.js";
import { buildDriverStatus, buildDriverCatalog } from "./indidrivers.js";
import { buildDevicePicker } from "./devicepicker.js";
import { roleChoices, autoPickDevice } from "./indimodel.js";

/**
 * Text input + datalist, fed by controllerdata.indiactivedrivers,
 * filtered by `choices` (roleChoices() in indimodel.js). Only devices
 * registered on the bus are offered: right after a driver start the
 * server lists an entry under the catalog label, which is often not the
 * real device name (e.g. "ZWO CCD" vs "ZWO CCD ASI294MC").
 * `mode` keeps how the value was set (auto / manual / none) across
 * re-renders (see autoPickDevice()); `exclude` returns the names used by
 * other fields; `enabled` is false while the field should stay inert.
 * Nothing is touched while the input has focus: the update waits for
 * change or blur, so typed text and focus are kept.
 * Returns { sync } to re-run the rules (e.g. once a hidden field is shown).
 */
export function buildDeviceNameField(client, scope, slot, { listId, choices: choicesFor, get, set, mode, exclude = () => [], enabled = () => true, onNeedsAttention = () => {} }) {
  const datalist = el("datalist", { id: listId });
  const input = el("input", { type: "text", class: "field-input", list: listId, value: get() || "", "aria-label": t("wizard.device.name") });
  const status = el("div", { class: "muted small hidden" });
  slot.appendChild(el("div", { class: "small wizard-device-name", text: t("wizard.device.name") }));
  slot.appendChild(input);
  slot.appendChild(datalist);
  slot.appendChild(status);

  let lastNames = null;
  let pending = false;
  function sync() {
    if (document.activeElement === input) { pending = true; return; }
    pending = false;
    const choices = choicesFor(client.controllerData("indiactivedrivers") || []);
    const key = JSON.stringify(choices.names);
    if (key !== lastNames) {
      lastNames = key;
      datalist.replaceChildren(...choices.names.map((n) => el("option", { value: n })));
    }
    const pick = autoPickDevice(get() || "", mode.get(), choices, { exclude: exclude(), enabled: enabled() });
    mode.set(pick.mode);
    if (input.value !== pick.value) input.value = pick.value;
    if (pick.value !== (get() || "")) set(pick.value);

    let hint = "";
    if (!pick.value && pick.mode !== "manual") {
      if (choices.connected.length > 1) hint = t("wizard.device.pickOne");
      else if (choices.pending || (choices.names.length && !choices.connected.length)) hint = t("wizard.device.waiting");
    }
    status.textContent = hint;
    status.classList.toggle("hidden", !hint);
    // Nothing for the user to do here once a value is auto-resolved - a
    // caller combining this with a product picker (buildRoleEditor below)
    // uses this to fold the field away once it is just restating what the
    // picker's own picked-card already shows (Gilles, 2026-12-18: showing
    // both was "too much stuff" once a device is actually found).
    onNeedsAttention(!pick.value || !!hint || pick.mode === "manual");
  }
  input.addEventListener("change", () => {
    // Typed or cleared by the user: auto-pick stops for this field.
    mode.set("manual");
    set(input.value || "");
    pending = false;
    sync();
  });
  input.addEventListener("blur", () => { if (pending) sync(); });
  // subscribe() calls sync() once right away.
  scope.subscribe(client.topics.controllerData("indiactivedrivers"), sync);
  return { sync };
}

/**
 * The product/brand picker (devicepicker.js) plus, hidden behind a
 * link, the role's catalog family driver list for hardware the device
 * catalog gets wrong ("My device is not listed" - the loaded drivers of
 * that family first, so the user sees the device come up and connect,
 * then the driver list with a Start button per row; the server connects
 * a started driver by itself, Controller::startIndiDriver()).
 * `picked` defaults to a plain in-memory slot, forgotten once this
 * block is torn down - a caller that re-mounts it across several
 * renders of its own (the wizard, stepping back and forth) should pass
 * its own persistent {get, set} pair instead, so the catalog pick
 * survives the remount. Returns the picker ({ node, binaries }).
 */
export function buildPickerBlock(client, scope, container, { role, family, picked = localSlot(null), onStarted = () => {}, onChange = () => {}, exclude = () => [], onPickedChange = () => {} }) {
  // Declared before buildDevicePicker() below since its own onPickedChange
  // can fire synchronously, during its setup, from the very first
  // subscribe() callback (before buildDevicePicker even returns).
  const driversBox = el("div", { class: "wizard-drivers hidden" });
  const driversToggle = el("button", {
    type: "button", class: "btn-link small", text: t("wizard.device.showDrivers"),
    onclick: () => {
      const show = driversBox.classList.contains("hidden");
      driversBox.classList.toggle("hidden", !show);
      driversToggle.textContent = t(show ? "wizard.device.hideDrivers" : "wizard.device.showDrivers");
    },
  });

  const picker = buildDevicePicker(client, scope, {
    role, picked, onStarted, onChange, exclude, families: [family],
    // "My device is not listed" is moot once one is already picked - it
    // comes back through "Change" (back to list mode), not alongside the
    // resolved picked card.
    onPickedChange: (p) => {
      driversToggle.classList.toggle("hidden", p);
      if (p) { driversBox.classList.add("hidden"); driversToggle.textContent = t("wizard.device.showDrivers"); }
      onPickedChange(p);
    },
  });
  container.appendChild(picker.node);
  container.appendChild(driversToggle);
  container.appendChild(driversBox);
  driversBox.appendChild(el("p", { class: "muted small", text: t("wizard.device.pickHint") }));
  driversBox.appendChild(buildDriverStatus(client, scope, { families: [family], compact: true }));
  driversBox.appendChild(buildDriverCatalog(client, scope, { families: [family], compact: true, maxRows: 3 }));
  return picker;
}

/**
 * buildPickerBlock() plus the name field, bundled: pick a product
 * (starts its driver(s)), then the name field auto-fills with the live
 * device name once the server sees it on the bus. `get`/`set` read and
 * write whatever the caller's device-name field actually is (a wizard's
 * draft row, or a live equipments grid row - this file knows neither).
 * `id` must be unique across every role editor mounted on the page at
 * once (two expanded cards of the same role, e.g. two cameras, would
 * otherwise share one <datalist> id).
 * `picked`/`pickMode` are {get, set} pairs, same shape as `get`/`set`
 * themselves, same remount caveat as buildPickerBlock()'s own `picked`.
 */
export function buildRoleEditor(client, scope, container, {
  id, role, family, get, set, exclude = () => [], onStarted = () => {}, enabled = () => true,
  picked = localSlot(null), pickMode = localSlot("none"), onPickedChange = () => {},
}) {
  let field = null;
  let isPicked = false;
  let needsAttention = false;
  // Declared before buildPickerBlock() for the same reason as driversBox
  // above - its onPickedChange can fire before buildPickerBlock returns.
  const fieldSlot = el("div");
  // Once a product is picked and its live name resolved automatically,
  // the name field below just restates the picked card's own title -
  // folded away until there is actually something to decide (ambiguous
  // match, still waiting, or the user typed one in by hand).
  function updateFieldVisibility() { fieldSlot.classList.toggle("hidden", isPicked && !needsAttention); }

  const picker = buildPickerBlock(client, scope, container, {
    role, family, picked, onStarted, exclude,
    onChange: () => { if (field) field.sync(); },
    onPickedChange: (p) => { isPicked = p; updateFieldVisibility(); onPickedChange(p); },
  });

  container.appendChild(fieldSlot);
  field = buildDeviceNameField(client, scope, fieldSlot, {
    listId: "roleeditor-" + id,
    choices: (active) => roleChoices(active, { role, families: [family], binaries: picker.binaries() }),
    get, set,
    mode: pickMode,
    exclude,
    enabled,
    onNeedsAttention: (n) => { needsAttention = n; updateFieldVisibility(); },
  });
  return { sync: () => field.sync() };
}

/** A plain in-memory {get, set} pair, as this file's own `picked`/`pickMode` default to. */
function localSlot(initial) {
  const slot = { value: initial };
  return { get: () => slot.value, set: (v) => { slot.value = v; } };
}
