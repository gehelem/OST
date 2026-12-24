// indimodel.js - pure data helpers for the INDI driver screens.
// No DOM and no imports, so it can be unit-tested with plain node
// (front/tests/indimodel.test.mjs). indidrivers.js builds the DOM on top.
//
// Inputs are the controllerdata keys described in
// documentation/content/dev/dev-client/controller.en.md:
//   indidrivers       catalog, one entry per driver in the INDI XML files
//   indiactivedrivers one entry per live device on the INDI bus
//   indidriverstatus  one entry per driver binary (process health)
// Every new field is optional: an older server sends none of them and
// the helpers fall back to sane defaults.

// Device types in display order. `family` is the INDI <devGroup> name,
// `key` the i18n suffix ("indi.family.<key>").
export const FAMILIES = [
  { family: "CCDs", key: "cameras" },
  { family: "Telescopes", key: "mounts" },
  { family: "Focusers", key: "focusers" },
  { family: "Filter Wheels", key: "filterWheels" },
  { family: "Rotators", key: "rotators" },
  { family: "Domes", key: "domes" },
  { family: "Weather", key: "weather" },
  { family: "Auxiliary", key: "auxiliary" },
  { family: "Power", key: "power" },
  { family: "Adaptive Optics", key: "adaptiveOptics" },
  { family: "Spectrographs", key: "spectrographs" },
  { family: "Detectors", key: "detectors" },
  { family: "Receivers", key: "receivers" },
  { family: "Video", key: "video" },
  { family: "Agent", key: "agents" },
];

const FAMILY_INDEX = new Map(FAMILIES.map((f, i) => [f.family, i]));

// Driver states sent in indidriverstatus[].state, plus "unknown" for
// anything else (newer server, or the pseudo-driver of unknown devices).
export const DRIVER_STATES = ["running", "starting", "nodevice", "duplicate", "exited"];

// Device connection states sent in indiactivedrivers[].connection.
export const CONNECTION_STATES = ["connected", "connecting", "disconnected", "error", "unknown"];

export function familyKey(family) {
  const i = FAMILY_INDEX.get(family);
  return i === undefined ? "other" : FAMILIES[i].key;
}

// Known families first, in FAMILIES order; other groups after, by name.
export function compareFamilies(a, b) {
  const ia = FAMILY_INDEX.has(a) ? FAMILY_INDEX.get(a) : FAMILIES.length;
  const ib = FAMILY_INDEX.has(b) ? FAMILY_INDEX.get(b) : FAMILIES.length;
  if (ia !== ib) return ia - ib;
  return String(a || "").localeCompare(String(b || ""));
}

// Case and accent insensitive form: NFD splits "é" into "e" + a
// combining mark, then the marks are removed.
export function normalizeForSearch(s) {
  return String(s || "").normalize("NFD").replace(/[̀-ͯ]/g, "").toLowerCase();
}

// Old servers send no `installed` field: count those entries as installed.
export function isInstalled(driver) {
  return !driver || driver.installed !== false;
}

// `query` must already be normalized (normalizeForSearch) and trimmed.
// Matches label, manufacturer and binary.
export function matchesQuery(driver, query) {
  if (!query) return true;
  return [driver.label, driver.manufacturer, driver.binary].some((v) => normalizeForSearch(v).includes(query));
}

function compareLabels(a, b) {
  return String(a.label || "").localeCompare(String(b.label || ""), undefined, { sensitivity: "base" })
    || String(a.binary || "").localeCompare(String(b.binary || ""));
}

/**
 * Groups the driver catalog by device type.
 * Options:
 *   query            free text, matched on label/manufacturer/binary
 *   families         array of INDI family names to keep, null = all
 *   showNotInstalled false hides entries with installed === false
 * Returns { groups, notInstalled, total }:
 *   groups       [{ family, key, drivers }] in FAMILIES order, drivers
 *                sorted by label, empty groups dropped
 *   notInstalled number of not-installed entries in the selected families,
 *                whatever the query and showNotInstalled are (stable count
 *                for the "show not installed (N)" checkbox)
 *   total        number of drivers in all returned groups
 */
