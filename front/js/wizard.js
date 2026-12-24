// js/wizard.js — "Setup wizard" (issue #238, reshaped for issue #273): a
// guided conversational sequence of questions about real-world hardware
// (camera? mount? filter wheel? ...), building an "equipments" row (plus
// one or two "optics" rows) as it goes, then silently loading whatever
// modules that hardware actually supports - no INDI/module/profile
// vocabulary ever shown to the user (issue #273: "nos notions
// drivers/modules/profils sont propres au projet et difficiles à
// comprendre tant qu'on a pas démarré").
//
// Shape: same modal dialog shell as before (.dialog-overlay/.dialog,
// stepper, Back/Next), one step visible at a time, driven by STEPS below.
// Each step calls setValid(bool); "Next" is disabled until it does.
// "Back" is always free - every action a step takes (starting a driver,
// writing an equipments/optics field, loading a module) applies
// immediately, there is no draft to lose by navigating.
//
// Scoped to 9 modules (Focus, Guider, Inspector, Navigator, Planner,
// Sequencer, Polar, Stacker, Parkmanager) - allsky/blindpec/monitor
// deliberately left out, no question here drives their own devices yet.

import { el, icon, iconButton } from "./dom.js";
import { buildElementsForm } from "./render.js";
import { t } from "./i18n.js";
import { buildRoleEditor, buildDeviceNameField, buildPickerBlock } from "./roleeditor.js";
import { roleChoices, liveDevicesByName, ROLE_INTERFACES } from "./indimodel.js";
import { EQUIPMENT_ROLE_VALUES, rigDrivers } from "./equipmentmodel.js";
import { saveGlobalDatastore } from "./equipmentrigs.js";
import { openCitySearchDialog } from "./citysearch.js";
import { buildHardwareStatus } from "./hardwarestatus.js";

// Key = a module's own devices.* element name (see <lib>.cpp's own
// giveMeADevice() calls), value = the equipments grid column read for it.
// Identical on both sides everywhere except guider: its own elements are
// genuinely named "guidecamera"/"guidest4" (guider.cpp), not "camera"/
// "guider" - this used to read {camera: "guidecamera", guider: "guidest4"},
// which actually set the nonexistent devices.camera/devices.guider
// instead ("Basemodule::onExternalEventBase - element devices-camera not
// found" on every real guider load).
export const DEVICE_ROLES = {
  focus: { camera: "camera", focuser: "focuser", filter: "filter" },
  guider: { guidecamera: "guidecamera", guidest4: "guidest4" },
  sequencer: { camera: "camera", filter: "filter" },
  navigator: { camera: "camera", mount: "mount", gps: "gps", filter: "filter" },
  inspector: { camera: "camera", focuser: "focuser", filter: "filter" },
  polar: { camera: "camera", mount: "mount", gps: "gps" },
  planner: { gps: "gps" },
  stacker: { camera: "camera" },
  // dome/weather deliberately left out (Gilles, issue #273: those two
  // roles are never asked about in this wizard, parkmanager's own slots
  // for them just stay unset) - mount is the only one this flow can
  // actually fill in.
  parkmanager: { mount: "mount" },
};

// Which of a module's own roles (keys into DEVICE_ROLES[lib]) actually
// have to be filled for that module to be worth auto-loading at all -
// confirmed against each module's own .cpp (issue #273's own device
// survey, see the GitLab issue notes): camera/mount/guider are always
// load-bearing wherever a module asks for them, filter/focuser/gps are
// optional everywhere EXCEPT focus itself, whose entire point is a
// focuser.
export const MANDATORY_ROLES = {
  focus: ["camera", "focuser"],
  guider: ["guidecamera", "guidest4"],
  sequencer: ["camera"],
  navigator: ["camera", "mount"],
  inspector: ["camera"],
  polar: ["camera", "mount"],
  planner: [],
  stacker: ["camera"],
  parkmanager: ["mount"],
};

// Modules that get an "optic" property (giveMeAnOptic(), via
// defineMeAsImager()) - every real imaging-chain module here except
// planner/stacker. guider's own optic is the GUIDE scope, not the main
// one (USES_GUIDE_OPTIC below).
export const HAS_OPTIC = new Set(["focus", "guider", "sequencer", "navigator", "inspector", "polar"]);
export const USES_GUIDE_OPTIC = new Set(["guider"]);

// Modules that get a "location" property (giveMeALocation()).
export const HAS_LOCATION = new Set(["planner", "navigator", "parkmanager"]);

// Mirrors each module's own "slaves" property (<lib>.json) - wired
// automatically now (no more manual "set slaves" checkbox) whenever both
// ends of a link got auto-loaded together.
export const SLAVE_SCHEMA = {
  planner: [{ elt: "sequencemodule", lib: "sequencer" }, { elt: "navigatormodule", lib: "navigator" }],
  sequencer: [{ elt: "focusmodule", lib: "focus" }, { elt: "guidermodule", lib: "guider" }],
  navigator: [{ elt: "plannermodule", lib: "planner" }],
  parkmanager: [{ elt: "plannermodule", lib: "planner" }],
};

// get/set pair for gear.pickMode[col], as buildDeviceNameField() expects.
export function pickMode(gear, col) {
  return { get: () => gear.pickMode[col] || "none", set: (v) => { gear.pickMode[col] = v; } };
}

