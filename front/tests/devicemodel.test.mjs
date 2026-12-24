// Unit tests for front/js/devicemodel.js.
// Run: node --test front/tests/

import { test } from "node:test";
import assert from "node:assert/strict";
import {
  buildDeviceCatalog, searchDevices, deviceTitle, deviceConnection, connectionChoices,
  deviceBinaries, liveModelName, deviceForBinary, familyRoles, distinctConnections, pickStatus, runningDevices,
} from "../js/devicemodel.js";

const CATALOG = [
  { label: "ZWO CCD", binary: "indi_asi_ccd", family: "CCDs", manufacturer: "ZWO", mdpd: true },
  { label: "ZWO EFW", binary: "indi_asi_wheel", family: "Filter Wheels", manufacturer: "ZWO", mdpd: true },
  { label: "ZWO AM5 USB", binary: "indi_lx200am5", family: "Telescopes", manufacturer: "ZWO" },
  { label: "ZWO AM5 WiFi", binary: "indi_lx200am5", family: "Telescopes", manufacturer: "ZWO" },
  { label: "Telescope Simulator", binary: "indi_simulator_telescope", family: "Telescopes", manufacturer: "Simulators" },
  { label: "Old Cam", binary: "indi_old_ccd", family: "CCDs", manufacturer: "Acme", installed: false },
];

const OVERLAY = {
  schemaVersion: 1,
  devices: [
    { id: "zwo-asi-camera", brand: "ZWO", model: "ASI camera (any model)", kind: "family", aliases: ["asi"], roles: ["camera", "guidecamera"],
      connections: [{ id: "usb", method: "usb_sdk", labels: ["ZWO CCD"] }] },
    { id: "zwo-am5", brand: "ZWO", model: "AM5", roles: ["mount"],
      connections: [
        { id: "usb", method: "usb_serial", labels: ["ZWO AM5 USB"] },
        { id: "wifi", method: "network", labels: ["ZWO AM5 WiFi"] },
      ] },
    { id: "future", brand: "Acme", model: "Future mount", roles: ["mount"],
      connections: [{ id: "usb", labels: ["Not in this INDI"], binary: "indi_future" }] },
    { id: "ghost", brand: "Acme", model: "Ghost", roles: ["mount"], connections: [{ id: "usb", labels: ["Nope"] }] },
  ],
};

test("familyRoles maps catalog families to wizard roles", () => {
  assert.deepEqual(familyRoles("CCDs"), ["camera", "guidecamera"]);
  assert.deepEqual(familyRoles("Telescopes"), ["mount"]);
  assert.deepEqual(familyRoles("Spectrographs"), ["accessory"]);
});

test("buildDeviceCatalog resolves overlay labels to binaries", () => {
  const devices = buildDeviceCatalog(OVERLAY, CATALOG);
  const am5 = devices.find((d) => d.id === "zwo-am5");
  assert.equal(am5.source, "overlay");
  assert.deepEqual(am5.connections.map((c) => [c.id, c.binaries]), [["usb", ["indi_lx200am5"]], ["wifi", ["indi_lx200am5"]]]);
  assert.equal(am5.installed, true);
});

test("buildDeviceCatalog falls back to the connection binary for unknown labels", () => {
  const devices = buildDeviceCatalog(OVERLAY, CATALOG);
  const future = devices.find((d) => d.id === "future");
  assert.deepEqual(future.connections[0].binaries, ["indi_future"]);
  // The catalog does not list it: its package is not installed.
  assert.equal(future.installed, false);
  // No catalog at all (not received yet, old server): assumed installed.
  assert.equal(buildDeviceCatalog(OVERLAY, []).find((d) => d.id === "future").installed, true);
  const ghost = devices.find((d) => d.id === "ghost");
  assert.deepEqual(ghost.connections[0].binaries, []);
  assert.equal(ghost.installed, false);
});

test("buildDeviceCatalog derives devices for labels the overlay does not cover", () => {
  const devices = buildDeviceCatalog(OVERLAY, CATALOG);
  const derived = devices.filter((d) => d.source === "catalog").map((d) => d.model);
  assert.deepEqual(derived.sort(), ["Old Cam", "Telescope Simulator", "ZWO EFW"]);
  const sim = devices.find((d) => d.model === "Telescope Simulator");
  assert.equal(sim.brand, "Simulators");
  assert.deepEqual(sim.roles, ["mount"]);
  assert.deepEqual(deviceBinaries(sim), ["indi_simulator_telescope"]);
  assert.equal(devices.find((d) => d.model === "Old Cam").installed, false);
});

test("buildDeviceCatalog works without overlay or catalog", () => {
  assert.deepEqual(buildDeviceCatalog(null, null), []);
  assert.equal(buildDeviceCatalog(null, CATALOG).length, CATALOG.length);
});

test("deviceTitle does not repeat the brand", () => {
  assert.equal(deviceTitle({ brand: "ZWO", model: "AM5" }), "ZWO AM5");
  assert.equal(deviceTitle({ brand: "ZWO", model: "ZWO EFW" }), "ZWO EFW");
  assert.equal(deviceTitle({ brand: "", model: "Thing" }), "Thing");
  assert.equal(deviceTitle({ brand: "Simulators", model: "CCD Simulator" }), "CCD Simulator");
});

