// Unit tests for front/js/equipmentmodel.js.
// Run: node --test front/tests/

import { test } from "node:test";
import assert from "node:assert/strict";
import { EQUIPMENT_ROLES, EQUIPMENT_ROLE_VALUES, roleStatus, rigView, rigViews, rigDrivers, hardwareStatusView } from "../js/equipmentmodel.js";

// One row per device now (issue #368 follow-up): "Rig A" has a camera and
// a mount that also doubles as guidest4 (same device, two roles).
const ENTRIES = [
  { device: "CCD Simulator", role: "camera" },
  { device: "Telescope Simulator", role: "mount" },
  { device: "Telescope Simulator", role: "guidest4" },
];
const ROWS = ENTRIES.map((e) => ({ name: "Rig A", ...e }));
const dev = (name, binary, connection) => ({ name, label: name, binary, connection });

test("EQUIPMENT_ROLES lists the device roles of the equipments grid", () => {
  assert.deepEqual(EQUIPMENT_ROLES.map((r) => r.role),
    ["camera", "mount", "focuser", "filter", "guidecamera", "guidest4", "gps", "dome", "weather"]);
});

test("EQUIPMENT_ROLE_VALUES follows EQUIPMENT_ROLES", () => {
  assert.deepEqual(EQUIPMENT_ROLE_VALUES, EQUIPMENT_ROLES.map((r) => r.role));
});

test("roleStatus covers live devices, waiting, no driver and absent", () => {
  assert.deepEqual(roleStatus(dev("x", "b", "connected"), false, false), { state: "connected", level: "ok" });
  assert.deepEqual(roleStatus(dev("x", "b", "connecting"), true, false), { state: "connecting", level: "busy" });
  assert.deepEqual(roleStatus(dev("x", "b", "error"), true, false), { state: "error", level: "error" });
  assert.deepEqual(roleStatus(dev("x", "b", "disconnected"), true, false), { state: "disconnected", level: "warn" });
  assert.deepEqual(roleStatus(dev("x", "b", "disconnected"), false, false), { state: "disconnected", level: "idle" });
  assert.deepEqual(roleStatus({ name: "x" }, false, false), { state: "unknown", level: "idle" });
  assert.deepEqual(roleStatus(undefined, true, true), { state: "nodriver", level: "error" });
  assert.deepEqual(roleStatus(undefined, true, false), { state: "waiting", level: "busy" });
  assert.deepEqual(roleStatus(undefined, false, false), { state: "absent", level: "idle" });
});

test("rigView: stopped rig with nothing on the bus", () => {
  const v = rigView("Rig A", ENTRIES, [], [], { name: "" });
  assert.equal(v.state, "stopped");
  assert.equal(v.active, false);
  assert.equal(v.total, 2); // the mount used twice counts once
  assert.equal(v.roles.length, 3);
  assert.deepEqual(v.roles.map((r) => r.state), ["absent", "absent", "absent"]);
  assert.equal("optic" in v, false); // a rig holds no optic (issue #365)
});

test("rigView: started rig goes starting -> ready", () => {
  const ae = { name: "Rig A", drivers: ["indi_simulator_ccd", "indi_simulator_telescope"], unresolved: [] };
  let v = rigView("Rig A", ENTRIES, [dev("CCD Simulator", "indi_simulator_ccd", "connecting")], [], ae);
  assert.equal(v.state, "starting");
  assert.equal(v.level, "busy");
  assert.equal(v.roles.find((r) => r.role === "mount").state, "waiting");
  v = rigView("Rig A", ENTRIES, [
    dev("CCD Simulator", "indi_simulator_ccd", "connected"),
    dev("Telescope Simulator", "indi_simulator_telescope", "connected"),
  ], [], ae);
  assert.equal(v.state, "ready");
  assert.equal(v.connected, 2);
  assert.equal(v.roles[0].binary, "indi_simulator_ccd");
});

test("rigView: problem on unresolved device, failed driver or device error", () => {
  const ae = { name: "Rig A", drivers: ["indi_simulator_ccd"], unresolved: ["Telescope Simulator"] };
  let v = rigView("Rig A", ENTRIES, [], [], ae);
  assert.equal(v.state, "problem");
  assert.deepEqual(v.unresolved, ["Telescope Simulator"]);
  assert.equal(v.roles.find((r) => r.role === "mount").state, "nodriver");

  v = rigView("Rig A", ENTRIES, [], [{ binary: "indi_simulator_ccd", state: "exited" }], { name: "Rig A", drivers: ["indi_simulator_ccd"] });
  assert.equal(v.state, "problem");
  assert.deepEqual(v.failedDrivers, ["indi_simulator_ccd"]);

  v = rigView("Rig A", ENTRIES, [dev("CCD Simulator", "indi_simulator_ccd", "error")], [], { name: "Rig A", drivers: [] });
  assert.equal(v.state, "problem");
});

test("rigView: partial when not started but some devices are connected", () => {
  const v = rigView("Rig A", ENTRIES, [dev("CCD Simulator", "indi_simulator_ccd", "connected")], [], { name: "Other" });
  assert.equal(v.state, "partial");
  assert.equal(v.active, false);
  assert.deepEqual(v.failedDrivers, []);
});

test("rigView: empty entries and missing inputs", () => {
  assert.equal(rigView("E", [], undefined, undefined, undefined).state, "empty");
  assert.equal(rigView(null, null).name, "");
});