export function capitalize(s) {
  return s ? s.charAt(0).toUpperCase() + s.slice(1).toLowerCase() : s;
}

// Device-role step specs - each one a question in plain terms, backed by
// one equipments column and one catalogue family to search (see
// /usr/share/indi/drivers.xml's own <devGroup group="..."> values).
export const CAMERA_SPEC = { equipCol: "camera", family: "CCDs", mandatory: true, introKey: "wizard.camera.intro", withOptic: "main" };
export const MOUNT_SPEC = { equipCol: "mount", family: "Telescopes", mandatory: true, introKey: "wizard.mount.intro" };
// builtInto: role whose device may carry this one (a camera with its own
// filter wheel or focuser), see renderBuiltIn().
export const FILTER_SPEC = { equipCol: "filter", family: "Filter Wheels", mandatory: false, introKey: "wizard.filter.intro", addLabelKey: "wizard.filter.add", builtInto: "camera" };
export const FOCUSER_SPEC = { equipCol: "focuser", family: "Focusers", mandatory: false, introKey: "wizard.focuser.intro", addLabelKey: "wizard.focuser.add", builtInto: "camera" };
export const GUIDECAMERA_SPEC = { equipCol: "guidecamera", family: "CCDs", mandatory: false, introKey: "wizard.guidecamera.intro", addLabelKey: "wizard.guidecamera.add", withOptic: "guide" };
export const GPS_SPEC = { equipCol: "gps", family: "Auxiliary", mandatory: false, introKey: "wizard.gps.intro", addLabelKey: "wizard.gps.add" };

const STEPS = [
  { titleKey: "wizard.step.name", render: renderNameStep },
  { titleKey: "wizard.step.camera", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, CAMERA_SPEC) },
  { titleKey: "wizard.step.mount", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, MOUNT_SPEC) },
  { titleKey: "wizard.step.filter", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, FILTER_SPEC) },
  { titleKey: "wizard.step.focuser", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, FOCUSER_SPEC) },
  { titleKey: "wizard.step.guidecamera", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, GUIDECAMERA_SPEC) },
  { titleKey: "wizard.step.guiding", render: renderGuidingStep },
  { titleKey: "wizard.step.gps", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, GPS_SPEC) },
  { titleKey: "wizard.step.accessories", render: renderAccessoriesStep },
  { titleKey: "wizard.step.location", render: renderLocationStep },
  { titleKey: "wizard.step.save", render: renderSaveStep },
];

// Carried across every step - the equipments/optics rows being built,
// and which locations row is picked (same role the old wizardSelection
// held). `scope` is a subscription scope that outlives any single step
// (autoLoadModules()'s own wiring keeps running across steps/back-and-
// forth navigation), disposed only when the whole wizard closes. Shared
// by every wizard flow built on runWizard() below (same gear shape, same
// finalizeEquipRow()/autoLoadModules() engine - only the steps differ).
export function createGear(client) {
  return {
    scope: client.scope(),
    equipName: null,
    equip: { name: "", camera: "", mount: "", focuser: "", filter: "", guidecamera: "", guidest4: "", gps: "", dome: "", weather: "" },
    // Driver binaries the rig needs (rigDrivers(), set by finalizeEquipRow()) -
    // becomes one role: "driver" row per binary, read back by
    // stopUnusedDrivers() to know which started drivers to keep.
    equipDrivers: [],
    // Per device column, how its value was set: "auto", "manual" or
    // "none" (see buildDeviceNameField()).
    pickMode: {},
    // Per device column, the catalog device picked: { id, connection,
    // binaries } (see buildDevicePicker()).
    picked: {},
    // Driver binaries this wizard started (YL, or auto-detect).
    started: new Set(),
    mainOpticName: null,
    guideOpticName: null,
    locations: null,
    modulesLoaded: false,
    loadedModules: [],
  };
}

export function openSetupWizard(client) {
  return runWizard(client, STEPS, "wizard.title");
}

