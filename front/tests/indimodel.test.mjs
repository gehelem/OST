// Unit tests for front/js/indimodel.js.
// Run: node --test front/tests/

import { test } from "node:test";
import assert from "node:assert/strict";
import {
  FAMILIES, familyKey, compareFamilies, normalizeForSearch, isInstalled, matchesQuery,
  groupCatalog, driverLevel, deviceLevel, buildStatusView, filterStatusView, summarize, loadedBinaries,
  deviceChoices, autoPickDevice, deviceName, deviceBinary, liveDevicesByName, roleChoices,
} from "../js/indimodel.js";

const CATALOG = [
  { label: "ZWO CCD", binary: "indi_asi_ccd", family: "CCDs", manufacturer: "ZWO", installed: true },
  { label: "CCD Simulator", binary: "indi_simulator_ccd", family: "CCDs", manufacturer: "Simulators", installed: true },
  { label: "Atik CCD", binary: "indi_atik_ccd", family: "CCDs", manufacturer: "Atik", installed: false },
  { label: "EQMod Mount", binary: "indi_eqmod_telescope", family: "Telescopes", manufacturer: "Skywatcher", installed: true },
  { label: "Focuser Simulator", binary: "indi_simulator_focus", family: "Focusers", installed: true },
  { label: "Télescope Français", binary: "indi_fr_telescope", family: "Telescopes", manufacturer: "Société Générale d'Optique" },
  { label: "Odd Thing", binary: "indi_odd", family: "Zeta Group" },
  { label: "Alpha Thing", binary: "indi_alpha", family: "Alpha Group" },
  { label: "Joystick", binary: "indi_joystick", family: "Auxiliary", installed: true },
];

test("familyKey maps known families and falls back to other", () => {
  assert.equal(familyKey("CCDs"), "cameras");
  assert.equal(familyKey("Filter Wheels"), "filterWheels");
  assert.equal(familyKey("Agent"), "agents");
  assert.equal(familyKey("Something new"), "other");
  assert.equal(familyKey(undefined), "other");
  assert.equal(FAMILIES.length, 15);
});

test("compareFamilies: FAMILIES order, then others by name", () => {
  const list = ["Zeta Group", "Focusers", "Alpha Group", "CCDs", "Telescopes"];
  assert.deepEqual(list.sort(compareFamilies), ["CCDs", "Telescopes", "Focusers", "Alpha Group", "Zeta Group"]);
});

test("normalizeForSearch strips accents and case", () => {
  assert.equal(normalizeForSearch("Télescope ÉQUATORIAL"), "telescope equatorial");
  assert.equal(normalizeForSearch(null), "");
  assert.equal(normalizeForSearch(undefined), "");
});

test("isInstalled: missing field counts as installed", () => {
  assert.equal(isInstalled({}), true);
  assert.equal(isInstalled({ installed: true }), true);
  assert.equal(isInstalled({ installed: false }), false);
});

test("matchesQuery on label, manufacturer and binary", () => {
  const d = CATALOG[3];
  assert.ok(matchesQuery(d, ""));
  assert.ok(matchesQuery(d, "eqmod"));
  assert.ok(matchesQuery(d, "skywatcher"));
  assert.ok(matchesQuery(d, "indi_eqmod"));
  assert.ok(!matchesQuery(d, "zwo"));
  assert.ok(matchesQuery({ label: "X" }, "x"), "missing manufacturer/binary must not crash");
});

test("groupCatalog groups in FAMILIES order, sorts by label, drops empty groups", () => {
  const { groups, total } = groupCatalog(CATALOG);
  assert.deepEqual(groups.map((g) => g.family), ["CCDs", "Telescopes", "Focusers", "Auxiliary", "Alpha Group", "Zeta Group"]);
  assert.deepEqual(groups.map((g) => g.key), ["cameras", "mounts", "focusers", "auxiliary", "other", "other"]);
  assert.deepEqual(groups[0].drivers.map((d) => d.label), ["CCD Simulator", "ZWO CCD"]);
  assert.deepEqual(groups[1].drivers.map((d) => d.label), ["EQMod Mount", "Télescope Français"]);
  assert.equal(total, 8);
});

