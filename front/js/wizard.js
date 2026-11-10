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

// Equipments grid columns a module's own giveMeADevice() calls map onto
// (see <lib>.cpp constructors) - guider's own "camera" role is really the
// GUIDE camera, hence "guidecamera" rather than "camera" here.
const DEVICE_ROLES = {
  focus: { camera: "camera", focuser: "focuser", filter: "filter" },
  guider: { camera: "guidecamera", guider: "guidest4" },
  sequencer: { camera: "camera", filter: "filter" },
  navigator: { camera: "camera", mount: "mount", gps: "gps" },
  inspector: { camera: "camera", focuser: "focuser" },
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
const MANDATORY_ROLES = {
  focus: ["camera", "focuser"],
  guider: ["camera", "guider"],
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
const HAS_OPTIC = new Set(["focus", "guider", "sequencer", "navigator", "inspector", "polar"]);
const USES_GUIDE_OPTIC = new Set(["guider"]);

// Modules that get a "location" property (giveMeALocation()).
const HAS_LOCATION = new Set(["planner", "navigator", "parkmanager"]);

// Mirrors each module's own "slaves" property (<lib>.json) - wired
// automatically now (no more manual "set slaves" checkbox) whenever both
// ends of a link got auto-loaded together.
const SLAVE_SCHEMA = {
  planner: [{ elt: "sequencemodule", lib: "sequencer" }, { elt: "navigatormodule", lib: "navigator" }],
  sequencer: [{ elt: "focusmodule", lib: "focus" }, { elt: "guidermodule", lib: "guider" }],
  navigator: [{ elt: "plannermodule", lib: "planner" }],
  parkmanager: [{ elt: "plannermodule", lib: "planner" }],
};

function capitalize(s) {
  return s ? s.charAt(0).toUpperCase() + s.slice(1).toLowerCase() : s;
}

// Device-role step specs - each one a question in plain terms, backed by
// one equipments column and one catalogue family to search (see
// /usr/share/indi/drivers.xml's own <devGroup group="..."> values).
const CAMERA_SPEC = { equipCol: "camera", family: "CCDs", mandatory: true, introKey: "wizard.camera.intro", withOptic: "main" };
const MOUNT_SPEC = { equipCol: "mount", family: "Telescopes", mandatory: true, introKey: "wizard.mount.intro" };
const FILTER_SPEC = { equipCol: "filter", family: "Filter Wheels", mandatory: false, introKey: "wizard.filter.intro", addLabelKey: "wizard.filter.add" };
const FOCUSER_SPEC = { equipCol: "focuser", family: "Focusers", mandatory: false, introKey: "wizard.focuser.intro", addLabelKey: "wizard.focuser.add" };
const GUIDECAMERA_SPEC = { equipCol: "guidecamera", family: "CCDs", mandatory: false, introKey: "wizard.guidecamera.intro", addLabelKey: "wizard.guidecamera.add", withOptic: "guide" };
const GPS_SPEC = { equipCol: "gps", family: "Auxiliary", mandatory: false, introKey: "wizard.gps.intro", addLabelKey: "wizard.gps.add" };

const STEPS = [
  { titleKey: "wizard.step.name", render: renderNameStep },
  { titleKey: "wizard.step.camera", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, CAMERA_SPEC) },
  { titleKey: "wizard.step.mount", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, MOUNT_SPEC) },
  { titleKey: "wizard.step.filter", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, FILTER_SPEC) },
  { titleKey: "wizard.step.focuser", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, FOCUSER_SPEC) },
  { titleKey: "wizard.step.guidecamera", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, GUIDECAMERA_SPEC) },
  { titleKey: "wizard.step.guiding", render: renderGuidingStep },
  { titleKey: "wizard.step.gps", render: (c, b, sv, g) => renderDeviceStep(c, b, sv, g, GPS_SPEC) },
  { titleKey: "wizard.step.location", render: renderLocationStep },
  { titleKey: "wizard.step.save", render: renderSaveStep },
];