// Generic stepper/modal shell - steps and dialog title are the only thing
// that differs between the full wizard (STEPS above) and the basicwizard.js
// experiment (issue #262/#273: comparing a long guided sequence against a
// drastically shorter one, same underlying gear/engine for both so the
// comparison is about flow, not about one having its own separate bugs).
export function runWizard(client, steps, titleKey) {
  let stepIndex = 0;
  let stepDispose = null;
  let valid = false;
  const gear = createGear(client);

  const stepperEl = el("div", { class: "wizard-stepper" });
  const bodyEl = el("div", { class: "wizard-body" });
  const backBtn = el("button", { class: "btn btn-sm", onclick: goBack }, t("wizard.back"));
  const nextBtn = el("button", { class: "btn btn-primary btn-sm", onclick: goNext });
  const fullscreenBtn = el("button", { class: "btn-icon", title: t("wizard.fullscreen"), onclick: toggleFullscreen }, [icon("open_in_full")]);
  const closeBtn = el("button", { class: "btn-icon", title: t("common.close"), onclick: close }, [icon("close")]);

  // Visible across every step (issue #262/#365 follow-up): whether INDI
  // and the hardware are actually reachable right now is exactly the kind
  // of thing that silently derails a beginner mid-wizard (a device picker
  // step with nothing to pick from, a "waiting" dot nobody explained) -
  // same gear.scope as every step below, so it keeps living across
  // back/forth navigation and is torn down once with everything else on
  // close().
  const hwStatus = buildHardwareStatus(client, gear.scope);
  const dialog = el("div", { class: "dialog wizard-dialog" }, [
    el("div", { class: "wizard-header" }, [el("h3", { text: t(titleKey) }), hwStatus, fullscreenBtn, closeBtn]),
    stepperEl,
    bodyEl,
    el("div", { class: "dialog-actions" }, [backBtn, nextBtn]),
  ]);
  function toggleFullscreen() {
    const full = dialog.classList.toggle("fullscreen");
    fullscreenBtn.querySelector(".material-icons").textContent = full ? "close_fullscreen" : "open_in_full";
    fullscreenBtn.title = full ? t("wizard.exitFullscreen") : t("wizard.fullscreen");
  }
  const overlay = el("div", { class: "dialog-overlay" }, [dialog]);
  document.addEventListener("keydown", onKeydown);
  document.body.appendChild(overlay);

  renderStepper();
  renderStep();

  function renderStepper() {
    stepperEl.innerHTML = "";
    steps.forEach((s, i) => {
      const btn = el("button", {
        class: "wizard-step-btn" + (i === stepIndex ? " active" : "") + (i < stepIndex ? " done" : ""),
        disabled: i > stepIndex,
        onclick: () => {
          if (i > stepIndex) return;
          stepIndex = i;
          renderStepper();
          renderStep();
        },
      }, [
        el("span", { class: "wizard-step-num", text: i < stepIndex ? "✓" : String(i + 1) }),
        el("span", { class: "wizard-step-label", text: t(s.titleKey) }),
      ]);
      stepperEl.appendChild(btn);
    });
  }

  function setValid(v) {
    valid = !!v;
    nextBtn.disabled = !valid;
  }

  function renderStep() {
    if (stepDispose) { stepDispose(); stepDispose = null; }
    bodyEl.innerHTML = "";
    backBtn.disabled = stepIndex === 0;
    nextBtn.textContent = stepIndex === steps.length - 1 ? t("wizard.finish") : t("wizard.next");
    setValid(false);
    const result = steps[stepIndex].render(client, bodyEl, setValid, gear);
    stepDispose = result && result.dispose;
  }

  function goNext() {
    if (!valid) return;
    if (stepIndex < steps.length - 1) { stepIndex++; renderStepper(); renderStep(); }
    else close();
  }
  function goBack() {
    if (stepIndex === 0) return;
    stepIndex--;
    renderStepper();
    renderStep();
  }
  function onKeydown(ev) { if (ev.key === "Escape") close(); }
  function close() {
    if (stepDispose) stepDispose();
    stopUnusedDrivers(client, gear);
    gear.scope.dispose();
    document.removeEventListener("keydown", onKeydown);
    overlay.remove();
  }
}

// ---- On close: stop the drivers this wizard started for nothing -----------
// Picking a device or detecting hardware starts drivers right away. The
// ones the saved rig does not use (another device picked instead, a ZWO
// filter wheel driver started by detect without a wheel, or every one of
// them when the wizard is closed before the save step) are stopped.
// Drivers started from the INDI driver list are left alone.
function stopUnusedDrivers(client, gear) {
  // Devices changed after the save step (stepper): the rows follow.
  if (gear.equipRowCreated) finalizeEquipRow(client, gear);
  const keep = new Set(gear.equipRowCreated ? gear.equipDrivers || [] : []);
  for (const binary of gear.started) if (!keep.has(binary)) client.indiStopDriver(binary);
  gear.started.clear();
}

// ---- Step 1: name the equipment set ---------------------------------------
// Creates the "equipments" row right away (blank columns besides name/host
// Stays a pure local draft (Gilles, issue #273: everything gathered in
// this wizard should stay draft until the very end, except starting an
// INDI driver and creating an optic - both unavoidable/atomic the moment
// they happen). Nothing is written to GlobalDatastore here at all - just
// gear.equipName/gear.equip.name, read back by every later step and
// finally turned into one real "equipments" row by finalizeEquipRow()
// at the save step.
export function renderNameStep(client, container, setValid, gear) {
  const scope = client.scope();
  container.appendChild(el("p", { class: "muted small", text: t("wizard.name.intro") }));
  const nameInput = el("input", { type: "text", class: "field-input", placeholder: t("wizard.name.placeholder"), value: gear.equipName || "" });
  const errorMsg = el("div", { class: "muted small hidden" });
  container.appendChild(nameInput);
  container.appendChild(errorMsg);

  function existingNames() {
    const prop = client.get(client.topics.property("GlobalDatastore", "equipments"));
    return ((prop && prop.rows) || []).map((r) => r.name).filter(Boolean);
  }

  // Committed on blur/Enter (native "change"), same as every other field
  // in this wizard - no separate confirm button to click first (Gilles:
  // it wasn't obvious what it was even for).
  function commit() {
    const name = nameInput.value.trim();
    errorMsg.classList.add("hidden");
    if (!name) { setValid(false); return; }
    if (existingNames().includes(name)) {
      errorMsg.textContent = t("wizard.name.taken");
      errorMsg.classList.remove("hidden");
      setValid(false);
      return;
    }
    gear.equipName = name;
    gear.equip.name = name;
    setValid(true);
  }
  nameInput.addEventListener("change", commit);
  nameInput.addEventListener("input", () => { if (!nameInput.value.trim()) setValid(false); });
  if (gear.equipName) setValid(true);
  return { dispose: scope.dispose };
}