export function groupCatalog(drivers, { query = "", families = null, showNotInstalled = false } = {}) {
  const q = normalizeForSearch(query).trim();
  const famSet = families ? new Set(families) : null;
  const byFamily = new Map();
  let notInstalled = 0;
  let total = 0;
  for (const d of drivers || []) {
    if (!d) continue;
    const family = d.family || "";
    if (famSet && !famSet.has(family)) continue;
    const installed = isInstalled(d);
    if (!installed) notInstalled++;
    if (!installed && !showNotInstalled) continue;
    if (!matchesQuery(d, q)) continue;
    if (!byFamily.has(family)) byFamily.set(family, []);
    byFamily.get(family).push(d);
    total++;
  }
  const groups = [...byFamily.keys()].sort(compareFamilies).map((family) => ({
    family,
    key: familyKey(family),
    drivers: byFamily.get(family).sort(compareLabels),
  }));
  return { groups, notInstalled, total };
}

// Health level of a driver process, used for dot colors.
export function driverLevel(state) {
  switch (state) {
    case "running": return "ok";
    case "starting": return "busy";
    case "nodevice": return "warn";
    case "duplicate": return "warn";
    case "exited": return "error";
    default: return "warn";
  }
}

// Health level of a device connection. "idle" = nothing wrong, not active.
export function deviceLevel(connection) {
  switch (connection) {
    case "connected": return "ok";
    case "connecting": return "busy";
    case "error": return "error";
    default: return "idle";
  }
}

/** Device name of an indiactivedrivers entry (name, else label). */
export function deviceName(d) {
  return (d && (d.name || d.label)) || "";
}

/** Driver binary of an indiactivedrivers entry (binary, else DRIVER_EXEC). */
export function deviceBinary(d) {
  return (d && (d.binary || d.driverExec)) || "";
}

/**
 * indiactivedrivers entries registered on the bus, by device name (first
 * entry wins). Entries with onBus false (published at driver start, named
 * after the catalog label) are left out; entries without the field (older
 * server) are kept.
 */
export function liveDevicesByName(activeDevices) {
  const byName = new Map();
  for (const d of Array.isArray(activeDevices) ? activeDevices : []) {
    if (!d || d.onBus === false) continue;
    const n = deviceName(d);
    if (n && !byName.has(n)) byName.set(n, d);
  }
  return byName;
}

function normalizeDevice(d) {
  const connection = CONNECTION_STATES.includes(d.connection) ? d.connection : "unknown";
  return {
    name: deviceName(d),
    label: d.label || "",
    binary: deviceBinary(d),
    family: d.family || "",
    connection,
    level: deviceLevel(connection),
    interfaces: Array.isArray(d.interfaces) ? d.interfaces : [],
    driverExec: d.driverExec || "",
    driverVersion: d.driverVersion || "",
    message: d.message || "",
    messageTime: d.messageTime || "",
  };
}

function compareDrivers(a, b) {
  if (a.unknown !== b.unknown) return a.unknown ? 1 : -1;
  return compareFamilies(a.family, b.family) || compareLabels(a, b);
}

function catalogEntry(catalog, binary) {
  return (catalog || []).find((c) => c && c.binary === binary) || null;
}

/**
 * Joins driver health (indidriverstatus) with live devices
 * (indiactivedrivers). Returns one entry per driver:
 *   { binary, label, family, key, state, level, pids, requested,
 *     startedAt, unknown, devices: [device] }
 * Each device lands under the driver whose `binary` matches, or whose
 * `devices` list holds its name. Devices with a binary but no status
 * entry get a driver entry of their own (state "running"). Devices with
 * no binary go in one trailing pseudo-driver (binary "", unknown: true,
 * state "unknown").
 * When `driverStatus` is not an array (old server without the key),
 * drivers are derived from the devices only, all in state "running".
 * `catalog` (indidrivers, optional) gives labels for derived drivers.
 */