test("groupCatalog hides not installed by default and counts them", () => {
  const hidden = groupCatalog(CATALOG);
  assert.equal(hidden.notInstalled, 1);
  assert.ok(!hidden.groups[0].drivers.some((d) => d.binary === "indi_atik_ccd"));
  const shown = groupCatalog(CATALOG, { showNotInstalled: true });
  assert.equal(shown.notInstalled, 1);
  assert.deepEqual(shown.groups[0].drivers.map((d) => d.label), ["Atik CCD", "CCD Simulator", "ZWO CCD"]);
});

test("groupCatalog: notInstalled count does not depend on the query", () => {
  assert.equal(groupCatalog(CATALOG, { query: "eqmod" }).notInstalled, 1);
  assert.equal(groupCatalog(CATALOG, { families: ["Telescopes"] }).notInstalled, 0);
});

test("groupCatalog filters by families", () => {
  const { groups } = groupCatalog(CATALOG, { families: ["Telescopes"] });
  assert.equal(groups.length, 1);
  assert.equal(groups[0].family, "Telescopes");
  assert.equal(groups[0].drivers.length, 2);
  assert.deepEqual(groupCatalog(CATALOG, { families: [] }).groups, []);
});

test("groupCatalog query: label, manufacturer, binary, accents, case", () => {
  const labels = (q) => groupCatalog(CATALOG, { query: q }).groups.flatMap((g) => g.drivers.map((d) => d.label));
  assert.deepEqual(labels("simulator"), ["CCD Simulator", "Focuser Simulator"]);
  assert.deepEqual(labels("ZWO"), ["ZWO CCD"]);
  assert.deepEqual(labels("indi_eqmod"), ["EQMod Mount"]);
  assert.deepEqual(labels("telescope francais"), ["Télescope Français"]);
  assert.deepEqual(labels("SOCIÉTÉ"), ["Télescope Français"]);
  assert.deepEqual(labels("  zwo  "), ["ZWO CCD"]);
  assert.deepEqual(labels("nothing-matches"), []);
});

test("groupCatalog tolerates bad input", () => {
  assert.deepEqual(groupCatalog(null).groups, []);
  assert.deepEqual(groupCatalog(undefined, {}).groups, []);
  const { groups } = groupCatalog([null, { label: "No family", binary: "x" }]);
  assert.equal(groups.length, 1);
  assert.equal(groups[0].key, "other");
});

test("driverLevel and deviceLevel", () => {
  assert.equal(driverLevel("running"), "ok");
  assert.equal(driverLevel("starting"), "busy");
  assert.equal(driverLevel("nodevice"), "warn");
  assert.equal(driverLevel("duplicate"), "warn");
  assert.equal(driverLevel("exited"), "error");
  assert.equal(driverLevel("whatever"), "warn");
  assert.equal(driverLevel(undefined), "warn");
  assert.equal(deviceLevel("connected"), "ok");
  assert.equal(deviceLevel("connecting"), "busy");
  assert.equal(deviceLevel("disconnected"), "idle");
  assert.equal(deviceLevel("error"), "error");
  assert.equal(deviceLevel("unknown"), "idle");
  assert.equal(deviceLevel(undefined), "idle");
});