// ---- Turns the draft gear.equip into real "equipments" rows ---------------
// Called from the save step once every other answer is settled. One row
// per filled role (the wizard only ever drafts one device per role; two
// cameras on the same rig is a manual equipment-rigs card action, issue
// #368 follow-up, not a wizard question), plus one role: "driver" row
// per extra binary (rigDrivers() - replaces the old free-text "drivers"
// column). Rows are created the first time; when the user comes back to
// the save step after changing a device (stepper), existing rows are
// updated or removed and new ones created, only for what changed.
function finalizeEquipRow(client, gear) {
  const desired = [];
  for (const role of EQUIPMENT_ROLE_VALUES) if (gear.equip[role]) desired.push({ role, device: gear.equip[role] });
  // YE starts these even before their devices are on the bus. The server
  // also remembers the driver of each device it has seen live
  // (Controller::rememberDeviceDriver()) - rigDrivers() already includes
  // every role's own resolved binary, not just true extras: redundant
  // with what the server re-resolves from the role rows themselves, but
  // harmless (Controller::equipmentDrivers() dedupes), same as the old
  // free-text "drivers" column already was.
  gear.equipDrivers = rigDrivers(gear.picked, gear.equip, client.controllerData("indiactivedrivers"));
  for (const binary of gear.equipDrivers) desired.push({ role: "driver", device: binary });

  const sig = JSON.stringify(desired);
  if (sig === gear.equipRowsSig) return;
  gear.equipRowsSig = sig;

  const rows = (client.get(client.topics.property("GlobalDatastore", "equipments")) || {}).rows || [];
  const current = rows.map((r, i) => ({ i, r })).filter(({ r }) => r.name === gear.equip.name);
  // Normal roles match by role (at most one draft device per role);
  // "driver" rows have no other identity than their own binary name.
  const matched = new Set();
  for (const d of desired) {
    const existing = current.find(({ r }) => !matched.has(r)
      && (d.role === "driver" ? r.role === "driver" && r.device === d.device : r.role === d.role));
    if (existing) {
      matched.add(existing.r);
      if (existing.r.device !== d.device) client.gridUpdate("GlobalDatastore", "equipments", existing.i, { name: gear.equip.name, device: d.device, role: d.role });
    } else {
      client.gridCreate("GlobalDatastore", "equipments", { name: gear.equip.name, device: d.device, role: d.role });
    }
  }
  // Highest index first: gridDelete shifts every later row's index.
  const stale = current.filter(({ r }) => !matched.has(r)).sort((a, b) => b.i - a.i);
  for (const { i } of stale) client.gridDelete("GlobalDatastore", "equipments", i);

  gear.equipRowCreated = true;
  saveGlobalDatastore(client);
}

// buildRoleEditor() now bundles the device picker (devicepicker.js -
// starts the drivers of the picked product, "My device is not listed"
// reveals the role's catalog family driver list) with the device-name
// field below - imported from roleeditor.js, shared with the equipment
// cards' own role editor (issue #262 equipment-screen regroup).

