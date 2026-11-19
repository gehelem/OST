// mountcontrolpanel.js — reusable "mount controls" panel body, built on
// top of giveMeMountControls()'s own generic mirror (issue #284) rather
// than on a bespoke backend property: every property it shows is one of
// MOUNT_CONTROL_PROPERTIES (indimodule.cpp), keyed <mount device
// name><INDI property name>, same convention as every other mirrored
// property (navigator.js's own mount-position marker, parkmanager.js's
// own tracking panel).
//
// Two sections: a basic one, always visible - N/S/E/W in a compass cross
// (TELESCOPE_MOTION_NS/WE combined into one widget, custom-laid-out since
// the generic renderer has no notion of "two properties, one cross"),
// Abort Motion in the cross's own center, Park/UnPark, and Track (its own
// plain-text "Tracking" label to the left of On/Off - framed:false
// elsewhere in this file drops the property's own label entirely, fine
// for a self-explanatory button row like Park/UnPark, not for a bare
// On/Off) - and an "Advanced" one, collapsed by default: Slew Rate
// (framed:true - same "needs its own label" reasoning as Tracking, but
// above rather than beside, so just the normal framed header instead of a
// custom row), Eq. Coordinates, Pier Side. Home (Find/Set/Go) isn't shown
// at all.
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
// "TELESCOPE_HOME" (Find/Set/Go) deliberately omitted - see this file's
// own header comment. "TELESCOPE_PIER_SIDE"/"EQUATORIAL_EOD_COORD" aren't
// in this list either - buildPierSideRow()/buildEqCoordRows() render them
// directly instead of the generic loop.
const ADVANCED_PROPS = ["TELESCOPE_SLEW_RATE"];

// RA (hours, 0-24) / Dec (degrees, signed) -> sexagesimal, carrying a
// rounded-up 60 into the next unit instead of ever printing it.
function toSexagesimal(value) {
  let whole = Math.floor(value);
  let frac = value - whole;
  let mm = Math.floor(frac * 60);
  let ss = Math.round((frac * 60 - mm) * 60);
  if (ss >= 60) { ss = 0; mm += 1; }
  if (mm >= 60) { mm = 0; whole += 1; }
  return `${String(whole).padStart(2, "0")}:${String(mm).padStart(2, "0")}:${String(ss).padStart(2, "0")}`;
}
function fmtHMS(hours) { return toSexagesimal(((hours % 24) + 24) % 24); }
function fmtDMS(deg) { return (deg < 0 ? "-" : "+") + toSexagesimal(Math.abs(deg)); }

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
  // Abort Motion, same icon/"danger" styling as every other module's own
  // abort button (e.g. guider.js's "Abort guider") - a single-element
  // switch (ABORT), just sent true directly, not through the same
  // select/deselect logic as the 4 direction buttons.
  const abortBtn = el("button", {
    class: "btn btn-danger mount-nsew-center",
    onclick: () => client.setAll(moduleName, mountDevice + "TELESCOPE_ABORT_MOTION", { ABORT: true }),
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
  const unsubNS = client.subscribe(client.topics.property(moduleName, mountDevice + "TELESCOPE_MOTION_NS"), applyNS);
  const unsubWE = client.subscribe(client.topics.property(moduleName, mountDevice + "TELESCOPE_MOTION_WE"), applyWE);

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
function buildPierSideRow(client, moduleName, mountDevice) {
  const valueSpan = el("span", { text: "—" });
  const row = el("div", { class: "mount-controls-track" }, [
    el("span", { class: "mount-controls-track-label", text: t("mountcontrols.pierSide") }),
    valueSpan,
  ]);
  const unsub = client.subscribe(client.topics.property(moduleName, mountDevice + "TELESCOPE_PIER_SIDE"), (prop) => {
    const west = prop && prop.elements.PIER_WEST && prop.elements.PIER_WEST.value;
    const east = prop && prop.elements.PIER_EAST && prop.elements.PIER_EAST.value;
    valueSpan.textContent = west ? t("mountcontrols.pierWest") : east ? t("mountcontrols.pierEast") : "—";
  });
  row._dispose = unsub;
  return row;
}

// RA/DEC, sexagesimal (fmtHMS()/fmtDMS() above) instead of the generic
// renderer's own plain decimal values - EQUATORIAL_EOD_COORD's own
// element labels ("RA (hh:mm:ss)"/"DEC (dd:mm:ss)") already promise this
// format, the raw decimal value just didn't match it.
function buildEqCoordRows(client, moduleName, mountDevice) {
  const raValue = el("span", { class: "mono", text: "—" });
  const decValue = el("span", { class: "mono", text: "—" });
  const wrap = el("div", {}, [
    el("div", { class: "mount-controls-track" }, [
      el("span", { class: "mount-controls-track-label", text: t("mountcontrols.ra") }),
      raValue,
    ]),
    el("div", { class: "mount-controls-track" }, [
      el("span", { class: "mount-controls-track-label", text: t("mountcontrols.dec") }),
      decValue,
    ]),
  ]);
  const unsub = client.subscribe(client.topics.property(moduleName, mountDevice + "EQUATORIAL_EOD_COORD"), (prop) => {
    const ra = prop && prop.elements.RA;
    const dec = prop && prop.elements.DEC;
    raValue.textContent = ra ? fmtHMS(ra.value) : "—";
    decValue.textContent = dec ? fmtDMS(dec.value) : "—";
  });
  wrap._dispose = unsub;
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
    basic.appendChild(el("div", { class: "mount-controls-track" }, [
      el("span", { class: "mount-controls-track-label", text: t("mountcontrols.tracking") }),
      track(renderProperty(client, moduleName, mountDevice + "TELESCOPE_TRACK_STATE", { framed: false })),
    ]));
    wrap.appendChild(basic);

    const advanced = el("details", { class: "prop-group" }, [el("summary", { text: t("mountcontrols.advanced") })]);
    for (const name of ADVANCED_PROPS) {
      // Slew Rate needs its own label (a bare button row otherwise says
      // nothing about what it's a row OF) - framed:true (render.js's own
      // default) shows the property's real label as a header.
      advanced.appendChild(track(renderProperty(client, moduleName, mountDevice + name, { framed: true })));
    }
    advanced.appendChild(track(buildEqCoordRows(client, moduleName, mountDevice)));
    advanced.appendChild(track(buildPierSideRow(client, moduleName, mountDevice)));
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