const STATUS = [
  { binary: "indi_simulator_ccd", label: "CCD Simulator", family: "CCDs", state: "running", pids: [100], devices: ["CCD Simulator"], requested: true, startedAt: "2026-12-10T12:00:00Z" },
  { binary: "indi_eqmod_telescope", label: "EQMod Mount", family: "Telescopes", state: "nodevice", pids: [101], devices: [], requested: true, startedAt: "2026-12-10T12:00:00Z" },
  { binary: "indi_asi_ccd", label: "ZWO CCD", family: "CCDs", state: "exited", pids: [], devices: [], requested: true, startedAt: "" },
];
const ACTIVE = [
  { name: "CCD Simulator", label: "CCD Simulator", binary: "indi_simulator_ccd", family: "CCDs", connection: "connected", interfaces: ["ccd", "guider"], message: "ready" },
  { name: "Mystery Box", label: "", binary: "", family: "", connection: "error" },
  { name: "Focuser Simulator", label: "Focuser Simulator", binary: "indi_simulator_focus", family: "Focusers", connection: "connecting" },
];

test("buildStatusView joins status and devices", () => {
  const view = buildStatusView(STATUS, ACTIVE, CATALOG);
  assert.deepEqual(view.map((d) => d.binary), ["indi_simulator_ccd", "indi_asi_ccd", "indi_eqmod_telescope", "indi_simulator_focus", ""]);
  const ccd = view[0];
  assert.equal(ccd.state, "running");
  assert.equal(ccd.level, "ok");
  assert.deepEqual(ccd.pids, [100]);
  assert.equal(ccd.requested, true);
  assert.equal(ccd.devices.length, 1);
  assert.equal(ccd.devices[0].connection, "connected");
  assert.equal(ccd.devices[0].level, "ok");
  assert.deepEqual(ccd.devices[0].interfaces, ["ccd", "guider"]);
  assert.equal(view[1].level, "error");
  assert.equal(view[2].level, "warn");
  assert.equal(view[2].devices.length, 0);
});

test("buildStatusView: device without status entry gets a derived driver", () => {
  const view = buildStatusView(STATUS, ACTIVE, CATALOG);
  const focus = view.find((d) => d.binary === "indi_simulator_focus");
  assert.equal(focus.state, "running");
  assert.equal(focus.label, "Focuser Simulator");
  assert.equal(focus.devices[0].connection, "connecting");
  assert.equal(focus.devices[0].level, "busy");
});

test("buildStatusView: unknown-binary devices go to a trailing pseudo-driver", () => {
  const view = buildStatusView(STATUS, ACTIVE, CATALOG);
  const last = view[view.length - 1];
  assert.equal(last.unknown, true);
  assert.equal(last.binary, "");
  assert.equal(last.state, "unknown");
  assert.deepEqual(last.devices.map((d) => d.name), ["Mystery Box"]);
});

test("buildStatusView: device listed by name in a status entry is matched", () => {
  const view = buildStatusView(
    [{ binary: "indi_x", label: "X", family: "CCDs", state: "running", devices: ["Named Dev"] }],
    [{ name: "Named Dev", binary: "" }],
  );
  assert.equal(view.length, 1);
  assert.equal(view[0].devices[0].name, "Named Dev");
});

test("buildStatusView without indidriverstatus (old server)", () => {
  const old = [
    { name: "CCD Simulator", label: "CCD Simulator", binary: "indi_simulator_ccd", family: "CCDs" },
    { name: "PlayerOne CCD Ares", label: "PlayerOne CCD", binary: "indi_playerone_ccd", family: "CCDs" },
    { name: "PlayerOne CCD Neptune", label: "PlayerOne CCD", binary: "indi_playerone_ccd", family: "CCDs" },
    { name: "Ghost", label: "", binary: "", family: "" },
  ];
  for (const missing of [undefined, null, {}]) {
    const view = buildStatusView(missing, old);
    assert.deepEqual(view.map((d) => d.binary), ["indi_simulator_ccd", "indi_playerone_ccd", ""]);
    assert.ok(view.slice(0, 2).every((d) => d.state === "running" && d.level === "ok"));
    assert.deepEqual(view[1].devices.map((d) => d.name), ["PlayerOne CCD Ares", "PlayerOne CCD Neptune"]);
    assert.equal(view[1].label, "PlayerOne CCD Ares", "no catalog: first device name");
    assert.ok(view[1].devices.every((d) => d.connection === "unknown" && d.level === "idle" && d.interfaces.length === 0));
  }
  const withCatalog = buildStatusView(undefined, old, [{ label: "PlayerOne CCD", binary: "indi_playerone_ccd", family: "CCDs" }]);
  assert.equal(withCatalog[1].label, "PlayerOne CCD");
});