// ---- Steps 2-6 (camera/mount/filter/focuser/guide camera): one device
// role each, built from the same shape - the family's driver list (hidden
// behind an "add" button for optional roles), a single-field picker (a
// plain text input + datalist, filtered from controllerdata.
// indiactivedrivers by family - see buildDeviceNameField()), and for
// camera/guide camera an inline optics mini-form (name/focal/diameter
// only - reducer/type default silently). Everything commits on its own
// "change" event, immediately, no separate save step.
export function renderDeviceStep(client, container, setValid, gear, spec) {
  const scope = client.scope();
  const introEl = el("p", { class: "muted small", text: t(spec.introKey) });
  container.appendChild(introEl);

  const searchSection = el("div");
  let revealed = spec.mandatory || !!gear.equip[spec.equipCol];
  let editor = null;
  let addBtn = null;
  function reveal() {
    revealed = true;
    if (addBtn) addBtn.classList.add("hidden");
    searchSection.classList.remove("hidden");
    if (editor) editor.sync();
  }
  if (spec.builtInto) renderBuiltIn(client, scope, container, gear, spec, () => {
    // The camera stands in for a separate device: forget that pick.
    delete gear.picked[spec.equipCol];
    gear.pickMode[spec.equipCol] = "manual";
    gear.equip[spec.equipCol] = gear.equip[spec.builtInto];
    reveal();
  });
  if (!spec.mandatory) {
    addBtn = el("button", { class: "btn btn-sm", text: t(spec.addLabelKey), onclick: reveal });
    container.appendChild(addBtn);
    if (revealed) addBtn.classList.add("hidden");
  }
  if (!revealed) searchSection.classList.add("hidden");
  container.appendChild(searchSection);

  // A device already set for another role (e.g. the main camera for the
  // guide camera) is never auto-picked. "Guide through" is left out: it
  // is often the mount itself.
  const otherRoles = () => EQUIPMENT_ROLE_VALUES.filter((c) => c !== spec.equipCol && c !== "guidest4").map((c) => gear.equip[c]).filter(Boolean);
  // issue #273: the device-name field used to read GlobalDatastore's own
  // per-module DRIVER_INTERFACE-* LOV (client.resolveLov()), fed by that
  // module's own persistent INDI client connection - which turned out
  // unreliable across an indiserver kill/restart (ghost devices from
  // before the kill kept being recreated into the LOV, confirmed to
  // survive a disconnect/reconnect cycle even after
  // serverDisconnected() was overridden to clear it).
  // controllerdata.indiactivedrivers, by contrast, is stateless -
  // rebuilt from a fresh indi_getprop query on every systemwatcher tick,
  // never caching anything across a restart - and is exactly what the
  // regular INDI panel already relies on, which Gilles confirmed stays
  // correct through the same kill/restart.
  editor = buildRoleEditor(client, scope, searchSection, {
    id: "wizard-" + spec.equipCol, role: spec.equipCol, family: spec.family,
    get: () => gear.equip[spec.equipCol],
    set: (v) => { gear.equip[spec.equipCol] = v; checkValid(); },
    onStarted: (binaries) => binaries.forEach((b) => gear.started.add(b)),
    exclude: otherRoles,
    enabled: () => revealed,
    picked: { get: () => gear.picked[spec.equipCol] || null, set: (v) => { gear.picked[spec.equipCol] = v; } },
    pickMode: pickMode(gear, spec.equipCol),
    // Once resolved, "which camera do you image with?" is already
    // answered - keeps the question from lingering above the resolved
    // card (Gilles, 2026-12-18).
    onPickedChange: (p) => introEl.classList.toggle("hidden", p),
  });

  if (spec.withOptic) {
    const opticSlot = el("div");
    searchSection.appendChild(opticSlot);
    renderOpticPicker(client, scope, opticSlot, gear, spec.withOptic);
  }

  function checkValid() {
    setValid(!spec.mandatory || !!gear.equip[spec.equipCol]);
  }
  checkValid();

  return { dispose: scope.dispose };
}

// ---- Shared: role built into the main camera -----------------------------
// Some cameras carry a filter wheel or a focuser of their own (the device
// exposes FILTER_INTERFACE / FOCUSER_INTERFACE besides CCD). When the
// device picked for `spec.builtInto` does, say so and offer to use it.
function renderBuiltIn(client, scope, container, gear, spec, use) {
  const box = el("div", { class: "indi-hint level-ok small wizard-builtin hidden" });
  container.appendChild(box);
  let lastSig = null;
  function refresh(active) {
    const host = gear.equip[spec.builtInto];
    const device = host ? liveDevicesByName(active).get(host) : null;
    const has = !!device && Array.isArray(device.interfaces) && device.interfaces.includes(ROLE_INTERFACES[spec.equipCol]);
    const inUse = has && gear.equip[spec.equipCol] === host;
    const sig = JSON.stringify([has, inUse, host]);
    if (sig === lastSig) return;
    lastSig = sig;
    box.innerHTML = "";
    box.classList.toggle("hidden", !has);
    if (!has) return;
    box.appendChild(el("span", { text: t(inUse ? "wizard.builtin.used" : "wizard.builtin.found", { name: host }) }));
    if (!inUse) box.appendChild(el("button", { type: "button", class: "btn btn-sm", text: t("wizard.builtin.use"), onclick: () => { use(); refresh(active); } }));
  }
  scope.subscribe(client.topics.controllerData("indiactivedrivers"), (active) => refresh(active || []));
}

// buildDeviceNameField() itself now lives in roleeditor.js (issue #262
// equipment-screen regroup, shared with the equipment cards' own role
// editor) - imported above, unchanged.

