// devicemodel.js - device catalog for the setup wizard: what the user
// sees instead of INDI drivers. Pure data helpers, no DOM, unit-tested
// with plain node (front/tests/devicemodel.test.mjs).
//
// Two sources are joined:
//   overlay  curated entries (devicecatalog.js): brand, model, the roles
//            a device can fill and how it connects. A connection names
//            INDI catalog labels (stable across INDI versions, the same
//            key the controller stores, see f0d3810b), optionally a
//            binary used when the label is missing from the catalog.
//   catalog  controllerdata.indidrivers: one entry per driver label in
//            the INDI XML files, with its binary and `installed` flag.
// Catalog labels no overlay entry covers become devices of their own
// (source "catalog"), so hardware OST knows nothing about is still listed.

import { isInstalled, normalizeForSearch, loadedBinaries, roleChoices, liveDevicesByName } from "./indimodel.js";

// Wizard roles (equipments columns, plus "accessory" for rotators,
// covers, power boxes...) a catalog family can fill, for derived entries.
const FAMILY_ROLES = {
  "CCDs": ["camera", "guidecamera"],
  "Telescopes": ["mount"],
  "Filter Wheels": ["filter"],
  "Focusers": ["focuser"],
  "Auxiliary": ["gps", "guidest4", "accessory"],
  "Rotators": ["accessory"],
  "Domes": ["accessory"],
  "Weather": ["accessory"],
  "Power": ["accessory"],
};

export function familyRoles(family) {
  return FAMILY_ROLES[family] || ["accessory"];
}

function catalogByLabel(catalog) {
  const byLabel = new Map();
  for (const d of Array.isArray(catalog) ? catalog : []) {
    if (d && d.label && !byLabel.has(d.label)) byLabel.set(d.label, d);
  }
  return byLabel;
}

function slug(s) {
  return normalizeForSearch(s).replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "");
}

// One overlay connection resolved against the catalog. A label missing
// from the catalog falls back to the connection's own `binary`; without
// one the connection has no binary and is not available. Such a fallback
// only counts as installed while the catalog is empty (not received, or
// an old server): a catalog without the label means the driver package
// is not there.
function resolveConnection(conn, byLabel) {
  const labels = Array.isArray(conn.labels) ? conn.labels : [];
  const binaries = [];
  let installed = true;
  let known = 0;
  for (const label of labels) {
    const c = byLabel.get(label);
    if (!c) continue;
    known++;
    if (c.binary && !binaries.includes(c.binary)) binaries.push(c.binary);
    if (!isInstalled(c)) installed = false;
  }
  if (!known && conn.binary) {
    binaries.push(conn.binary);
    if (byLabel.size) installed = false;
  }
  return {
    id: conn.id || "default",
    method: conn.method || "",
    labelKey: conn.labelKey || "",
    labels,
    binaries,
    installed: installed && binaries.length > 0,
  };
}

/**
 * Joins the overlay with the INDI catalog. Returns devices:
 *   { id, brand, model, kind, aliases, roles, provides, source,
 *     connections: [{ id, method, labelKey, labels, binaries, installed }],
 *     installed }
 * `installed` is true when at least one connection can be started.
 * `kind` "family" means one entry for a whole product line (the model
 * comes from the live device name, see liveModelName()).
 */
export function buildDeviceCatalog(overlay, catalog) {
  const byLabel = catalogByLabel(catalog);
  const covered = new Set();
  const devices = [];

  for (const o of (overlay && Array.isArray(overlay.devices)) ? overlay.devices : []) {
    if (!o || !o.id) continue;
    const connections = (o.connections || []).map((c) => resolveConnection(c, byLabel));
    for (const c of connections) c.labels.forEach((l) => covered.add(l));
    // Labels the entry stands for without starting them (e.g. the single
    // camera variants of a multi-camera driver): no derived device.
    for (const l of Array.isArray(o.hides) ? o.hides : []) covered.add(l);
    devices.push({
      id: o.id,
      brand: o.brand || "",
      model: o.model || "",
      kind: o.kind || "model",
      aliases: Array.isArray(o.aliases) ? o.aliases : [],
      roles: Array.isArray(o.roles) ? o.roles : [],
      provides: Array.isArray(o.provides) ? o.provides : [],
      source: "overlay",
      connections,
      installed: connections.some((c) => c.installed),
    });
  }

  for (const c of Array.isArray(catalog) ? catalog : []) {
    if (!c || !c.label || !c.binary || covered.has(c.label)) continue;
    covered.add(c.label);
    devices.push({
      id: "indi:" + slug(c.label),
      brand: c.manufacturer || "",
      model: c.label,
      kind: "model",
      aliases: [],
      roles: familyRoles(c.family),
      provides: [],
      source: "catalog",
      connections: [{ id: "default", method: "", labelKey: "", labels: [c.label], binaries: [c.binary], installed: isInstalled(c) }],
      installed: isInstalled(c),
    });
  }
  return devices;
}