export function buildStatusView(driverStatus, activeDevices, catalog = null) {
  const devices = (Array.isArray(activeDevices) ? activeDevices : []).filter(Boolean).map(normalizeDevice);
  const used = new Set();
  const drivers = [];

  for (const s of Array.isArray(driverStatus) ? driverStatus : []) {
    if (!s || !s.binary) continue;
    const names = Array.isArray(s.devices) ? s.devices : [];
    const own = [];
    devices.forEach((d, i) => {
      if (used.has(i)) return;
      if (d.binary === s.binary || names.includes(d.name)) { used.add(i); own.push(d); }
    });
    const state = DRIVER_STATES.includes(s.state) ? s.state : "unknown";
    const family = s.family || (own[0] && own[0].family) || "";
    drivers.push({
      binary: s.binary,
      label: s.label || (own[0] && own[0].name) || s.binary,
      family,
      key: familyKey(family),
      state,
      level: driverLevel(state),
      pids: Array.isArray(s.pids) ? s.pids : [],
      requested: !!s.requested,
      startedAt: s.startedAt || "",
      unknown: false,
      devices: own,
    });
  }

  // Devices with a known binary that no status entry claimed.
  const derived = new Map();
  devices.forEach((d, i) => {
    if (used.has(i) || !d.binary) return;
    used.add(i);
    if (!derived.has(d.binary)) derived.set(d.binary, []);
    derived.get(d.binary).push(d);
  });
  for (const [binary, own] of derived) {
    const cat = catalogEntry(catalog, binary);
    const family = (cat && cat.family) || own[0].family || "";
    drivers.push({
      binary,
      label: (cat && cat.label) || own[0].name || binary,
      family,
      key: familyKey(family),
      state: "running",
      level: driverLevel("running"),
      pids: [],
      requested: false,
      startedAt: "",
      unknown: false,
      devices: own,
    });
  }

  const orphans = devices.filter((d, i) => !used.has(i));
  if (orphans.length) {
    drivers.push({
      binary: "",
      label: "",
      family: "",
      key: "other",
      state: "unknown",
      level: driverLevel("unknown"),
      pids: [],
      requested: false,
      startedAt: "",
      unknown: true,
      devices: orphans,
    });
  }

  for (const d of drivers) d.devices.sort((a, b) => a.name.localeCompare(b.name));
  return drivers.sort(compareDrivers);
}

/**
 * Keeps the drivers of a status view that matter for the given families:
 * the driver family matches, or one of its devices does. Devices of the
 * unknown pseudo-driver are filtered one by one. null = no filter.
 */
export function filterStatusView(view, families) {
  if (!families) return view;
  const fam = new Set(families);
  const out = [];
  for (const d of view) {
    if (d.unknown) {
      const devices = d.devices.filter((x) => fam.has(x.family));
      if (devices.length) out.push({ ...d, devices });
    } else if (fam.has(d.family) || d.devices.some((x) => fam.has(x.family))) {
      out.push(d);
    }
  }
  return out;
}

/**
 * Counts for the summary line. `drivers` excludes the unknown
 * pseudo-driver. `problems` = real drivers in warn/error level plus
 * devices whose connection is in error.
 */
export function summarize(view) {
  const out = { drivers: 0, devices: 0, connected: 0, problems: 0 };
  for (const d of view || []) {
    if (!d.unknown) {
      out.drivers++;
      if (d.level === "warn" || d.level === "error") out.problems++;
    }
    for (const dev of d.devices) {
      out.devices++;
      if (dev.connection === "connected") out.connected++;
      if (dev.connection === "error") out.problems++;
    }
  }
  return out;
}

/**
 * binary -> driver state for every driver currently loaded, used by the
 * catalog to show "Loaded" instead of "Start". An "exited" driver is not
 * loaded (Start restarts it), even if indiactivedrivers still lists one
 * of its devices. Binaries seen only in indiactivedrivers count as
 * "running".
 */
export function loadedBinaries(driverStatus, activeDevices) {
  const out = new Map();
  // Exited wins even if a stale device of that binary is still listed.
  const exited = new Set();
  for (const s of Array.isArray(driverStatus) ? driverStatus : []) {
    if (!s || !s.binary) continue;
    if (s.state === "exited") exited.add(s.binary);
    else out.set(s.binary, s.state);
  }
  for (const d of Array.isArray(activeDevices) ? activeDevices : []) {
    if (d && d.binary && !out.has(d.binary) && !exited.has(d.binary)) out.set(d.binary, "running");
  }
  return out;
}

