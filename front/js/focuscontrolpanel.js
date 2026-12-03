// focuscontrolpanel.js — reusable "focuser controls" panel body, built on
// top of giveMeAFocuser()'s own generic mirror (FOCUSER_CONTROL_PROPERTIES,
// indimodule.cpp) the same way mountcontrolpanel.js is built on
// giveMeMountControls()'s own mirror. Every property it shows is keyed by
// the plain INDI property name alone (issue #292 - no device-name
// prefix).
//
// INDI's own focuser model has no direct "move in this direction by this
// much" property - FOCUS_MOTION (a direction switch, inward/outward) just
// arms the direction REL_FOCUS_POSITION's own next value moves in, so two
// successive updates are needed to actually move anything, same two-step
// native-INDI sequence Inspector::moveFocuser() already uses backend-side.
// buildFocusStepControl() below hides that behind two plain +/- buttons:
// each sets FOCUS_MOTION then immediately resends whatever step size the
// control's own local field currently holds, so changing that once
// applies to both directions without retyping it.
//
// The step size itself is NOT a live INDI value - editing REL_FOCUS_
// POSITION directly would immediately move the focuser (it's a command,
// not a setting), so it's unsuited to being the step field's own live
// source. The field is instead a plain local input, read/written only
// through localStorage (focusStepStorageKey() below, scoped per backend+
// module instance like panels.js's own layout state) - the real INDI
// property is only ever touched when +/- is actually clicked.
//
// Two sections, same structure as mountcontrolpanel.js: a basic one,
// always visible - the step control (+/- and the local step-size field)
// plus the absolute-position field - and an "Advanced" one, collapsed by
// default, with every other focuser-control property.
//
// Reusable (buildFocusControlsPanel(client, moduleName)) - wired into both
// inspector.js and focus.js.

import { el } from "./dom.js";
import { renderProperty } from "./render.js";
import { t } from "./i18n.js";

const DEFAULT_STEP = 1000; // matches FOCUS_RELATIVE_POSITION's own driver-suggested increment (indifocuserinterface.cpp)

function focusStepStorageKey(client, moduleName) {
  return "ostcore-ui3:focusstep:" + client.backendId + "::" + moduleName;
}
function loadFocusStep(client, moduleName) {
  try {
    const v = parseFloat(localStorage.getItem(focusStepStorageKey(client, moduleName)));
    return isFinite(v) ? v : DEFAULT_STEP;
  } catch (e) { return DEFAULT_STEP; }
}
function saveFocusStep(client, moduleName, value) {
  try { localStorage.setItem(focusStepStorageKey(client, moduleName), String(value)); } catch (e) { /* ignore */ }
}

// FOCUS_ABORT_MOTION is a bare, self-explanatory single button (its own
// element label is "Abort") - same reasoning as mountcontrolpanel.js's
// own Park/UnPark, no header needed. The rest are either a bare number
// (just "Steps") or an Enabled/Disabled pair - both need their property's
// own label as a header (framed:true) for the same reason Tracking/Slew
// Rate did there.
// "ABS_FOCUS_POSITION" isn't in this list - it's shown in the basic
// section now too, right below the step control. "REL_FOCUS_POSITION" IS
// here, read-only (its own directedit stays false, see buildFocusStepControl's
// own doc comment) - a plain display of the real INDI value, so it's
// always visible somewhere even though the step control's own field next
// to +/- is a disconnected local value.
const ADVANCED_PROPS = [
  { name: "FOCUS_ABORT_MOTION", framed: false },
  { name: "REL_FOCUS_POSITION", framed: true },
  { name: "FOCUS_MAX", framed: true },
  { name: "FOCUS_SYNC", framed: true },
  { name: "FOCUS_REVERSE_MOTION", framed: true },
  { name: "FOCUS_BACKLASH_TOGGLE", framed: true },
  { name: "FOCUS_BACKLASH_STEPS", framed: true },
  { name: "FOCUS_SPEED", framed: true },
  { name: "FOCUS_TIMER", framed: true },
];