export function openSetupWizard(client) {
  let stepIndex = 0;
  let stepDispose = null;
  let valid = false;
  // Carried across every step - the equipments/optics rows being built,
  // and which locations row is picked (same role the old wizardSelection
  // held). `scope` is a subscription scope that outlives any single step
  // (autoLoadModules()'s own wiring keeps running across steps/back-and-
  // forth navigation), disposed only when the whole wizard closes.
  const gear = {
    scope: client.scope(),
    equipName: null,
    equip: { name: "", host: "", camera: "", mount: "", focuser: "", filter: "", guidecamera: "", guidest4: "", gps: "", dome: "", weather: "" },
    mainOpticName: null,
    guideOpticName: null,
    locations: null,
    modulesLoaded: false,
    loadedModules: [],
  };

  const stepperEl = el("div", { class: "wizard-stepper" });
  const bodyEl = el("div", { class: "wizard-body" });
  const backBtn = el("button", { class: "btn btn-sm", onclick: goBack }, t("wizard.back"));
  const nextBtn = el("button", { class: "btn btn-primary btn-sm", onclick: goNext });
  const fullscreenBtn = el("button", { class: "btn-icon", title: t("wizard.fullscreen"), onclick: toggleFullscreen }, [icon("open_in_full")]);
  const closeBtn = el("button", { class: "btn-icon", title: t("common.close"), onclick: close }, [icon("close")]);

  const dialog = el("div", { class: "dialog wizard-dialog" }, [
    el("div", { class: "wizard-header" }, [el("h3", { text: t("wizard.title") }), fullscreenBtn, closeBtn]),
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
    STEPS.forEach((s, i) => {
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
    nextBtn.textContent = stepIndex === STEPS.length - 1 ? t("wizard.finish") : t("wizard.next");
    setValid(false);
    const result = STEPS[stepIndex].render(client, bodyEl, setValid, gear);
    stepDispose = result && result.dispose;
  }

  function goNext() {
    if (!valid) return;
    if (stepIndex < STEPS.length - 1) { stepIndex++; renderStepper(); renderStep(); }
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
    gear.scope.dispose();
    document.removeEventListener("keydown", onKeydown);
    overlay.remove();
  }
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
function renderNameStep(client, container, setValid, gear) {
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

// ---- Turns the draft gear.equip into a real "equipments" row ---------------
// The one and only write of this row, called once from the save step
// (finalizeEquipment()) once every other answer is already settled.
function finalizeEquipRow(client, gear) {
  if (gear.equipRowCreated) return;
  gear.equipRowCreated = true;
  const serverRows = (client.get(client.topics.property("GlobalDatastore", "servers")) || {}).rows || [];
  gear.equip.host = serverRows.length ? serverRows[0].name : "";
  client.gridCreate("GlobalDatastore", "equipments", gear.equip);
}

function normalizeForSearch(s) {
  return s.normalize("NFD").replace(/[̀-ͯ]/g, "").toLowerCase();
}

// ---- Shared: "start a new INDI driver" search, scoped to one catalogue
// family (same search-from-3-characters pattern as views.js's own
// buildIndiPanel, just pre-filtered). Connecting is the server's own job
// now (Controller::startIndiDriver(), issue #273) - it would otherwise
// enumerate nothing until connected, the same mistake waiting to happen
// in every single caller rather than fixed once centrally.
function renderDriverCatalogPicker(client, scope, container, family) {
  container.appendChild(el("p", { class: "muted small", text: t("wizard.device.searchHint") }));
  const searchInput = el("input", { type: "text", class: "field-input", placeholder: t("views.indiDriverSearchPlaceholder") });
  container.appendChild(searchInput);
  const resultsList = el("ul");
  container.appendChild(resultsList);
  function render() {
    const query = normalizeForSearch(searchInput.value.trim());
    resultsList.innerHTML = "";
    if (query.length < 3) return;
    const drivers = (client.get(client.topics.controllerData("indidrivers")) || []).filter((d) => d.family === family);
    for (const d of drivers) {
      if (!normalizeForSearch(d.label).includes(query)) continue;
      const li = el("li");
      li.appendChild(el("span", { class: "spacer small", text: d.label }));
      li.appendChild(el("button", { class: "btn btn-sm", onclick: () => client.indiLoadDriver(d.binary) }, t("views.start")));
      resultsList.appendChild(li);
    }
  }
  searchInput.addEventListener("input", render);
  scope.subscribe(client.topics.controllerData("indidrivers"), render);
}

// ---- Steps 2-6 (camera/mount/filter/focuser/guide camera): one device
// role each, built from the same shape - a catalogue search (hidden
// behind an "add" button for optional roles), a single-field picker (a
// plain text input + datalist, filtered from controllerdata.
// indiactivedrivers by family - see renderAssignment()'s own comment for
// why this doesn't go through GlobalDatastore's own LOV), and for
// camera/guide camera an inline optics mini-form (name/focal/diameter
// only - reducer/type default silently). Everything commits on its own
// "change" event, immediately, no separate save step.
function renderDeviceStep(client, container, setValid, gear, spec) {
  const scope = client.scope();
  container.appendChild(el("p", { class: "muted small", text: t(spec.introKey) }));

  const searchSection = el("div");
  let revealed = spec.mandatory || !!gear.equip[spec.equipCol];
  if (!spec.mandatory) {
    const addBtn = el("button", { class: "btn btn-sm", text: t(spec.addLabelKey), onclick: () => {
      revealed = true;
      addBtn.classList.add("hidden");
      searchSection.classList.remove("hidden");
    } });
    container.appendChild(addBtn);
    if (revealed) addBtn.classList.add("hidden");
  }
  if (!revealed) searchSection.classList.add("hidden");
  container.appendChild(searchSection);

  renderDriverCatalogPicker(client, scope, searchSection, spec.family);

  const assignSlot = el("div");
  searchSection.appendChild(assignSlot);
  let currentInput = null;

  // issue #273: this used to read GlobalDatastore's own per-module
  // DRIVER_INTERFACE-* LOV (client.resolveLov()), fed by that module's
  // own persistent INDI client connection - which turned out unreliable
  // across an indiserver kill/restart (ghost devices from before the
  // kill kept being recreated into the LOV, confirmed to survive a
  // disconnect/reconnect cycle even after serverDisconnected() was
  // overridden to clear it). controllerdata.indiactivedrivers, by
  // contrast, is stateless - rebuilt from a fresh indi_getprop query on
  // every systemwatcher tick, never caching anything across a restart -
  // and is exactly what the regular INDI panel already relies on, which
  // Gilles confirmed stays correct through the same kill/restart. Plain
  // filtered datalist here instead of buildElementsForm(), since the
  // field no longer goes through a LOV-bound element at all.
  function renderAssignment() {
    const drivers = (client.get(client.topics.controllerData("indiactivedrivers")) || []).filter((d) => d.family === spec.family);
    const names = drivers.map((d) => d.name || d.label);
    const autoValue = gear.equip[spec.equipCol] || (names.length === 1 ? names[0] : "");

    assignSlot.innerHTML = "";
    const listId = "wizard-devices-" + spec.equipCol;
    const datalist = el("datalist", { id: listId });
    for (const n of names) datalist.appendChild(el("option", { value: n }));
    currentInput = el("input", { type: "text", class: "field-input", list: listId, value: autoValue });
    currentInput.addEventListener("change", commit);
    assignSlot.appendChild(currentInput);
    assignSlot.appendChild(datalist);

    if (autoValue && autoValue !== gear.equip[spec.equipCol]) commit();
    else checkValid();
  }
  scope.subscribe(client.topics.controllerData("indiactivedrivers"), renderAssignment);
  renderAssignment();

  if (spec.withOptic) {
    const opticSlot = el("div");
    searchSection.appendChild(opticSlot);
    renderOpticPicker(client, scope, opticSlot, gear, spec.withOptic);
  }

  function commit() {
    gear.equip[spec.equipCol] = (currentInput && currentInput.value) || "";
    checkValid();
  }

  function checkValid() {
    setValid(!spec.mandatory || !!gear.equip[spec.equipCol]);
  }
  checkValid();

  return { dispose: scope.dispose };
}

// ---- Shared: optic picker for the camera/guide-camera steps ---------------
// Gilles, issue #273: common optics (seeded as default data) should be
// pickable from a LOV rather than always re-typed, but creating a new one
// (with every "optics" field, reducer/type included) must stay possible.
// Reuses the same "optics" global LOV a module's own optic.optic property
// already resolves through (libs/indimodule.cpp's giveMeAnOptic()) -
// existing rows are visible here even though no module has been loaded
// yet, that LOV is controller-scope, not tied to any one module.
function renderOpticPicker(client, scope, container, gear, which) {
  const key = which === "main" ? "mainOpticName" : "guideOpticName";
  container.appendChild(el("p", { class: "muted small", text: t(which === "main" ? "wizard.camera.opticIntro" : "wizard.guidecamera.opticIntro") }));

  const existingSelect = el("select", { class: "field-input" });
  container.appendChild(existingSelect);
  const createSlot = el("div");
  container.appendChild(createSlot);

  function renderExisting() {
    const lov = client.resolveLov("GlobalDatastore", { globallov: "optics", lovScope: "controller" }) || {};
    const prev = existingSelect.value;
    existingSelect.innerHTML = "";
    existingSelect.appendChild(el("option", { value: "" }, t("wizard.optic.createNew")));
    for (const [name, label] of Object.entries(lov)) existingSelect.appendChild(el("option", { value: name }, label));
    if (gear[key] && Object.prototype.hasOwnProperty.call(lov, gear[key])) existingSelect.value = gear[key];
    else if (Object.prototype.hasOwnProperty.call(lov, prev)) existingSelect.value = prev;
    createSlot.classList.toggle("hidden", existingSelect.value !== "");
  }
  existingSelect.addEventListener("change", () => {
    createSlot.classList.toggle("hidden", existingSelect.value !== "");
    if (existingSelect.value) gear[key] = existingSelect.value;
  });
  scope.subscribe(client.topics.lovs(), renderExisting);
  renderExisting();

  const opticsProp = client.get(client.topics.property("GlobalDatastore", "optics"));
  if (!opticsProp) return;
  const already = gear[key];
  const defaultName = already || `${gear.equipName || ""} ${which === "main" ? "" : "guide "}optic`.trim();
  const createForm = buildElementsForm(client, "GlobalDatastore", opticsProp.elements, ["name", "focal", "diameter", "red", "type"], { name: defaultName });
  createForm.node.addEventListener("change", () => {
    if (existingSelect.value) return; // an existing row is picked, this form is hidden
    const { name, focal, diameter, red, type } = createForm.getValues();
    if (!name || !focal || !diameter) return;
    if (!gear[key]) {
      client.gridCreate("GlobalDatastore", "optics", { name, focal, diameter, red: red || 1, type: type || "" });
    } else {
      const rows = (client.get(client.topics.property("GlobalDatastore", "optics")) || {}).rows || [];
      const idx = rows.findIndex((r) => r.name === gear[key]);
      if (idx >= 0) client.gridUpdate("GlobalDatastore", "optics", idx, { name, focal, diameter, red: red || 1, type: type || "" });
    }
    gear[key] = name;
  });
  createSlot.appendChild(createForm.node);
}

// ---- Step: guiding interface (ST4) -----------------------------------------
// Different shape from the other optional roles on purpose (issue #273):
// the primary pick is among devices ALREADY live and exposing
// GUIDER_INTERFACE (the mount itself if it pulse-guides, the guide camera
// if it has a built-in ST4 port, or anything started earlier) - starting a
// brand new dedicated ST4 box is the secondary, rarer path.
function renderGuidingStep(client, container, setValid, gear) {
  const scope = client.scope();
  container.appendChild(el("p", { class: "muted small", text: t("wizard.guiding.intro") }));

  const assignSlot = el("div");
  container.appendChild(assignSlot);
  let currentInput = null;
  function commitGuiding() {
    gear.equip.guidest4 = (currentInput && currentInput.value) || "";
  }
  // Same move away from GlobalDatastore's own per-module LOV as the
  // device steps above (issue #273) - indiactivedrivers instead. No
  // catalogue family maps cleanly to "exposes a guiding interface" (it
  // can be the mount itself, a guide camera with a built-in ST4 port, or
  // a dedicated box filed under Auxiliary) - Telescopes/CCDs/Auxiliary
  // together is a deliberately generous net, the user picks the right
  // one by name.
  function renderAssignment() {
    const drivers = (client.get(client.topics.controllerData("indiactivedrivers")) || [])
      .filter((d) => ["Telescopes", "CCDs", "Auxiliary"].includes(d.family));
    const names = drivers.map((d) => d.name || d.label);
    const autoValue = gear.equip.guidest4 || (names.length === 1 ? names[0] : "");

    assignSlot.innerHTML = "";
    const datalist = el("datalist", { id: "wizard-devices-guidest4" });
    for (const n of names) datalist.appendChild(el("option", { value: n }));
    currentInput = el("input", { type: "text", class: "field-input", list: "wizard-devices-guidest4", value: autoValue });
    currentInput.addEventListener("change", commitGuiding);
    assignSlot.appendChild(currentInput);
    assignSlot.appendChild(datalist);

    if (autoValue && autoValue !== gear.equip.guidest4) commitGuiding();
  }
  scope.subscribe(client.topics.controllerData("indiactivedrivers"), renderAssignment);
  renderAssignment();

  const revealBtn = el("button", { class: "btn btn-sm", text: t("wizard.guiding.startDedicated") });
  container.appendChild(revealBtn);
  const searchSection = el("div", { class: "hidden" });
  container.appendChild(searchSection);
  revealBtn.addEventListener("click", () => { revealBtn.classList.add("hidden"); searchSection.classList.remove("hidden"); });
  renderDriverCatalogPicker(client, scope, searchSection, "Auxiliary");

  setValid(true); // optional - Next already works as "no guiding"
  return { dispose: scope.dispose };
}

// ---- Step: location ---------------------------------------------------------
// Unchanged shape from before (pick an existing GlobalDatastore "locations"
// row or create one) - the one place this wizard still lets you choose
// among several existing rows instead of building exactly one, since a
// location is commonly reused across several equipment sets.
function renderLocationStep(client, container, setValid, gear) {
  return renderSimpleGridStep(client, container, setValid, gear, {
    propName: "locations",
    introKey: "wizard.location.intro",
    addLabelKey: "wizard.location.add",
    rowLabel: (row) => `${row.name || "—"} — ${row.lat ?? "?"}, ${row.lon ?? "?"}`,
  });
}

// Generic "list GlobalDatastore.<propName>'s rows, offer an Add form, pick
// one by radio" - only used by the location step now (camera/mount/...
// each build exactly one row of their own instead of picking among
// several).
function renderSimpleGridStep(client, container, setValid, gear, { propName, introKey, addLabelKey, rowLabel }) {
  const scope = client.scope();
  container.appendChild(el("p", { class: "muted small", text: t(introKey) }));
  const list = el("ul", { class: "wizard-select-list" });
  container.appendChild(list);
  const formSlot = el("div", { class: "hidden" });
  const addBtn = el("button", { class: "btn btn-sm", text: t(addLabelKey), onclick: openForm });
  container.appendChild(addBtn);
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
function autoLoadModules(client, gear) {
  if (gear.modulesLoaded) return;
  gear.modulesLoaded = true;

  const toLoad = Object.keys(MANDATORY_ROLES).filter((lib) => {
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
function renderSaveStep(client, container, setValid, gear) {
  finalizeEquipRow(client, gear);
  autoLoadModules(client, gear);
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
    client.saveConfiguration(nameInput.value);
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