// ---- Shared: optic picker for the camera/guide-camera steps ---------------
// Gilles, issue #273: common optics (seeded as default data) should be
// pickable from a LOV rather than always re-typed, but creating a new one
// (with every "optics" field, reducer/type included) must stay possible.
// Reuses the same "optics" global LOV a module's own optic.optic property
// already resolves through (libs/indimodule.cpp's giveMeAnOptic()) -
// existing rows are visible here even though no module has been loaded
// yet, that LOV is controller-scope, not tied to any one module.
//
// A plain dropdown of what actually exists, plus a "+" opening a modal to
// create a new one (Gilles, 2026-12-18: the previous inline "- Create a
// new optic -" row with an auto-commit-on-blur form below it looked
// unfinished - no visible Save, easy to mistake for broken).
export function renderOpticPicker(client, scope, container, gear, which, introKey) {
  const key = which === "main" ? "mainOpticName" : "guideOpticName";
  container.appendChild(el("p", { class: "muted small", text: t(introKey || (which === "main" ? "wizard.camera.opticIntro" : "wizard.guidecamera.opticIntro")) }));

  const existingSelect = el("select", { class: "field-input" });
  const addBtn = iconButton("add", t("wizard.optic.addNew"), openCreateDialog);
  container.appendChild(el("div", { class: "form-row" }, [existingSelect, addBtn]));

  function renderExisting() {
    const lov = client.resolveLov("GlobalDatastore", { globallov: "optics", lovScope: "controller" }) || {};
    const names = Object.keys(lov);
    existingSelect.innerHTML = "";
    if (!names.length) existingSelect.appendChild(el("option", { value: "" }, t("wizard.optic.none")));
    for (const [name, label] of Object.entries(lov)) existingSelect.appendChild(el("option", { value: name }, label));
    // First-ever default only (nothing picked yet) - never fall back to
    // "pick whatever's first" once gear[key] already holds a name, or a
    // gridCreate() just issued here can get silently overwritten by a
    // lovs update that arrives before the server round-trips it back in.
    if (!gear[key] && names.length) gear[key] = names[0];
    if (gear[key] && Object.prototype.hasOwnProperty.call(lov, gear[key])) existingSelect.value = gear[key];
  }
  existingSelect.addEventListener("change", () => { gear[key] = existingSelect.value; });
  scope.subscribe(client.topics.lovs(), renderExisting);
  renderExisting();

  function openCreateDialog() {
    const opticsProp = client.get(client.topics.property("GlobalDatastore", "optics"));
    if (!opticsProp) return;
    const defaultName = `${gear.equipName || ""} ${which === "main" ? "" : "guide "}optic`.trim();
    const form = buildElementsForm(client, "GlobalDatastore", opticsProp.elements, ["name", "focal", "diameter", "red", "type"], { name: defaultName });
    const errorMsg = el("div", { class: "muted small hidden" });
    const overlay = el("div", { class: "dialog-overlay" });
    function close() { overlay.remove(); }
    function save() {
      const { name, focal, diameter, red, type } = form.getValues();
      if (!name || !focal || !diameter) {
        errorMsg.textContent = t("wizard.optic.incomplete");
        errorMsg.classList.remove("hidden");
        return;
      }
      client.gridCreate("GlobalDatastore", "optics", { name, focal, diameter, red: red || 1, type: type || "" });
      gear[key] = name;
      close();
    }
    const dialog = el("div", { class: "dialog" }, [
      el("h3", { text: t("wizard.optic.newTitle") }),
      form.node,
      errorMsg,
      el("div", { class: "dialog-actions" }, [
        el("button", { class: "btn", onclick: close }, t("common.cancel")),
        el("button", { class: "btn btn-primary", onclick: save }, t("common.save")),
      ]),
    ]);
    overlay.appendChild(dialog);
    overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
    document.body.appendChild(overlay);
  }
}

// ---- Step: guiding interface (ST4) -----------------------------------------
// Different shape from the other optional roles on purpose (issue #273):
// the primary pick is among devices ALREADY live and exposing
// GUIDER_INTERFACE (the mount itself if it pulse-guides, the guide camera
// if it has a built-in ST4 port, or anything started earlier) - starting a
// brand new dedicated ST4 box is the secondary, rarer path.
export function renderGuidingStep(client, container, setValid, gear) {
  const scope = client.scope();
  container.appendChild(el("p", { class: "muted small", text: t("wizard.guiding.intro") }));

  const assignSlot = el("div");
  container.appendChild(assignSlot);
  let field = null;
  // Same move away from GlobalDatastore's own per-module LOV as the
  // device steps above (issue #273) - indiactivedrivers instead. Devices
  // that expose GUIDER_INTERFACE: the mount itself, a guide camera with
  // a built-in ST4 port, or a dedicated box. Telescopes/CCDs/Auxiliary
  // is only the fallback while a device's interfaces are not known yet.
  field = buildDeviceNameField(client, scope, assignSlot, {
    listId: "wizard-devices-guidest4",
    choices: (active) => roleChoices(active, { role: "guidest4", families: ["Telescopes", "CCDs", "Auxiliary"] }),
    get: () => gear.equip.guidest4,
    set: (v) => { gear.equip.guidest4 = v; },
    mode: pickMode(gear, "guidest4"),
  });

  const revealBtn = el("button", { class: "btn btn-sm", text: t("wizard.guiding.startDedicated") });
  container.appendChild(revealBtn);
  const searchSection = el("div", { class: "hidden" });
  container.appendChild(searchSection);
  revealBtn.addEventListener("click", () => { revealBtn.classList.add("hidden"); searchSection.classList.remove("hidden"); });
  if (gear.picked.guidest4) { revealBtn.classList.add("hidden"); searchSection.classList.remove("hidden"); }
  buildPickerBlock(client, scope, searchSection, {
    role: "guidest4", family: "Auxiliary",
    picked: { get: () => gear.picked.guidest4 || null, set: (v) => { gear.picked.guidest4 = v; } },
    onStarted: (binaries) => binaries.forEach((b) => gear.started.add(b)),
    onChange: () => { if (field) field.sync(); },
  });

  setValid(true); // optional - Next already works as "no guiding"
  return { dispose: scope.dispose };
}

