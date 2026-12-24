// equipmentmodel.js - pure helpers for the equipment rig panel
// (equipmentrigs.js) and the setup wizard. No DOM; only imports the pure
// indimodel.js. Unit-tested in front/tests/equipmentmodel.test.mjs.
//
// An equipment rig is a group of rows of the GlobalDatastore "equipments"
// grid sharing the same name - one row per device, each with its own
// role (issue #368 follow-up: a fixed one-column-per-role row could not
// describe two cameras sharing one mount/guide camera on the same rig).
// "driver" is a pseudo-role: its own device value is a raw INDI driver
// binary name rather than a live device name, replacing the old
// free-text "drivers" column. A rig holds no optic (see
// CONFIGURATIONSETUPS). The server starts and stops a rig with YE/YF and
// publishes the started one in controllerdata.activeequipment.

import { CONNECTION_STATES, deviceLevel, liveDevicesByName, deviceBinary } from "./indimodel.js";

// Device roles an equipments row's "role" column can hold, in display
// order. `key` is the i18n suffix (equipment.role.<key>). `family` is the
// INDI device family (indimodel.js's FAMILIES) searched when assigning
// this role - the setup wizard and equipmentrigs.js's own inline role
// editor both reuse it the same way. "driver" has no family: it is never
// offered through the device picker.
export const EQUIPMENT_ROLES = [
  { role: "camera", key: "camera", family: "CCDs" },
  { role: "mount", key: "mount", family: "Telescopes" },
  { role: "focuser", key: "focuser", family: "Focusers" },
  { role: "filter", key: "filter", family: "Filter Wheels" },
  { role: "guidecamera", key: "guidecamera", family: "CCDs" },
  { role: "guidest4", key: "guidest4", family: "Auxiliary" },
  { role: "gps", key: "gps", family: "Auxiliary" },
  { role: "dome", key: "dome", family: "Domes" },
  { role: "weather", key: "weather", family: "Weather" },
];

// Device role values only (excludes the "driver" pseudo-role: never a
// device picker role).
export const EQUIPMENT_ROLE_VALUES = EQUIPMENT_ROLES.map((r) => r.role);

// Driver states (indidriverstatus) that mean a started driver failed.
const FAILED_DRIVER_STATES = new Set(["exited", "duplicate", "nodevice"]);

/**
 * Status of one role device.
 *   device        live entry from indiactivedrivers, or undefined
 *   active        the rig is the started one
 *   unresolved    the server found no driver for this device name
 * Returns { state, level }, state one of:
 *   connected | connecting | disconnected | error | unknown (device on the bus)
 *   waiting  (rig started, device not on the bus yet)
 *   nodriver (rig started, no driver found for the name)
 *   absent   (rig not started, device not on the bus)
 */
export function roleStatus(device, active, unresolved) {
  if (device) {
    const state = CONNECTION_STATES.includes(device.connection) ? device.connection : "unknown";
    const level = deviceLevel(state);
    // Not connected while the rig is started: worth a look.
    return { state, level: level === "idle" && active ? "warn" : level };
  }
  if (active && unresolved) return { state: "nodriver", level: "error" };
  if (active) return { state: "waiting", level: "busy" };
  return { state: "absent", level: "idle" };
}

/**
 * View of one rig.
 *   name            the rig's name
 *   entries         this rig's own equipments rows ({ device, role }[])
 *   activeDevices   controllerdata.indiactivedrivers
 *   driverStatus    controllerdata.indidriverstatus
 *   activeEquipment controllerdata.activeequipment ({ name, drivers, devices, unresolved })
 * Returns { name, active, state, level, roles, drivers, connected, total, failedDrivers, unresolved }.
 * `roles` holds one entry per device row (role "driver" excluded - see
 * `drivers` instead); two rows can share the same role. Rig state, first
 * rule that matches:
 *   empty    no device row
 *   ready    every device connected
 *   problem  rig started and a device has no driver, a device is in error,
 *            or one of its drivers failed
 *   starting rig started, devices still coming up
 *   partial  rig not started, some devices connected (started another way)
 *   stopped  rig not started, no device connected
 */