test("buildStatusView: empty inputs", () => {
  assert.deepEqual(buildStatusView(undefined, undefined), []);
  assert.deepEqual(buildStatusView([], []), []);
  const view = buildStatusView([{ binary: "indi_new", state: "weird-new-state" }], []);
  assert.equal(view[0].state, "unknown");
  assert.equal(view[0].label, "indi_new");
  assert.deepEqual(view[0].devices, []);
});

test("filterStatusView keeps drivers by driver or device family", () => {
  const view = buildStatusView(STATUS, ACTIVE, CATALOG);
  assert.equal(filterStatusView(view, null), view);
  assert.deepEqual(filterStatusView(view, ["CCDs"]).map((d) => d.binary), ["indi_simulator_ccd", "indi_asi_ccd"]);
  assert.deepEqual(filterStatusView(view, ["Focusers"]).map((d) => d.binary), ["indi_simulator_focus"]);
  const withOrphan = buildStatusView([], [{ name: "A", binary: "", family: "CCDs" }, { name: "B", binary: "", family: "Domes" }]);
  const f = filterStatusView(withOrphan, ["CCDs"]);
  assert.equal(f.length, 1);
  assert.deepEqual(f[0].devices.map((d) => d.name), ["A"]);
});

test("summarize counts drivers, devices, connected and problems", () => {
  const view = buildStatusView(STATUS, ACTIVE, CATALOG);
  // drivers: ccd sim, asi (exited), eqmod (nodevice), focus sim = 4 (pseudo excluded)
  // problems: asi exited + eqmod nodevice + Mystery Box connection error = 3
  assert.deepEqual(summarize(view), { drivers: 4, devices: 3, connected: 1, problems: 3 });
  assert.deepEqual(summarize([]), { drivers: 0, devices: 0, connected: 0, problems: 0 });
  assert.deepEqual(summarize(undefined), { drivers: 0, devices: 0, connected: 0, problems: 0 });
});

test("loadedBinaries: exited is not loaded, active-only binaries count", () => {
  const m = loadedBinaries(STATUS, ACTIVE);
  assert.equal(m.get("indi_simulator_ccd"), "running");
  assert.equal(m.get("indi_eqmod_telescope"), "nodevice");
  assert.equal(m.has("indi_asi_ccd"), false);
  assert.equal(m.get("indi_simulator_focus"), "running");
  assert.equal(m.has(""), false);
  assert.equal(loadedBinaries(undefined, undefined).size, 0);
});

test("loadedBinaries: exited wins over a stale active device", () => {
  const m = loadedBinaries(
    [{ binary: "indi_asi_ccd", state: "exited" }],
    [{ name: "ZWO CCD ASI120", binary: "indi_asi_ccd", family: "CCDs" }],
  );
  assert.equal(m.has("indi_asi_ccd"), false);
});

test("deviceChoices: start-time entries are pending, not choices", () => {
  const devices = [
    { name: "ZWO CCD", family: "CCDs", onBus: false, connection: "unknown" },
    { name: "Focuser Simulator", family: "Focusers", onBus: true, connection: "connected" },
  ];
  assert.deepEqual(deviceChoices(devices, ["CCDs"]), { names: [], connected: [], pending: true });
  devices.push({ name: "ZWO CCD ASI294MC", family: "CCDs", onBus: true, connection: "connecting" });
  assert.deepEqual(deviceChoices(devices, ["CCDs"]), { names: ["ZWO CCD ASI294MC"], connected: [], pending: true });
  devices[2].connection = "connected";
  devices.splice(0, 1);
  assert.deepEqual(deviceChoices(devices, ["CCDs"]), { names: ["ZWO CCD ASI294MC"], connected: ["ZWO CCD ASI294MC"], pending: false });
});