// ---- Step: other accessories ----------------------------------------------
// Rotators, flat panels, dust covers, power boxes...: no role column of
// the rig and no module question, but their drivers belong to the rig so
// YE starts them with the rest. One device picker per accessory, picks
// stored as gear.picked["accessory-<n>"]; rigDrivers() adds them to the
// rig's "drivers" column.
function renderAccessoriesStep(client, container, setValid, gear) {
  const scope = client.scope();
  container.appendChild(el("p", { class: "muted small", text: t("wizard.accessories.intro") }));
  const list = el("div", { class: "wizard-accessories" });
  container.appendChild(list);
  const keys = Object.keys(gear.picked).filter((k) => k.startsWith("accessory-") && gear.picked[k]);
  function addPicker(key) {
    const slot = el("div", { class: "wizard-accessory" });
    list.appendChild(slot);
    buildPickerBlock(client, scope, slot, {
      role: "accessory", family: "Auxiliary",
      picked: { get: () => gear.picked[key] || null, set: (v) => { gear.picked[key] = v; } },
      onStarted: (binaries) => binaries.forEach((b) => gear.started.add(b)),
    });
  }
  keys.forEach(addPicker);
  let next = keys.reduce((n, k) => Math.max(n, Number(k.slice(10)) || 0), 0);
  container.appendChild(el("button", { class: "btn btn-sm", text: t("wizard.accessories.add"), onclick: () => addPicker(`accessory-${++next}`) }));
  setValid(true); // optional
  return { dispose: scope.dispose };
}

// ---- Step: location ---------------------------------------------------------
// Unchanged shape from before (pick an existing GlobalDatastore "locations"
// row or create one) - the one place this wizard still lets you choose
// among several existing rows instead of building exactly one, since a
// location is commonly reused across several equipment sets.
export function renderLocationStep(client, container, setValid, gear) {
  // Gilles, 2026-12-18: "directement sur le front" - a bundled world-city
  // dataset (front/geo-data/), no backend round trip. Picking a result
  // just creates a "locations" row the same way the plain "New location"
  // form below already does.
  const searchBtn = el("button", {
    class: "btn btn-sm", text: t("wizard.location.searchCity"),
    onclick: () => openCitySearchDialog(({ name, lat, lon, alt }) => {
      client.gridCreate("GlobalDatastore", "locations", { name, lat, lon, alt });
    }),
  });
  return renderSimpleGridStep(client, container, setValid, gear, {
    propName: "locations",
    introKey: "wizard.location.intro",
    addLabelKey: "wizard.location.add",
    rowLabel: (row) => `${row.name || "—"} — ${row.lat ?? "?"}, ${row.lon ?? "?"}`,
    extraButton: searchBtn,
  });
}

// Generic "list GlobalDatastore.<propName>'s rows, offer an Add form, pick
// one by radio" - only used by the location step now (camera/mount/...
// each build exactly one row of their own instead of picking among
// several).
function renderSimpleGridStep(client, container, setValid, gear, { propName, introKey, addLabelKey, rowLabel, extraButton }) {
  const scope = client.scope();
  container.appendChild(el("p", { class: "muted small", text: t(introKey) }));
  const list = el("ul", { class: "wizard-select-list" });
  container.appendChild(list);
  const formSlot = el("div", { class: "hidden" });
  const addBtn = el("button", { class: "btn btn-sm", text: t(addLabelKey), onclick: openForm });
  container.appendChild(extraButton ? el("div", { class: "form-row" }, [addBtn, extraButton]) : addBtn);
  container.appendChild(formSlot);

  function openForm() {
    const prop = client.get(client.topics.property("GlobalDatastore", propName));
    if (!prop) return;
    formSlot.innerHTML = "";
    formSlot.classList.remove("hidden");
    const form = buildElementsForm(client, "GlobalDatastore", prop.elements, prop.gridheaders || [], {});
    formSlot.appendChild(form.node);
    formSlot.appendChild(el("div", { class: "form-row" }, [
      el("button", { class: "btn btn-sm", text: t("common.cancel"), onclick: () => formSlot.classList.add("hidden") }),
      el("button", { class: "btn btn-primary btn-sm", text: t("wizard.add"), onclick: () => {
        client.gridCreate("GlobalDatastore", propName, form.getValues());
        formSlot.classList.add("hidden");
      } }),
    ]));
  }

  function refresh() {
    const prop = client.get(client.topics.property("GlobalDatastore", propName));
    const rows = (prop && prop.rows) || [];
    const names = rows.map((r) => r.name).filter(Boolean);
    if (names.length === 0) gear[propName] = null;
    else if (!names.includes(gear[propName])) gear[propName] = names[0];
    list.innerHTML = "";
    for (const row of rows) {
      const radio = el("input", { type: "radio", name: `wizard-select-${propName}` });
      radio.checked = row.name === gear[propName];
      radio.addEventListener("change", () => { gear[propName] = row.name; });
      list.appendChild(el("li", { class: "small" }, [
        el("label", { class: "wizard-select-row" }, [radio, el("span", { text: rowLabel(row) })]),
      ]));
    }
    setValid(rows.length > 0);
  }
  scope.subscribe(client.topics.property("GlobalDatastore", propName), refresh);
  return { dispose: scope.dispose };
}