test("rigViews groups rows by name, skipping rows without one", () => {
  assert.deepEqual(rigViews([...ROWS, { name: "" }, null]).map((v) => v.name), ["Rig A"]);
});

test("rigViews keeps two rows of the same role as two entries", () => {
  const rows = [{ name: "Rig B", device: "CCD Simulator #1", role: "camera" }, { name: "Rig B", device: "ASI224MC", role: "camera" }];
  const [v] = rigViews(rows);
  assert.equal(v.roles.length, 2);
  assert.equal(v.total, 2);
});

test("rigView: a start-time entry not on the bus counts as waiting", () => {
  const ae = { name: "Rig A", drivers: ["indi_simulator_ccd"], unresolved: [] };
  const v = rigView("Rig A", ENTRIES, [{ ...dev("CCD Simulator", "indi_simulator_ccd", "unknown"), onBus: false }], [], ae);
  assert.equal(v.roles[0].state, "waiting");
});

test("rigView: driverExec fallback and a disconnected device on a started rig", () => {
  const ae = { name: "Rig A", drivers: [], unresolved: [] };
  const v = rigView("Rig A", ENTRIES, [{ name: "CCD Simulator", binary: "", driverExec: "indi_simulator_ccd", connection: "disconnected" }], [], ae);
  const cam = v.roles.find((r) => r.role === "camera");
  assert.equal(cam.binary, "indi_simulator_ccd");
  assert.equal(cam.level, "warn");
  assert.equal(v.state, "starting");
});

test("rigView: a device used by two roles counts once", () => {
  const ae = { name: "Rig A", drivers: [], unresolved: [] };
  const v = rigView("Rig A", ENTRIES, [dev("CCD Simulator", "a", "connected"), dev("Telescope Simulator", "b", "connected")], [], ae);
  assert.equal(v.roles.length, 3);
  assert.equal(v.total, 2);
  assert.equal(v.state, "ready");
});

test("rigView: role \"driver\" rows become drivers, not roles", () => {
  const entries = [...ENTRIES, { device: "indi_eqmod_telescope", role: "driver" }];
  const v = rigView("Rig A", entries, [], [], { name: "" });
  assert.equal(v.roles.length, 3);
  assert.deepEqual(v.drivers, ["indi_eqmod_telescope"]);
});

test("rigDrivers lists the picked binaries of filled roles once", () => {
  const picks = {
    camera: { binaries: ["indi_asi_ccd"] },
    guidecamera: { binaries: ["indi_asi_ccd"] },
    mount: { binaries: ["indi_lx200am5"] },
    filter: { binaries: ["indi_asi_wheel"] },
    accessories: { binaries: ["indi_wanderer_cover"] },
  };
  const equip = { camera: "ZWO CCD ASI294MC Pro", guidecamera: "ZWO CCD ASI120MM Mini", mount: "ZWO AM5", filter: "" };
  assert.deepEqual(rigDrivers(picks, equip), ["indi_asi_ccd", "indi_lx200am5", "indi_wanderer_cover"]);
  assert.deepEqual(rigDrivers({}, equip), []);
  assert.deepEqual(rigDrivers(null, null), []);
});

test("rigDrivers adds the driver of live devices named without a pick", () => {
  const active = [
    { name: "ZWO CCD ASI2600MC Pro", binary: "indi_asi_ccd", onBus: true },
    { name: "QHY CCD QHY268M", binary: "indi_qhy_ccd", onBus: true },
  ];
  // Auto-picked after Detect, nothing picked in the list.
  assert.deepEqual(rigDrivers({}, { camera: "ZWO CCD ASI2600MC Pro" }, active), ["indi_asi_ccd"]);
  // Picked ZWO, then the name was changed by hand to a QHY camera.
  assert.deepEqual(rigDrivers({ camera: { binaries: ["indi_asi_ccd"] } }, { camera: "QHY CCD QHY268M" }, active), ["indi_qhy_ccd"]);
  // Device not on the bus: the pick stays.
  assert.deepEqual(rigDrivers({ camera: { binaries: ["indi_asi_ccd"] } }, { camera: "ZWO CCD ASI294MC" }, active), ["indi_asi_ccd"]);
});

test("hardwareStatusView: server down overrides everything else", () => {
  const v = hardwareStatusView("D", ROWS, [], [], { name: "Rig A" });
  assert.deepEqual(v, { level: "error", state: "serverdown", equipmentName: "Rig A", connected: 0, total: 0, rig: null });
});

test("hardwareStatusView: nothing started yet", () => {
  assert.deepEqual(hardwareStatusView("U", ROWS, [], [], { name: "" }),
    { level: "idle", state: "noequipment", equipmentName: null, connected: 0, total: 0, rig: null });
  assert.deepEqual(hardwareStatusView("U", ROWS, [], [], null),
    { level: "idle", state: "noequipment", equipmentName: null, connected: 0, total: 0, rig: null });
});

test("hardwareStatusView: started equipment delegates to its own rigView", () => {
  const active = [dev("Telescope Simulator", "indi_simulator_telescope", "connected"), dev("CCD Simulator", "indi_simulator_ccd", "connecting")];
  const ae = { name: "Rig A", drivers: [], unresolved: [] };
  const v = hardwareStatusView("U", ROWS, active, [], ae);
  assert.equal(v.state, "starting");
  assert.equal(v.level, "busy");
  assert.equal(v.equipmentName, "Rig A");
  assert.equal(v.connected, 1);
  assert.equal(v.total, 2);
  assert.ok(v.rig);
});
