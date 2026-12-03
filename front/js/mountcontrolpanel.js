// mountcontrolpanel.js — reusable "mount controls" panel body, built on
// top of giveMeMountControls()'s own generic mirror (issue #284) rather
// than on a bespoke backend property: every property it shows is one of
// MOUNT_CONTROL_PROPERTIES (indimodule.cpp), keyed by the plain INDI
// property name alone (issue #292 - no device-name prefix, since a
// module has at most one mount anyway).
//
// Two sections: a basic one, always visible - N/S/E/W in a compass cross
// (TELESCOPE_MOTION_NS/WE combined into one widget, custom-laid-out since
// the generic renderer has no notion of "two properties, one cross"),
// Abort Motion in the cross's own center, Park/UnPark, and Track (its own
// plain-text "Tracking" label to the left of On/Off - framed:false
// elsewhere in this file drops the property's own label entirely, fine
// for a self-explanatory button row like Park/UnPark, not for a bare
// On/Off) - and an "Advanced" one, collapsed by default: Slew Rate and
// Home (both framed:true - same "needs its own label" reasoning as
// Tracking, but above rather than beside, so just the normal framed
// header instead of a custom row), Eq. Coordinates, Pier Side.
//
// Not wired into any module's own template yet except navigator.js -
// reusable (buildMountControlsPanel(client, moduleName)) for parkmanager.js
// later, same as this file's own header says.

import { el, icon } from "./dom.js";
import { renderProperty } from "./render.js";
import { t } from "./i18n.js";

// Order matches a natural reading of a mount's own status: direction/park/
// track first (what you'd act on), the rest (Slew Rate, Eq. Coordinates)
// in Advanced, kept out of the basic section to avoid showing too much by
// default. Pier Side is in Advanced too, but as its own one-line readout
// (buildPierSideRow()) instead of the generic two-row true/false list.
const BASIC_PROPS = ["TELESCOPE_PARK"];
// "TELESCOPE_PIER_SIDE" isn't in this list - buildPierSideRow() renders
// it directly instead of the generic loop. "EQUATORIAL_EOD_COORD" IS
// generic here - its own RA/DEC elements carry INDI's own sexagesimal
// format string ("%010.6m"), which render.js's own formatScalar() now
// renders correctly (own comment there) - no bespoke widget needed for
// this one. "TELESCOPE_HOME" is a switch (Find/Set/Go, ISR_ATMOST1) -
// the generic renderer's own button-group handling covers it, same as
// Park/UnPark, only the elements present depend on what the connected
// mount's driver actually supports (CanHomeFind()/Set()/Go()).
const ADVANCED_PROPS = ["TELESCOPE_SLEW_RATE", "TELESCOPE_HOME", "EQUATORIAL_EOD_COORD"];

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
function buildNsewCross(client, moduleName) {
  const wrap = el("div", { class: "mount-nsew" });
  const liveState = { MOTION_NORTH: false, MOTION_SOUTH: false, MOTION_WEST: false, MOTION_EAST: false };
  const buttons = {};

  function click(dir) {
    const d = DIRS[dir];
    const wasActive = !!liveState[d.elt];
    const payload = {};
    payload[d.elt] = !wasActive;
    payload[d.sibling] = false;
    client.setAll(moduleName, d.prop, payload);
  }

  for (const dir of ["N", "S", "W", "E"]) {
    const btn = el("button", { class: "btn toggle-btn mount-nsew-" + DIRS[dir].cls, text: dir, onclick: () => click(dir) });
    buttons[dir] = btn;
  }
  // Abort Motion, same icon/"danger" styling as every other module's own
  // abort button (e.g. guider.js's "Abort guider") - a single-element
  // switch (ABORT), just sent true directly, not through the same
  // select/deselect logic as the 4 direction buttons.
  const abortBtn = el("button", {
    class: "btn btn-danger mount-nsew-center",
    onclick: () => client.setAll(moduleName, "TELESCOPE_ABORT_MOTION", { ABORT: true }),
  }, [icon("stop", { small: true })]);
  wrap.append(buttons.N, buttons.W, abortBtn, buttons.E, buttons.S);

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
  const unsubNS = client.subscribe(client.topics.property(moduleName, "TELESCOPE_MOTION_NS"), applyNS);
  const unsubWE = client.subscribe(client.topics.property(moduleName, "TELESCOPE_MOTION_WE"), applyWE);

  wrap._dispose = () => { unsubNS(); unsubWE(); };
  return wrap;
}

// One line, the currently-true side only - the generic renderer would
// list both PIER_WEST/PIER_EAST as their own true/false row, correct but
// noisy for a value that's always exactly one or the other (IP_RO,
// ISR_ATMOST1 - the driver itself guarantees that, not re-checked here).
// Labelled with this file's own i18n strings rather than the live
// element's own INDI label text, which is never localized (always the
// driver's own English).
function buildPierSideRow(client, moduleName) {
  const valueSpan = el("span", { text: "—" });
  const row = el("div", { class: "mount-controls-track" }, [
    el("span", { class: "mount-controls-track-label", text: t("mountcontrols.pierSide") }),
    valueSpan,
  ]);
  const unsub = client.subscribe(client.topics.property(moduleName, "TELESCOPE_PIER_SIDE"), (prop) => {
    const west = prop && prop.elements.PIER_WEST && prop.elements.PIER_WEST.value;
    const east = prop && prop.elements.PIER_EAST && prop.elements.PIER_EAST.value;
    valueSpan.textContent = west ? t("mountcontrols.pierWest") : east ? t("mountcontrols.pierEast") : "—";
  });
  row._dispose = unsub;
  return row;
}

// Rebuilds the whole body whenever the configured mount device changes -
// rare mid-session, but still needed to show/hide the "not available"
// placeholder when no mount is configured at all (the properties
// themselves are keyed the same regardless of which device backs them).
export function buildMountControlsPanel(client, moduleName) {
  const wrap = el("div", { class: "mount-controls-panel" });
  let innerDispose = null;
  // Own sentinel object, not undefined/null: "devices"'s mount element
  // can itself legitimately be undefined (no mount configured, or this
  // module never registered a "mount" slot at all) - using undefined as
  // "not initialized yet" too meant that exact first real update was
  // silently mistaken for "nothing changed" and never rendered anything.
  const UNINITIALIZED = {};
  let currentMountDevice = UNINITIALIZED;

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
    basic.appendChild(track(buildNsewCross(client, moduleName)));
    for (const name of BASIC_PROPS) {
      basic.appendChild(track(renderProperty(client, moduleName, name, { framed: false })));
    }
    basic.appendChild(el("div", { class: "mount-controls-track" }, [
      el("span", { class: "mount-controls-track-label", text: t("mountcontrols.tracking") }),
      track(renderProperty(client, moduleName, "TELESCOPE_TRACK_STATE", { framed: false })),
    ]));
    wrap.appendChild(basic);

    const advanced = el("details", { class: "prop-group" }, [el("summary", { text: t("mountcontrols.advanced") })]);
    for (const name of ADVANCED_PROPS) {
      // Slew Rate and Home both need their own label (a bare button row
      // otherwise says nothing about what it's a row OF) - framed:true
      // (render.js's own default) shows the property's real label as a
      // header. Eq. Coordinates already has a clear per-element label of
      // its own (RA/DEC, not a button row), so framed:false stays fine
      // there.
      const framed = name === "TELESCOPE_SLEW_RATE" || name === "TELESCOPE_HOME";
      advanced.appendChild(track(renderProperty(client, moduleName, name, { framed })));
    }
    advanced.appendChild(track(buildPierSideRow(client, moduleName)));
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