// +/- step control - FOCUS_MOTION/REL_FOCUS_POSITION are consumed
// directly here, not listed in ADVANCED_PROPS (same reasoning as
// mountcontrolpanel.js's cross consuming TELESCOPE_MOTION_NS/WE itself).
function buildFocusStepControl(client, moduleName) {
  const wrap = el("div", { class: "focus-step" });

  const stepInput = el("input", { type: "number", class: "field-input small", value: String(loadFocusStep(client, moduleName)) });
  stepInput.addEventListener("change", () => saveFocusStep(client, moduleName, stepInput.value));

  function move(dir, multiplier) {
    // Two successive updates, same order/shape as Inspector::moveFocuser()
    // on the backend: arm the direction, then send the step field's own
    // current value (scaled by multiplier, for the x10 buttons) to
    // actually trigger the move.
    client.setAll(moduleName, "FOCUS_MOTION", {
      FOCUS_INWARD: dir === "in",
      FOCUS_OUTWARD: dir === "out",
    });
    client.setAll(moduleName, "REL_FOCUS_POSITION", {
      FOCUS_RELATIVE_POSITION: (parseFloat(stepInput.value) || 0) * multiplier,
    });
  }

  const minus10Btn = el("button", { class: "btn btn-primary focus-step-btn focus-step-btn-x10", text: "−x10", onclick: () => move("in", 10) });
  const minusBtn = el("button", { class: "btn btn-primary focus-step-btn", text: "−", onclick: () => move("in", 1) });
  const plusBtn = el("button", { class: "btn btn-primary focus-step-btn", text: "+", onclick: () => move("out", 1) });
  const plus10Btn = el("button", { class: "btn btn-primary focus-step-btn focus-step-btn-x10", text: "+x10", onclick: () => move("out", 10) });

  wrap.append(minus10Btn, minusBtn, stepInput, plusBtn, plus10Btn);
  return wrap;
}

// Rebuilds the whole body whenever the configured focuser device changes -
// needed to show/hide the "not available" placeholder (same reasoning as
// mountcontrolpanel.js's own buildMountControlsPanel()).
export function buildFocusControlsPanel(client, moduleName) {
  const wrap = el("div", { class: "focus-controls-panel" });
  let innerDispose = null;
  // Own sentinel object, not undefined/null: "devices"'s focuser element
  // can itself legitimately be undefined (no focuser configured, or this
  // module never registered a "focuser" slot at all) - using undefined
  // as "not initialized yet" too meant that exact first real update was
  // silently mistaken for "nothing changed" and never rendered anything.
  const UNINITIALIZED = {};
  let currentFocuserDevice = UNINITIALIZED;

  function buildInner(focuserDevice) {
    if (focuserDevice === currentFocuserDevice) return; // "devices" re-emits on any of its elements changing, not just focuser
    currentFocuserDevice = focuserDevice;
    if (innerDispose) { innerDispose(); innerDispose = null; }
    wrap.innerHTML = "";
    if (!focuserDevice) {
      wrap.appendChild(el("div", { class: "muted small", text: t("common.notAvailable") }));
      return;
    }

    const disposers = [];
    function track(node) { if (node && node._dispose) disposers.push(node._dispose); return node; }

    wrap.appendChild(track(buildFocusStepControl(client, moduleName)));
    // Unlike the step field above, this one IS the live INDI property,
    // directly editable (createFocusControlProperties()'s own
    // setDirectEdit(true), indimodule.cpp) - typing a value here commands
    // an absolute move directly, which is exactly what this property
    // means. framed:true - its own element label is "Steps" too (same as
    // REL_FOCUS_POSITION's); the property's own label ("Absolute
    // Position") is what tells them apart.
    wrap.appendChild(track(renderProperty(client, moduleName, "ABS_FOCUS_POSITION", { framed: true })));

    const advanced = el("details", { class: "prop-group" }, [el("summary", { text: t("focuscontrols.advanced") })]);
    for (const { name, framed } of ADVANCED_PROPS) {
      advanced.appendChild(track(renderProperty(client, moduleName, name, { framed })));
    }
    wrap.appendChild(advanced);

    innerDispose = () => { while (disposers.length) disposers.pop()(); };
  }

  const unsubDevices = client.subscribe(client.topics.property(moduleName, "devices"), (prop) => {
    buildInner(prop && prop.elements.focuser && prop.elements.focuser.value);
  });

  wrap._dispose = () => {
    unsubDevices();
    if (innerDispose) innerDispose();
  };
  return wrap;
}
