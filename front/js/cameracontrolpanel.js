// cameracontrolpanel.js — reusable "camera controls" panel body, built on
// top of giveMeCameraControls()'s own generic mirror (CAMERA_CONTROL_
// PROPERTIES, indimodule.cpp) the same way mountcontrolpanel.js/
// focuscontrolpanel.js are built on their own mirrors. Every property it
// shows is keyed by the plain INDI property name alone (issue #292 - no
// device-name prefix).
//
// No basic/advanced split (unlike those two) - CAMERA_CONTROL_PROPERTIES
// is a flat list and every one of them is already specific enough
// (Temperature, Binning, Frame...) that splitting it wouldn't clarify
// anything yet. CCD_CONTROLS/CCD_CONTROLS_MODE are the one entry whose
// actual elements vary per camera brand (gain/offset/noise-reduction
// knobs bundled by ZWO/PlayerOne/SVBony, see indimodule.cpp's own
// comment) - rendered exactly like every other property here, generically,
// whatever that connected camera's own driver happens to define.
//
// Reusable (buildCameraControlsPanel(client, moduleName)) - wired into
// inspector.js first (Gilles, 2026-11-20: "on va jouer avec celui là").

import { el } from "./dom.js";
import { renderProperty } from "./render.js";
import { t } from "./i18n.js";

// CCD_ABORT_EXPOSURE/CCD_FRAME_RESET are bare, self-explanatory single
// buttons (their own element label is "Abort"/"Reset") - same reasoning as
// focuscontrolpanel.js's own FOCUS_ABORT_MOTION, no header needed. The
// rest need their property's own label as a header to make sense of what
// they're a control row OF.
const CAMERA_PROPS = [
  { name: "CCD_TEMPERATURE", framed: true },
  { name: "CCD_TEMPERATURE_RAMP", framed: true },
  { name: "CCD_BINNING", framed: true },
  { name: "CCD_ABORT_EXPOSURE", framed: false },
  { name: "CCD_FRAME", framed: true },
  { name: "CCD_FRAME_RESET", framed: false },
  { name: "CCD_CONTROLS", framed: true },
  { name: "CCD_CONTROLS_MODE", framed: true },
];
const KNOWN_NAMES = new Set(CAMERA_PROPS.map((p) => p.name));
// createCameraControlProperties() (indimodule.cpp) sets this level1 on
// every camera control mirror.
const CAMERA_LEVEL1 = "cameracontrol";

// Rebuilds the whole body whenever the configured camera device changes -
// same reasoning as mountcontrolpanel.js's own buildMountControlsPanel().
export function buildCameraControlsPanel(client, moduleName) {
  const wrap = el("div", { class: "camera-controls-panel" });
  let innerDispose = null;
  // Own sentinel object, not undefined/null: "devices"'s camera element
  // can itself legitimately be undefined (no camera configured, or this
  // module never registered a "camera" slot at all) - using undefined
  // as "not initialized yet" too meant that exact first real update was
  // silently mistaken for "nothing changed" and never rendered anything.
  const UNINITIALIZED = {};
  let currentCameraDevice = UNINITIALIZED;

  function buildInner(cameraDevice) {
    if (cameraDevice === currentCameraDevice) return; // "devices" re-emits on any of its elements changing, not just camera
    currentCameraDevice = cameraDevice;
    if (innerDispose) { innerDispose(); innerDispose = null; }
    wrap.innerHTML = "";
    if (!cameraDevice) {
      wrap.appendChild(el("div", { class: "muted small", text: t("common.notAvailable") }));
      return;
    }

    const disposers = [];
    function track(node) { if (node && node._dispose) disposers.push(node._dispose); return node; }

    for (const { name, framed } of CAMERA_PROPS) {
      wrap.appendChild(track(renderProperty(client, moduleName, name, { framed })));
    }

    // Draw the other mirrors of this camera. The backend also mirrors
    // the gain/offset properties that have a vendor-specific name
    // (CCD_OFFSET on Touptek, CCD_GAIN/CCD_OFFSET on QHY and the CCD
    // Simulator). These names are not in CAMERA_PROPS, so find them by
    // their level1. They are created and deleted after the panel is
    // built. Subscribe to topics.module(): it fires when a property is
    // added or removed, not when a value changes.
    const extras = el("div", { class: "camera-controls-extras" });
    wrap.appendChild(extras);
    const extraDisposers = [];
    let extraNames = "";
    function disposeExtras() { while (extraDisposers.length) extraDisposers.pop()(); }
    disposers.push(disposeExtras);
    disposers.push(client.subscribe(client.topics.module(moduleName), (mod) => {
      const names = Object.entries((mod && mod.properties) || {})
        .filter(([name, prop]) => prop && prop.level1 === CAMERA_LEVEL1 && !KNOWN_NAMES.has(name))
        .map(([name]) => name)
        .sort();
      const joined = names.join("\n");
      if (joined === extraNames) return;
      extraNames = joined;
      disposeExtras();
      extras.innerHTML = "";
      for (const name of names) {
        const node = renderProperty(client, moduleName, name, { framed: true });
        if (node._dispose) extraDisposers.push(node._dispose);
        extras.appendChild(node);
      }
    }));

    innerDispose = () => { while (disposers.length) disposers.pop()(); };
  }

  const unsubDevices = client.subscribe(client.topics.property(moduleName, "devices"), (prop) => {
    buildInner(prop && prop.elements.camera && prop.elements.camera.value);
  });

  wrap._dispose = () => {
    unsubDevices();
    if (innerDispose) innerDispose();
  };
  return wrap;
}