test("searchDevices filters by role and groups by brand", () => {
  const devices = buildDeviceCatalog(OVERLAY, CATALOG);
  const { groups, total, notInstalled } = searchDevices(devices, { role: "mount" });
  // Brands with curated devices first.
  assert.deepEqual(groups.map((g) => g.brand), ["ZWO", "Simulators"]);
  assert.equal(total, 2);
  assert.equal(notInstalled, 2); // ghost, future
});

test("searchDevices matches every query word on brand, model or alias", () => {
  const devices = buildDeviceCatalog(OVERLAY, CATALOG);
  const ids = (q) => searchDevices(devices, { query: q }).groups.flatMap((g) => g.devices.map((d) => d.id));
  assert.deepEqual(ids("zwo asi"), ["zwo-asi-camera"]);
  assert.deepEqual(ids("am5"), ["zwo-am5"]);
  assert.deepEqual(ids("zwo nothing"), []);
});

test("searchDevices lists curated devices before derived ones of a brand", () => {
  const devices = buildDeviceCatalog(OVERLAY, CATALOG);
  const zwo = searchDevices(devices, {}).groups.find((g) => g.brand === "ZWO");
  assert.deepEqual(zwo.devices.map((d) => d.source), ["overlay", "overlay", "catalog"]);
});

test("searchDevices can show not installed devices", () => {
  const devices = buildDeviceCatalog(OVERLAY, CATALOG);
  assert.equal(searchDevices(devices, { role: "camera", showNotInstalled: true }).total, 2);
  assert.equal(searchDevices(devices, { role: "camera" }).total, 1);
});

test("deviceConnection and connectionChoices", () => {
  const devices = buildDeviceCatalog(OVERLAY, CATALOG);
  const am5 = devices.find((d) => d.id === "zwo-am5");
  assert.equal(deviceConnection(am5, "wifi").id, "wifi");
  assert.equal(deviceConnection(am5, "nope").id, "usb");
  assert.equal(connectionChoices(am5).length, 2);
  const ghost = devices.find((d) => d.id === "ghost");
  assert.equal(connectionChoices(ghost).length, 1);
  assert.deepEqual(deviceBinaries(null), []);
});

test("liveModelName cuts the catalog label off mdpd names", () => {
  assert.equal(liveModelName("ZWO CCD ASI294MC Pro", ["ZWO CCD"]), "ASI294MC Pro");
  assert.equal(liveModelName("ZWO CCD", ["ZWO CCD"]), "ZWO CCD");
  assert.equal(liveModelName("LX200 OnStep", ["ZWO CCD"]), "LX200 OnStep");
});

test("deviceForBinary prefers curated devices", () => {
  const devices = buildDeviceCatalog(OVERLAY, CATALOG);
  assert.equal(deviceForBinary(devices, "indi_lx200am5").id, "zwo-am5");
  assert.equal(deviceForBinary(devices, "indi_asi_wheel").model, "ZWO EFW");
  assert.equal(deviceForBinary(devices, "indi_none"), null);
});

test("hides marks catalog labels as covered without starting them", () => {
  const overlay = { devices: [{ id: "cam", brand: "ZWO", model: "Cam", roles: ["camera"], hides: ["ZWO EFW"],
    connections: [{ id: "usb", labels: ["ZWO CCD"] }] }] };
  const devices = buildDeviceCatalog(overlay, CATALOG);
  assert.equal(devices.some((d) => d.model === "ZWO EFW"), false);
  assert.deepEqual(deviceBinaries(devices[0]), ["indi_asi_ccd"]);
});

test("distinctConnections merges connections starting the same drivers", () => {
  const devices = buildDeviceCatalog(OVERLAY, CATALOG);
  assert.deepEqual(distinctConnections(devices.find((d) => d.id === "zwo-am5")).map((c) => c.id), ["usb"]);
  const two = buildDeviceCatalog({ devices: [{ id: "x", brand: "A", model: "B", roles: ["mount"], connections: [
    { id: "a", labels: ["ZWO AM5 USB"] }, { id: "b", labels: ["Telescope Simulator"] }] }] }, CATALOG)[0];
  assert.deepEqual(distinctConnections(two).map((c) => c.id), ["a", "b"]);
});