test("deviceChoices: entries without onBus (older server) count as on the bus", () => {
  assert.deepEqual(deviceChoices([{ name: "A", family: "CCDs", connection: "connected" }], null).connected, ["A"]);
});

test("autoPickDevice waits for one connected device and keeps typed values", () => {
  const none = { names: [], connected: [], pending: true };
  const onBus = { names: ["ZWO CCD ASI294MC"], connected: [], pending: false };
  const ready = { names: ["ZWO CCD ASI294MC"], connected: ["ZWO CCD ASI294MC"], pending: false };
  const two = { names: ["A", "B"], connected: ["A", "B"], pending: false };
  assert.deepEqual(autoPickDevice("", "none", none), { value: "", mode: "none" });
  assert.deepEqual(autoPickDevice("", "none", onBus), { value: "", mode: "none" });
  assert.deepEqual(autoPickDevice("", "none", ready), { value: "ZWO CCD ASI294MC", mode: "auto" });
  assert.deepEqual(autoPickDevice("", "none", two), { value: "", mode: "none" });
  // auto-filled name that left the bus is replaced or cleared
  assert.deepEqual(autoPickDevice("ZWO CCD", "auto", ready), { value: "ZWO CCD ASI294MC", mode: "auto" });
  assert.deepEqual(autoPickDevice("ZWO CCD", "auto", none), { value: "", mode: "none" });
  // auto-filled name still on the bus stays while it reconnects
  assert.deepEqual(autoPickDevice("ZWO CCD ASI294MC", "auto", onBus), { value: "ZWO CCD ASI294MC", mode: "auto" });
  // typed value is never touched
  assert.deepEqual(autoPickDevice("My cam", "manual", ready), { value: "My cam", mode: "manual" });
});

test("autoPickDevice keeps an auto value that reconnects while another device connects", () => {
  const choices = { names: ["A", "B"], connected: ["B"], pending: false };
  assert.deepEqual(autoPickDevice("A", "auto", choices), { value: "A", mode: "auto" });
});

test("autoPickDevice: a field cleared by the user stays empty", () => {
  const ready = { names: ["A"], connected: ["A"], pending: false };
  assert.deepEqual(autoPickDevice("", "manual", ready), { value: "", mode: "manual" });
});

test("autoPickDevice: no pick while disabled, excluded names are skipped", () => {
  const ready = { names: ["Main cam"], connected: ["Main cam"], pending: false };
  assert.deepEqual(autoPickDevice("", "none", ready, { enabled: false }), { value: "", mode: "none" });
  assert.deepEqual(autoPickDevice("", "none", ready, { exclude: ["Main cam"] }), { value: "", mode: "none" });
  const two = { names: ["Main cam", "Guide cam"], connected: ["Main cam", "Guide cam"], pending: false };
  assert.deepEqual(autoPickDevice("", "none", two, { exclude: ["Main cam"] }), { value: "Guide cam", mode: "auto" });
});

test("deviceChoices: family filter and duplicate names", () => {
  const devices = [
    { name: "A", family: "CCDs", onBus: true, connection: "connected" },
    { name: "A", family: "CCDs", onBus: true, connection: "connected" },
    { name: "F", family: "Focusers", onBus: true, connection: "connected" },
  ];
  assert.deepEqual(deviceChoices(devices, ["CCDs"]), { names: ["A"], connected: ["A"], pending: false });
  assert.deepEqual(deviceChoices(devices, null).names, ["A", "F"]);
});