/**
 * Device choices for a device name field (setup wizard), from
 * indiactivedrivers filtered by family.
 *   names      devices registered on the bus (the real device names)
 *   connected  the ones among them that are connected
 *   pending    true when an entry of the family is not on the bus yet (a
 *              driver just started: its entry carries the catalog label,
 *              which is often not the real device name)
 * Entries without an onBus field (older server) count as on the bus.
 */
export function deviceChoices(activeDevices, families) {
  const names = [];
  const connected = [];
  let pending = false;
  for (const d of Array.isArray(activeDevices) ? activeDevices : []) {
    if (!d || (families && !families.includes(d.family))) continue;
    if (d.onBus === false) { pending = true; continue; }
    const n = deviceName(d);
    if (!n || names.includes(n)) continue;
    names.push(n);
    if (d.connection === "connected") connected.push(n);
  }
  return { names, connected, pending };
}

/**
 * Value a device name field should take.
 *   current   value stored now ("" if none)
 *   mode      how `current` was set: "auto" (by this function), "manual"
 *             (typed or cleared by the user) or "none"
 *   choices   result of deviceChoices()
 *   options   exclude: device names used by other fields, never auto-picked
 *             enabled: false while the field is hidden (no auto-pick)
 * Returns { value, mode }. Rules, in order:
 *   - a manual value is kept, also when empty;
 *   - nothing changes while the field is disabled;
 *   - an auto value whose device is still on the bus is kept, even while
 *     it reconnects;
 *   - the single connected device (not excluded) is picked;
 *   - an auto value whose device left the bus (renamed or stopped) is cleared.
 */
export function autoPickDevice(current, mode, choices, { exclude = [], enabled = true } = {}) {
  if (mode === "manual") return { value: current || "", mode };
  if (!enabled) return { value: current || "", mode };
  if (current && mode === "auto" && choices.names.includes(current)) return { value: current, mode };
  const candidates = choices.connected.filter((n) => !exclude.includes(n));
  if (candidates.length === 1) return { value: candidates[0], mode: "auto" };
  if (current && mode === "auto") return { value: "", mode: "none" };
  return { value: current || "", mode: current ? mode : "none" };
}

// Wizard role (equipments column) -> INDI DRIVER_INTERFACE name a device
// must expose to fill it (indiactivedrivers[].interfaces).
export const ROLE_INTERFACES = {
  camera: "ccd",
  guidecamera: "ccd",
  mount: "telescope",
  focuser: "focuser",
  filter: "filter",
  guidest4: "guider",
  gps: "gps",
};

/**
 * Device choices for a wizard role, same shape as deviceChoices().
 * A device fits when it exposes the role's interface (any device for a
 * role with none, like "accessory"). While its
 * interfaces are not known yet (driver info not received, or an older
 * server) its family must be in `families` instead.
 *   binaries  only devices of these driver binaries (null = any); a
 *             device without a known binary is kept
 *   families  fallback families (null = no fallback)
 */
export function roleChoices(activeDevices, { role, binaries = null, families = null } = {}) {
  const iface = ROLE_INTERFACES[role];
  const names = [];
  const connected = [];
  let pending = false;
  for (const d of Array.isArray(activeDevices) ? activeDevices : []) {
    if (!d) continue;
    const binary = deviceBinary(d);
    if (binaries && binary && !binaries.includes(binary)) continue;
    const interfaces = Array.isArray(d.interfaces) ? d.interfaces : [];
    // A role without an interface ("accessory") takes any device.
    const fits = !iface || (interfaces.length ? interfaces.includes(iface) : !!(families && families.includes(d.family)));
    if (d.onBus === false) {
      // A driver just started: its device is not on the bus yet.
      if (fits || binaries) pending = true;
      continue;
    }
    if (!fits) continue;
    const n = deviceName(d);
    if (!n || names.includes(n)) continue;
    names.push(n);
    if (d.connection === "connected") connected.push(n);
  }
  return { names, connected, pending };
}