test("pickStatus walks server, start, connect and failure states", () => {
  const binaries = ["indi_asi_ccd"];
  const base = { binaries, role: "camera" };
  assert.equal(pickStatus({ ...base, indiserver: "N" }).state, "external");
  assert.equal(pickStatus({ ...base, indiserver: "D" }).state, "server");
  assert.equal(pickStatus({ ...base, indiserver: "U", driverStatus: [], activeDevices: [] }).state, "idle");
  const starting = [{ binary: "indi_asi_ccd", state: "starting" }];
  assert.equal(pickStatus({ ...base, indiserver: "U", driverStatus: starting, activeDevices: [] }).state, "connecting");
  const nodevice = [{ binary: "indi_asi_ccd", state: "nodevice" }];
  assert.equal(pickStatus({ ...base, indiserver: "U", driverStatus: nodevice, activeDevices: [] }).state, "notfound");
  const exited = [{ binary: "indi_asi_ccd", state: "exited" }];
  assert.equal(pickStatus({ ...base, indiserver: "U", driverStatus: exited, activeDevices: [] }).state, "failed");
  const running = [{ binary: "indi_asi_ccd", state: "running" }];
  const active = [{ name: "ZWO CCD ASI294MC Pro", binary: "indi_asi_ccd", onBus: true, connection: "connected", interfaces: ["ccd"] }];
  assert.deepEqual(pickStatus({ ...base, indiserver: "U", driverStatus: running, activeDevices: active }),
    { state: "found", names: ["ZWO CCD ASI294MC Pro"] });
});

test("runningDevices maps loaded drivers to catalog devices of a role", () => {
  const devices = buildDeviceCatalog(OVERLAY, CATALOG);
  const status = [{ binary: "indi_asi_ccd", state: "running" }, { binary: "indi_asi_wheel", state: "nodevice" }];
  assert.deepEqual(runningDevices(devices, "camera", status, []).map((d) => d.id), ["zwo-asi-camera"]);
  assert.deepEqual(runningDevices(devices, "filter", status, []), []);
  const wheel = [{ binary: "indi_asi_wheel", state: "running" }];
  assert.deepEqual(runningDevices(devices, "filter", wheel, []).map((d) => d.model), ["ZWO EFW"]);
  assert.deepEqual(runningDevices(devices, "mount", status, []), []);
});

test("searchDevices finds a full product name by alias prefix", () => {
  const devices = buildDeviceCatalog({ devices: [{ id: "cam", brand: "ZWO", model: "ASI camera", roles: ["camera"], aliases: ["asi294", "ares"],
    connections: [{ id: "usb", labels: ["ZWO CCD"] }] }] }, CATALOG);
  const ids = (q) => searchDevices(devices, { query: q }).groups.flatMap((g) => g.devices.map((d) => d.id));
  assert.deepEqual(ids("ASI294MC Pro"), ["cam"]);
  assert.deepEqual(ids("Ares-C"), ["cam"]);
  assert.deepEqual(ids("as"), ["cam"]);
  assert.deepEqual(ids("qhy"), []);
});

test("runningDevices offers every curated model of a shared driver", () => {
  const overlay = { devices: ["am3", "am5"].map((m) => ({ id: m, brand: "ZWO", model: m, roles: ["mount"],
    connections: [{ id: "usb", labels: [`ZWO ${m.toUpperCase()} USB`], binary: "indi_lx200am5" }] })) };
  const devices = buildDeviceCatalog(overlay, CATALOG);
  const status = [{ binary: "indi_lx200am5", state: "running" }];
  assert.deepEqual(runningDevices(devices, "mount", status, []).map((d) => d.id), ["am3", "am5"]);
});

test("pickStatus excludes devices of other roles and waits for its own", () => {
  const base = { binaries: ["indi_asi_ccd"], role: "guidecamera", indiserver: "U", driverStatus: [{ binary: "indi_asi_ccd", state: "running" }] };
  const main = { name: "ZWO CCD ASI2600MM Pro", binary: "indi_asi_ccd", onBus: true, connection: "connected", interfaces: ["ccd"] };
  const guide = { name: "ZWO CCD ASI120MM Mini", binary: "indi_asi_ccd", onBus: true, connection: "connecting", interfaces: ["ccd", "guider"] };
  const exclude = [main.name];
  assert.deepEqual(pickStatus({ ...base, activeDevices: [main], exclude }), { state: "shared", names: [main.name] });
  assert.equal(pickStatus({ ...base, activeDevices: [main, guide], exclude }).state, "connecting");
  assert.deepEqual(pickStatus({ ...base, activeDevices: [main, { ...guide, connection: "connected" }], exclude }).names, [guide.name]);
});

test("pickStatus reports a device on the bus that does not connect", () => {
  const mount = { name: "ZWO AM5", binary: "indi_lx200am5", onBus: true, connection: "error", interfaces: ["telescope"] };
  const st = pickStatus({ binaries: ["indi_lx200am5"], role: "mount", indiserver: "U",
    driverStatus: [{ binary: "indi_lx200am5", state: "running" }], activeDevices: [mount] });
  assert.deepEqual(st, { state: "offline", names: ["ZWO AM5"] });
});

test("pickStatus uses the families fallback while interfaces are unknown", () => {
  const cam = { name: "Old Cam", binary: "indi_old_ccd", family: "CCDs", onBus: true, connection: "connected" };
  const args = { binaries: ["indi_old_ccd"], role: "camera", indiserver: "U", driverStatus: [{ binary: "indi_old_ccd", state: "running" }], activeDevices: [cam] };
  assert.equal(pickStatus(args).state, "connecting");
  assert.equal(pickStatus({ ...args, families: ["CCDs"] }).state, "found");
});