/**
 * Display name: "<brand> <model>", without repeating a brand the model
 * already names ("ZWO EFW", "CCD Simulator" of brand "Simulators").
 */
export function deviceTitle(device) {
  if (!device) return "";
  const brand = device.brand || "";
  const model = device.model || "";
  if (!brand) return model;
  const b = normalizeForSearch(brand).replace(/s$/, "");
  if (b && normalizeForSearch(model).includes(b)) return model;
  return `${brand} ${model}`.trim();
}

// Every word of the query must match somewhere ("zwo 294" finds the ZWO
// camera line by alias). A word that starts with an alias is enough on
// its own: users type full product names ("ASI294MC Pro", "Ares-C")
// that the aliases only cover by prefix.
function matchesDevice(device, q) {
  if (!q) return true;
  const hay = [deviceTitle(device), device.brand, device.model, ...device.aliases].map(normalizeForSearch);
  const aliases = device.aliases.map(normalizeForSearch).filter((a) => a.length >= 3);
  const words = q.split(/\s+/).filter(Boolean);
  if (words.some((w) => aliases.some((a) => w.startsWith(a)))) return true;
  return words.every((w) => hay.some((h) => h.includes(w)));
}

function compareText(a, b) {
  return String(a || "").localeCompare(String(b || ""), undefined, { sensitivity: "base" });
}

/**
 * Devices for one wizard role, grouped by brand.
 * Options:
 *   role              keep devices whose roles include it (null = all)
 *   query             free text on brand, model and aliases
 *   showNotInstalled  false hides devices with no installed connection
 * Returns { groups: [{ brand, devices }], total, notInstalled }. Brands
 * with curated devices come first (they are the ones OST knows how to
 * set up), then by name ("" last); curated devices come before derived
 * ones within a brand, then by model.
 */
export function searchDevices(devices, { role = null, query = "", showNotInstalled = false } = {}) {
  const q = normalizeForSearch(query).trim();
  const byBrand = new Map();
  let total = 0;
  let notInstalled = 0;
  for (const d of devices || []) {
    if (!d || (role && !d.roles.includes(role))) continue;
    if (!d.installed) notInstalled++;
    if (!d.installed && !showNotInstalled) continue;
    if (!matchesDevice(d, q)) continue;
    const brand = d.brand || "";
    if (!byBrand.has(brand)) byBrand.set(brand, []);
    byBrand.get(brand).push(d);
    total++;
  }
  const curated = (brand) => byBrand.get(brand).some((d) => d.source === "overlay");
  const groups = [...byBrand.keys()]
    .sort((a, b) => curated(b) - curated(a) || (!a) - (!b) || compareText(a, b))
    .map((brand) => ({
      brand,
      devices: byBrand.get(brand).sort((a, b) => (a.source === b.source ? 0 : a.source === "overlay" ? -1 : 1) || compareText(a.model, b.model)),
    }));
  return { groups, total, notInstalled };
}

/** The connection of a device by id, else its first one. */
export function deviceConnection(device, connectionId) {
  const list = (device && device.connections) || [];
  return list.find((c) => c.id === connectionId) || list[0] || null;
}

/** Connections the user can choose from (installed ones; all of them if none is). */
export function connectionChoices(device) {
  const list = (device && device.connections) || [];
  const installed = list.filter((c) => c.installed);
  return installed.length ? installed : list;
}

/**
 * Connections worth asking about: the installed ones (all of them if none
 * is), one per distinct binary list. Connections that start the same
 * drivers (e.g. a mount over USB or WiFi) differ only in driver settings
 * the wizard does not set yet, so they count as one.
 */
export function distinctConnections(device) {
  const seen = new Set();
  return connectionChoices(device).filter((c) => {
    const key = c.binaries.slice().sort().join(" ");
    if (seen.has(key)) return false;
    seen.add(key);
    return true;
  });
}

/** Binaries to start for a device and connection id. */
export function deviceBinaries(device, connectionId) {
  const c = deviceConnection(device, connectionId);
  return c ? c.binaries.slice() : [];
}