// ---- Auto-load modules (issue #273: never show a module checklist) --------
// Runs once (guarded by gear.modulesLoaded), triggered from the save step -
// the very last one, so every other answer (equipment, optics, location)
// is already settled by the time anything actually gets created (Gilles:
// modules were being instantiated too early, right after the GPS step,
// before the location was even picked). A module is loaded the moment
// every role in its own MANDATORY_ROLES is filled in gear.equip, nothing
// to pick by hand. Devices/optic/location/slaves are wired as soon as each
// instance actually exists (event-driven on topics.modules(), same
// reasoning the old per-module wiring already used).
export function autoLoadModules(client, gear, { exclude = [] } = {}) {
  if (gear.modulesLoaded) return;
  gear.modulesLoaded = true;

  const toLoad = Object.keys(MANDATORY_ROLES).filter((lib) => {
    if (exclude.includes(lib)) return false;
    const roles = DEVICE_ROLES[lib] || {};
    return MANDATORY_ROLES[lib].every((role) => gear.equip[roles[role]]);
  });
  gear.loadedModules = toLoad;
  if (toLoad.length === 0) return;

  for (const lib of toLoad) client.loadModule(lib, `${gear.equipName}-${capitalize(lib)}`);

  const wired = new Set();
  const unsub = gear.scope.subscribe(client.topics.modules(), (names) => {
    for (const lib of toLoad) {
      const ownName = `${gear.equipName}-${capitalize(lib)}`;
      if (wired.has(lib) || !(names || []).includes(ownName)) continue;
      wired.add(lib);
      const roles = DEVICE_ROLES[lib] || {};
      for (const [role, equipCol] of Object.entries(roles)) {
        if (gear.equip[equipCol]) client.setValue(ownName, "devices", role, gear.equip[equipCol]);
      }
      if (HAS_OPTIC.has(lib)) {
        const opticName = USES_GUIDE_OPTIC.has(lib) ? gear.guideOpticName : gear.mainOpticName;
        if (opticName) client.setValue(ownName, "optic", "optic", opticName);
      }
      if (HAS_LOCATION.has(lib) && gear.locations) client.setValue(ownName, "location", "location", gear.locations);
      for (const { elt, lib: slaveLib } of SLAVE_SCHEMA[lib] || []) {
        if (!toLoad.includes(slaveLib)) continue;
        const slaveName = `${gear.equipName}-${capitalize(slaveLib)}`;
        if ((names || []).includes(slaveName)) client.setValue(ownName, "slaves", elt, slaveName);
      }
    }
    if (wired.size === toLoad.length) unsub();
  });
}

// ---- Step: save as a named configuration ---------------------------------
// client.saveConfiguration()/loadConfiguration() as before, last step, no
// "Next" to gate (Finish just closes the wizard). Prefilled with the name
// given at the very first step (Gilles, issue #273), with a one-click
// short alternative suggested alongside it (first 3 letters, uppercased)
// for whoever would rather not reuse the long descriptive name as-is.
export function renderSaveStep(client, container, setValid, gear, { exclude } = {}) {
  finalizeEquipRow(client, gear);
  autoLoadModules(client, gear, { exclude });
  const scope = client.scope();
  container.appendChild(el("p", { class: "muted small", text: t("wizard.save.intro") }));

  const list = el("ul");
  container.appendChild(list);
  const nameInput = el("input", { type: "text", class: "field-input", placeholder: t("views.configNamePlaceholder"), value: (gear && gear.equipName) || "" });
  const row = [nameInput];
  const shortName = ((gear && gear.equipName) || "").replace(/\s+/g, "").slice(0, 3).toUpperCase();
  if (shortName) row.push(el("button", { class: "btn btn-sm", text: t("wizard.save.useShort", { name: shortName }), onclick: () => { nameInput.value = shortName; } }));
  // Gilles, issue #273: save each created module's own profile under the
  // same name as the configuration - PS, one per loaded module.
  row.push(el("button", { class: "btn btn-primary btn-sm", text: t("views.saveCurrentAs"), onclick: () => {
    if (!nameInput.value) return;
    // The rig picked here is the configuration's setup (CONFIGURATIONSETUPS,
    // issue #365), not a column of the rig itself.
    client.saveConfiguration(nameInput.value, { equipment: gear.equip.name || "" });
    for (const lib of gear.loadedModules || []) client.saveProfile(`${gear.equipName}-${capitalize(lib)}`, nameInput.value);
  } }));
  container.appendChild(el("div", { class: "form-row" }, row));

  function refresh() {
    const confs = client.get(client.topics.controllerData("availableconfs")) || {};
    const currentconf = client.get(client.topics.controllerData("currentconf"));
    list.innerHTML = "";
    for (const [name, modlist] of Object.entries(confs)) {
      const li = el("li");
      li.appendChild(el("span", { class: "spacer small", text: `${name}${currentconf === name ? t("views.current") : ""} — ${(modlist || []).length} ${t("views.moduleCountSuffix")}` }));
      li.appendChild(el("button", { class: "btn btn-sm", text: t("views.load"), onclick: () => client.loadConfiguration(name) }));
      li.appendChild(iconButton("delete", t("views.deleteConfiguration"), () => {
        if (confirm(t("views.deleteConfigurationConfirm", { name }))) client.deleteConfiguration(name);
      }, { danger: true }));
      list.appendChild(li);
    }
  }
  scope.subscribe(client.topics.controllerData("availableconfs"), refresh);
  scope.subscribe(client.topics.controllerData("currentconf"), refresh);

  setValid(true);
  return { dispose: scope.dispose };
}