test("deviceName, deviceBinary and liveDevicesByName", () => {
  assert.equal(deviceName({ label: "L" }), "L");
  assert.equal(deviceName(null), "");
  assert.equal(deviceBinary({ binary: "", driverExec: "indi_x" }), "indi_x");
  assert.equal(deviceBinary(undefined), "");
  const m = liveDevicesByName([
    { name: "ZWO CCD", onBus: false },
    { name: "ZWO CCD ASI294MC", onBus: true, connection: "connected" },
    { name: "Old", connection: "connected" },
    { name: "ZWO CCD ASI294MC", onBus: true, connection: "error" },
  ]);
  assert.deepEqual([...m.keys()], ["ZWO CCD ASI294MC", "Old"]);
  assert.equal(m.get("ZWO CCD ASI294MC").connection, "connected");
});

test("summarize: the unknown pseudo-driver counts its devices, not itself", () => {
  const view = [
    { unknown: true, level: "warn", devices: [{ connection: "connected" }, { connection: "error" }] },
    { unknown: false, level: "ok", devices: [{ connection: "connected" }] },
  ];
  assert.deepEqual(summarize(view), { drivers: 1, devices: 3, connected: 2, problems: 1 });
});

test("filterStatusView without families returns the view as is", () => {
  const view = [{ unknown: false, family: "CCDs", devices: [] }];
  assert.equal(filterStatusView(view, null), view);
});

test("roleChoices matches devices by interface", () => {
  const active = [
    { name: "ZWO CCD ASI294MC Pro", binary: "indi_asi_ccd", family: "CCDs", onBus: true, connection: "connected", interfaces: ["ccd"] },
    { name: "ZWO CCD ASI120MM Mini", binary: "indi_asi_ccd", family: "CCDs", onBus: true, connection: "connected", interfaces: ["ccd", "guider"] },
    { name: "LX200 OnStep", binary: "indi_lx200_OnStep", family: "Telescopes", onBus: true, connection: "connected", interfaces: ["telescope", "guider", "focuser"] },
  ];
  assert.deepEqual(roleChoices(active, { role: "guidest4" }).names, ["ZWO CCD ASI120MM Mini", "LX200 OnStep"]);
  assert.deepEqual(roleChoices(active, { role: "focuser" }).names, ["LX200 OnStep"]);
  assert.deepEqual(roleChoices(active, { role: "camera", binaries: ["indi_asi_ccd"] }).connected, ["ZWO CCD ASI294MC Pro", "ZWO CCD ASI120MM Mini"]);
  assert.deepEqual(roleChoices(active, { role: "camera", binaries: ["indi_toupcam_ccd"] }).names, []);
});

test("roleChoices falls back to families while interfaces are unknown", () => {
  const active = [{ name: "CCD Simulator", family: "CCDs", onBus: true, connection: "connecting" }];
  assert.deepEqual(roleChoices(active, { role: "camera" }).names, []);
  assert.deepEqual(roleChoices(active, { role: "camera", families: ["CCDs"] }).names, ["CCD Simulator"]);
});

test("roleChoices is pending while a picked driver's device is not on the bus", () => {
  const active = [{ name: "ZWO CCD", label: "ZWO CCD", binary: "indi_asi_ccd", family: "CCDs", onBus: false }];
  assert.equal(roleChoices(active, { role: "camera", binaries: ["indi_asi_ccd"] }).pending, true);
  assert.equal(roleChoices(active, { role: "mount" }).pending, false);
});

test("roleChoices takes any device of the binaries for a role without interface", () => {
  const active = [{ name: "WandererCover V4-EC", binary: "indi_wanderercover_v4_ec", onBus: true, connection: "connected", interfaces: ["dustcap", "lightbox"] }];
  assert.deepEqual(roleChoices(active, { role: "accessory", binaries: ["indi_wanderercover_v4_ec"] }).connected, ["WandererCover V4-EC"]);
});