/**
 * Model part of a live INDI device name. mdpd drivers name each device
 * "<catalog label> <model>" ("ZWO CCD ASI294MC Pro"): the label is cut
 * off. Any other name is returned as is.
 */
export function liveModelName(name, labels = []) {
  const n = String(name || "").trim();
  for (const label of labels || []) {
    if (label && n.length > label.length && n.startsWith(label + " ")) return n.slice(label.length + 1).trim();
  }
  return n;
}

/**
 * Catalog device that owns a running binary, for devices started by
 * auto-detect. Curated devices win over derived ones.
 */
export function deviceForBinary(devices, binary) {
  let found = null;
  for (const d of devices || []) {
    if (!d.connections.some((c) => c.binaries.includes(binary))) continue;
    if (d.source === "overlay") return d;
    if (!found) found = d;
  }
  return found;
}

/**
 * What the wizard says about a picked device, from controllerdata.
 *   binaries      drivers of the picked device and connection
 *   role          wizard role (roleChoices)
 *   indiserver    controllerdata.indiserver ("U" up, "D" down, "N" external)
 *   driverStatus  controllerdata.indidriverstatus
 *   activeDevices controllerdata.indiactivedrivers
 *   families      fallback families while interfaces are unknown (roleChoices)
 *   exclude       device names used by other roles (a guide camera on the
 *                 same driver as the main camera): never reported
 * Returns { state, names } where names are the devices concerned, and
 * state is, in order:
 *   external    INDI is not run by OST: nothing to start
 *   server      the INDI server is not up yet
 *   found       a fitting device is connected (names)
 *   idle        a driver is not started yet
 *   failed      a driver process exited
 *   offline     a fitting device is on the bus but disconnected or in
 *               error, e.g. a serial mount powered off (names)
 *   shared      the drivers only serve devices of other roles: waiting
 *               for a second device (names: the other devices)
 *   notfound    every driver runs but found no hardware
 *   connecting  otherwise (starting, registering, connecting)
 */
export function pickStatus({ binaries = [], role, indiserver, driverStatus, activeDevices, families = null, exclude = [] }) {
  if (indiserver === "N") return { state: "external", names: [] };
  if (indiserver !== undefined && indiserver !== "U") return { state: "server", names: [] };
  const choices = roleChoices(activeDevices, { role, binaries, families });
  const own = (n) => !exclude.includes(n);
  const connected = choices.connected.filter(own);
  if (connected.length) return { state: "found", names: connected };
  const loaded = loadedBinaries(driverStatus, activeDevices);
  const exited = new Set((Array.isArray(driverStatus) ? driverStatus : [])
    .filter((s) => s && s.state === "exited").map((s) => s.binary));
  if (binaries.some((b) => !loaded.has(b) && !exited.has(b))) return { state: "idle", names: [] };
  if (binaries.some((b) => exited.has(b))) return { state: "failed", names: [] };
  const live = liveDevicesByName(activeDevices);
  const offline = choices.names.filter((n) => own(n) && !choices.connected.includes(n)
    && ["error", "disconnected"].includes((live.get(n) || {}).connection));
  if (offline.length) return { state: "offline", names: offline };
  const others = choices.connected.filter((n) => !own(n));
  if (others.length && !choices.names.some(own)) return { state: "shared", names: others };
  if (binaries.length && binaries.every((b) => loaded.get(b) === "nodevice")) return { state: "notfound", names: [] };
  return { state: "connecting", names: [] };
}

/**
 * Devices of the catalog that fit a role and whose drivers run now with
 * hardware found (started earlier, or by auto-detect), so the wizard can
 * offer them first. A driver in "nodevice" state (e.g. a ZWO filter wheel
 * driver started by auto-detect without the wheel) is left out.
 */
export function runningDevices(devices, role, driverStatus, activeDevices) {
  const loaded = loadedBinaries(driverStatus, activeDevices);
  const fit = (devices || []).filter((x) => x.roles.includes(role));
  const out = [];
  for (const [binary, state] of loaded) {
    if (state === "nodevice") continue;
    // Every curated model of a shared driver (ZWO AM3/AM5/AM7, OnStep
    // based mounts): the driver alone cannot tell which one is plugged in.
    const owners = fit.filter((d) => d.connections.some((c) => c.binaries.includes(binary)));
    const curated = owners.filter((d) => d.source === "overlay");
    for (const d of curated.length ? curated : owners.slice(0, 1)) if (!out.includes(d)) out.push(d);
  }
  return out;
}