export function rigView(name, entries, activeDevices, driverStatus, activeEquipment) {
  name = name || "";
  const ae = activeEquipment || {};
  const active = !!name && ae.name === name;
  const unresolvedSet = new Set(active ? ae.unresolved || [] : []);
  const byName = liveDevicesByName(activeDevices);

  const roles = [];
  const drivers = [];
  for (const entry of entries || []) {
    if (!entry) continue;
    const deviceName = String(entry.device || "").trim();
    if (!deviceName) continue;
    if (entry.role === "driver") { drivers.push(deviceName); continue; }
    const dev = byName.get(deviceName);
    const st = roleStatus(dev, active, unresolvedSet.has(deviceName));
    roles.push({ role: entry.role, device: deviceName, binary: deviceBinary(dev), ...st });
  }

  // A device name used by two roles (e.g. a mount that also guides) counts once.
  const unique = new Map();
  for (const r of roles) if (!unique.has(r.device)) unique.set(r.device, r);
  const total = unique.size;
  const connected = [...unique.values()].filter((r) => r.state === "connected").length;

  const failedDrivers = [];
  if (active) {
    const states = new Map((driverStatus || []).map((d) => [d.binary, d.state]));
    for (const b of ae.drivers || []) if (FAILED_DRIVER_STATES.has(states.get(b))) failedDrivers.push(b);
  }

  let state;
  if (!total) state = "empty";
  else if (connected === total) state = "ready";
  else if (active && (unresolvedSet.size || failedDrivers.length || roles.some((r) => r.state === "error"))) state = "problem";
  else if (active) state = "starting";
  else if (connected) state = "partial";
  else state = "stopped";
  const level = { empty: "idle", ready: "ok", problem: "error", starting: "busy", partial: "warn", stopped: "idle" }[state];

  return {
    name, active, state, level, roles, drivers, connected, total, failedDrivers,
    unresolved: [...unresolvedSet],
  };
}

/** One view per distinct rig name, in first-seen order; rows without a name skipped. */
export function rigViews(rows, activeDevices, driverStatus, activeEquipment) {
  const order = [];
  const byName = new Map();
  for (const r of rows || []) {
    if (!r || !r.name) continue;
    if (!byName.has(r.name)) { byName.set(r.name, []); order.push(r.name); }
    byName.get(r.name).push(r);
  }
  return order.map((name) => rigView(name, byName.get(name), activeDevices, driverStatus, activeEquipment));
}

/**
 * One compact "is my hardware up?" summary, shared by every screen that
 * needs it (the setup wizard, the equipment rig panel's own header, and
 * whatever the configuration editor ends up being) instead of each one
 * re-deriving it. Built on the same inputs as rigView(), plus the server's
 * own indiserver state.
 * Returns { level, state, equipmentName, connected, total, rig }:
 *   state  "serverdown" (indiserver managed and down - nothing can be live
 *          regardless of what is started) | "noequipment" (nothing started,
 *          the ordinary case before a first setup) | else the started
 *          equipment's own rigView() state ("ready"/"problem"/"starting"/
 *          "partial" - "empty"/"stopped" can't happen here, the entries
 *          backing activeEquipment are by definition the started rig's)
 *   rig    the full rigView() of the started equipment, or null
 */
export function hardwareStatusView(indiserver, rows, activeDevices, driverStatus, activeEquipment) {
  const ae = activeEquipment || {};
  const activeEntries = ae.name ? (rows || []).filter((r) => r && r.name === ae.name) : [];

  if (indiserver === "D") {
    return { level: "error", state: "serverdown", equipmentName: activeEntries.length ? ae.name : null, connected: 0, total: 0, rig: null };
  }
  if (!activeEntries.length) {
    return { level: "idle", state: "noequipment", equipmentName: null, connected: 0, total: 0, rig: null };
  }
  const rig = rigView(ae.name, activeEntries, activeDevices, driverStatus, activeEquipment);
  return { level: rig.level, state: rig.state, equipmentName: ae.name, connected: rig.connected, total: rig.total, rig };
}


/**
 * Driver binaries a rig built by the setup wizard needs for its "driver"
 * rows (finalizeEquipRow() in wizard.js turns these into their own
 * role: "driver" entries, one row each - issue #368 follow-up replacing
 * the old single space-separated "drivers" column). The server starts
 * these first on YE (Controller::equipmentDrivers()), so a device whose
 * live name differs from its catalog label still gets its driver while
 * it is not on the bus.
 * For each role with a device name:
 *   - the driver of that live device, when it is on the bus (the name may
 *     come from auto-pick or typing, with no device picked);
 *   - the binaries picked for the role, unless the live device runs on
 *     another driver (the name was changed by hand after the pick).
 * Extra pick keys (not role values, e.g. accessories) are always added.
 *   picks          role -> { binaries: [] } (setup wizard picks)
 *   equip          the draft equipment being built (role -> device name)
 *   activeDevices  controllerdata.indiactivedrivers (optional)
 * Returns the binaries, deduplicated, in role order.
 */
export function rigDrivers(picks, equip, activeDevices = []) {
  const out = [];
  const add = (list) => { for (const b of list || []) if (b && !out.includes(b)) out.push(b); };
  const live = liveDevicesByName(activeDevices);
  for (const role of EQUIPMENT_ROLE_VALUES) {
    if (!equip || !equip[role]) continue;
    const picked = (picks && picks[role] && picks[role].binaries) || [];
    const device = live.get(equip[role]);
    const binary = device ? deviceBinary(device) : "";
    if (!binary || picked.includes(binary)) add(picked);
    add([binary]);
  }
  for (const [key, p] of Object.entries(picks || {})) if (!EQUIPMENT_ROLE_VALUES.includes(key)) add(p && p.binaries);
  return out;
}
