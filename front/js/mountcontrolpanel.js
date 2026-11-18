// mountcontrolpanel.js — reusable "mount controls" panel body, built on
// top of giveMeMountControls()'s own generic mirror (issue #284) rather
// than on a bespoke backend property: every property it shows is one of
// MOUNT_CONTROL_PROPERTIES (indimodule.cpp), keyed <mount device
// name><INDI property name>, same convention as every other mirrored
// property (navigator.js's own mount-position marker, parkmanager.js's
// own tracking panel).
//
// Two sections (Gilles, 2026-11-19): a basic one, always visible - N/S/E/W
// in a compass cross (TELESCOPE_MOTION_NS/WE combined into one widget,
// custom-laid-out since the generic renderer has no notion of "two
// properties, one cross"), Park/UnPark and Track - and an "Advanced"
// one, collapsed by default, with everything else (Home, Slew Rate,
// Abort Motion, Eq. Coordinates, Pier Side), each via the generic
// renderProperty() unchanged.
//
// Not wired into any module's own template yet except navigator.js -
// reusable (buildMountControlsPanel(client, moduleName)) for parkmanager.js
// later, same as this file's own header says.

import { el, icon } from "./dom.js";
import { renderProperty } from "./render.js";
import { t } from "./i18n.js";

// Order matches a natural reading of a mount's own status: direction/park/
// track first (what you'd act on), then Home/Slew Rate/Abort (secondary
// actions), then Eq. Coordinates/Pier Side (pure readouts) last.
const BASIC_PROPS = ["TELESCOPE_PARK", "TELESCOPE_TRACK_STATE"];
const ADVANCED_PROPS = ["TELESCOPE_HOME", "TELESCOPE_SLEW_RATE", "TELESCOPE_ABORT_MOTION", "EQUATORIAL_EOD_COORD", "TELESCOPE_PIER_SIDE"];

const DIRS = {
  N: { elt: "MOTION_NORTH", sibling: "MOTION_SOUTH", prop: "TELESCOPE_MOTION_NS", cls: "n" },
  S: { elt: "MOTION_SOUTH", sibling: "MOTION_NORTH", prop: "TELESCOPE_MOTION_NS", cls: "s" },
  W: { elt: "MOTION_WEST", sibling: "MOTION_EAST", prop: "TELESCOPE_MOTION_WE", cls: "w" },
  E: { elt: "MOTION_EAST", sibling: "MOTION_WEST", prop: "TELESCOPE_MOTION_WE", cls: "e" },
};

// Click semantics match render.js's own sendGroupChoice() exactly (rule 1/
// AtMostOne - re-clicking the already-active direction deselects it) -
// duplicated rather than imported since sendGroupChoice is a closure
// private to renderPropertyBody(), and the cross's own 4-button/2-property
// layout isn't something that function's generic bool-group rendering can
// produce anyway (that's the whole reason this cross is hand-built).
function buildNsewCross(client, moduleName, mountDevice) {
  const wrap = el("div", { class: "mount-nsew" });
  const liveState = { MOTION_NORTH: false, MOTION_SOUTH: false, MOTION_WEST: false, MOTION_EAST: false };
  const buttons = {};

  function click(dir) {
    const d = DIRS[dir];
    const wasActive = !!liveState[d.elt];
    const payload = {};
    payload[d.elt] = !wasActive;
    payload[d.sibling] = false;
    client.setAll(moduleName, mountDevice + d.prop, payload);
  }

  for (const dir of ["N", "S", "W", "E"]) {
    const btn = el("button", { class: "btn toggle-btn mount-nsew-" + DIRS[dir].cls, text: dir, onclick: () => click(dir) });
    buttons[dir] = btn;
  }
  wrap.append(
    buttons.N,
    buttons.W,
    el("div", { class: "mount-nsew-center" }, [icon("gamepad")]),
    buttons.E,
    buttons.S,
  );

  function applyNS(prop) {
    liveState.MOTION_NORTH = !!(prop && prop.elements.MOTION_NORTH && prop.elements.MOTION_NORTH.value);
    liveState.MOTION_SOUTH = !!(prop && prop.elements.MOTION_SOUTH && prop.elements.MOTION_SOUTH.value);
    buttons.N.classList.toggle("active", liveState.MOTION_NORTH);
    buttons.S.classList.toggle("active", liveState.MOTION_SOUTH);
  }
  function applyWE(prop) {
    liveState.MOTION_WEST = !!(prop && prop.elements.MOTION_WEST && prop.elements.MOTION_WEST.value);
    liveState.MOTION_EAST = !!(prop && prop.elements.MOTION_EAST && prop.elements.MOTION_EAST.value);
    buttons.W.classList.toggle("active", liveState.MOTION_WEST);
    buttons.E.classList.toggle("active", liveState.MOTION_EAST);
  }
  const unsubNS = client.subscribe(client.topics.property(moduleName, mountDevice + "TELESCOPE_MOTION_NS"), applyNS);
  const unsubWE = client.subscribe(client.topics.property(moduleName, mountDevice + "TELESCOPE_MOTION_WE"), applyWE);

  wrap._dispose = () => { unsubNS(); unsubWE(); };
  return wrap;
}

// Rebuilds the whole body whenever the configured mount device changes -
// rare mid-session, but correct regardless (same reasoning as
// navigator.js's own sky-dome marker and parkmanager.js's own tracking
// panel, both keyed the same device-name-prefixed way).
export function buildMountControlsPanel(client, moduleName) {
  const wrap = el("div", { class: "mount-controls-panel" });
  let innerDispose = null;
  let currentMountDevice = undefined; // unset, not null - a real first build always runs once

  function buildInner(mountDevice) {
    if (mountDevice === currentMountDevice) return; // "devices" re-emits on any of its elements changing, not just mount
    currentMountDevice = mountDevice;
    if (innerDispose) { innerDispose(); innerDispose = null; }
    wrap.innerHTML = "";
    if (!mountDevice) {
      wrap.appendChild(el("div", { class: "muted small", text: t("common.notAvailable") }));
      return;
    }

    const disposers = [];
    function track(node) { if (node && node._dispose) disposers.push(node._dispose); return node; }

    const basic = el("div", { class: "mount-controls-basic" });
    basic.appendChild(track(buildNsewCross(client, moduleName, mountDevice)));
    for (const name of BASIC_PROPS) {
      basic.appendChild(track(renderProperty(client, moduleName, mountDevice + name, { framed: false })));
    }
    wrap.appendChild(basic);

    const advanced = el("details", { class: "prop-group" }, [el("summary", { text: t("mountcontrols.advanced") })]);
    for (const name of ADVANCED_PROPS) {
      advanced.appendChild(track(renderProperty(client, moduleName, mountDevice + name, { framed: false })));
    }
    wrap.appendChild(advanced);

    innerDispose = () => { while (disposers.length) disposers.pop()(); };
  }

  const unsubDevices = client.subscribe(client.topics.property(moduleName, "devices"), (prop) => {
    buildInner(prop && prop.elements.mount && prop.elements.mount.value);
  });

  wrap._dispose = () => {
    unsubDevices();
    if (innerDispose) innerDispose();
  };
  return wrap;
}
