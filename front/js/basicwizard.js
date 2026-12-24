// js/basicwizard.js - "Quick wizard" experiment (issue #262/#273, Gilles
// 2026-12-18): same gear/engine as wizard.js (one draft object, one
// finalizeEquipRow()/autoLoadModules() at the end), compressed into 3
// dense screens instead of 11 single-question steps - run side by side
// with the full wizard (two sidebar entries in GlobalDatastore) so Gilles
// can compare the two flows before picking one.
//
// Phase 1 "Optics & position": name the equipment set, main/guide optic,
// location - no hardware/INDI vocabulary at all.
// Phase 2 "Hardware": camera/mount (mandatory - no motorized mount means
// nothing useful can be built) plus filter/focuser/guide camera/guiding
// interface/GPS, all optional and collapsed by default like the full
// wizard's own steps.
// Phase 3: automatic, same save screen as the full wizard, minus
// Parkmanager (judged superfluous for this flow).

import { el } from "./dom.js";
import { t } from "./i18n.js";
import {
  runWizard, renderNameStep, renderDeviceStep, renderGuidingStep,
  renderOpticPicker, renderLocationStep, renderSaveStep,
  CAMERA_SPEC, MOUNT_SPEC, FILTER_SPEC, FOCUSER_SPEC, GUIDECAMERA_SPEC, GPS_SPEC,
} from "./wizard.js";

// Optics are gathered up front here (phase 1), not alongside the camera/
// guide camera like the full wizard does - these two specs opt out of
// that inline optic form since renderOpticsPositionStep below already
// covers it, so it is never shown twice.
const HW_CAMERA_SPEC = { ...CAMERA_SPEC, withOptic: undefined };
const HW_GUIDECAMERA_SPEC = { ...GUIDECAMERA_SPEC, withOptic: undefined };

function renderSection(titleKey, render) {
  return (client, container, setValid, gear) => {
    container.appendChild(el("div", { class: "indi-section-title", text: t(titleKey) }));
    return render(client, container, setValid, gear);
  };
}

// Runs several of wizard.js's own per-role renderers on one screen
// instead of one each - every renderer already just appends into
// whatever container it is given and calls its own setValid, so this
// only combines those into one aggregate validity (all mandatory parts
// valid) for the composite step.
function renderCombined(client, container, setValid, gear, sections) {
  const valid = sections.map(() => false);
  function recompute() { setValid(valid.every(Boolean)); }
  const disposers = [];
  sections.forEach((render, i) => {
    if (i > 0) container.appendChild(el("div", { class: "settings-sep" }));
    const result = render(client, container, (v) => { valid[i] = !!v; recompute(); }, gear);
    if (result && result.dispose) disposers.push(result.dispose);
  });
  recompute();
  return { dispose: () => disposers.forEach((d) => d()) };
}

// Optional, collapsed behind a button like the full wizard's own
// optional roles - auto-revealed if a guide optic was already picked
// (coming back to this step after moving on).
function renderGuideOpticSection(client, container, setValid, gear) {
  const scope = client.scope();
  const btn = el("button", { class: "btn btn-sm", text: t("wizard.basic.addGuideOptic") });
  const slot = el("div");
  function reveal() { btn.classList.add("hidden"); renderOpticPicker(client, scope, slot, gear, "guide"); }
  container.appendChild(btn);
  container.appendChild(slot);
  if (gear.guideOpticName) reveal(); else btn.addEventListener("click", reveal);
  setValid(true);
  return { dispose: scope.dispose };
}

function renderMainOpticSection(client, container, setValid, gear) {
  const scope = client.scope();
  renderOpticPicker(client, scope, container, gear, "main", "wizard.basic.mainOptic.intro");
  setValid(true);
  return { dispose: scope.dispose };
}

function renderOpticsPositionStep(client, container, setValid, gear) {
  return renderCombined(client, container, setValid, gear, [
    renderSection("wizard.step.name", renderNameStep),
    renderSection("wizard.basic.mainOptic", renderMainOpticSection),
    renderSection("wizard.basic.guideOptic", renderGuideOpticSection),
    renderSection("wizard.step.location", renderLocationStep),
  ]);
}

function renderHardwareStep(client, container, setValid, gear) {
  return renderCombined(client, container, setValid, gear, [
    renderSection("wizard.step.camera", (c, ct, sv, g) => renderDeviceStep(c, ct, sv, g, HW_CAMERA_SPEC)),
    renderSection("wizard.step.mount", (c, ct, sv, g) => renderDeviceStep(c, ct, sv, g, MOUNT_SPEC)),
    renderSection("wizard.step.filter", (c, ct, sv, g) => renderDeviceStep(c, ct, sv, g, FILTER_SPEC)),
    renderSection("wizard.step.focuser", (c, ct, sv, g) => renderDeviceStep(c, ct, sv, g, FOCUSER_SPEC)),
    renderSection("wizard.step.guidecamera", (c, ct, sv, g) => renderDeviceStep(c, ct, sv, g, HW_GUIDECAMERA_SPEC)),
    renderSection("wizard.step.guiding", renderGuidingStep),
    renderSection("wizard.step.gps", (c, ct, sv, g) => renderDeviceStep(c, ct, sv, g, GPS_SPEC)),
  ]);
}

// Parkmanager judged superfluous for this flow (Gilles, 2026-12-18) - the
// full wizard still offers it, since its own mandatory role is just a
// mount and it would otherwise always tag along once one is set.
const BASIC_EXCLUDED_MODULES = ["parkmanager"];

const BASIC_STEPS = [
  { titleKey: "wizard.basic.step.opticsposition", render: renderOpticsPositionStep },
  { titleKey: "views.globalDatastoreHardwareTab", render: renderHardwareStep },
  { titleKey: "wizard.step.save", render: (c, b, sv, g) => renderSaveStep(c, b, sv, g, { exclude: BASIC_EXCLUDED_MODULES }) },
];

export function openBasicSetupWizard(client) {
  return runWizard(client, BASIC_STEPS, "wizard.basic.title");
}
