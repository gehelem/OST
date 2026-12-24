// js/devicepicker.js - device picker of the setup wizard: the user picks
// a product ("ZWO ASI camera", "ZWO AM5 mount"), the picker starts the
// INDI drivers behind it and says in plain words what happens. The data
// logic lives in devicemodel.js (catalog join, search, status).
//
// Two modes:
//   list    search field, "Detect plugged-in devices" button, devices
//           already running first, then the catalog grouped by brand
//   picked  the picked device, the connection question when its
//           connections start different drivers, one status line
//
// Everything that starts something is driven by the status, so going
// Back and Next again neither starts a driver twice nor forgets to:
//   INDI server down  -> YA once
//   driver not loaded -> YL once per picker (Retry starts it again)

import { el, icon } from "./dom.js";
import { t } from "./i18n.js";
import { DEVICE_CATALOG } from "./devicecatalog.js";
import {
  buildDeviceCatalog, searchDevices, deviceTitle, deviceConnection, distinctConnections,
  deviceBinaries, liveModelName, pickStatus, runningDevices,
} from "./devicemodel.js";
import { loadedBinaries, deviceName, deviceBinary } from "./indimodel.js";

const MAX_ROWS = 6;
// A start the server ignored (e.g. a second mdpd driver while another one
// still waits for its device) leaves the status "idle": Retry shows after
// this delay.
const START_TIMEOUT_MS = 10000;
// Drivers that load within this delay after Detect count as started by it.
const DETECT_WINDOW_MS = 30000;
let pickerCount = 0; // unique radio group names

const STATUS_LEVEL = {
  external: "idle", server: "busy", idle: "busy", connecting: "busy",
  found: "ok", notfound: "warn", failed: "error", offline: "warn", shared: "busy",
};

/**
 * Options:
 *   role       wizard role (devicemodel roles)
 *   picked     { get, set } of the pick: { id, connection, binaries } or
 *              null; binaries are those of the connection (empty while
 *              no connection is chosen)
 *   onStarted  called with the binaries this picker started (YL, or
 *              found running after a detect it asked for)
 *   onChange   called after the pick changed
 *   exclude    device names used by other roles: not reported as found,
 *              and their driver is never restarted by Retry (a guide
 *              camera on the same driver as the main camera)
 *   families   fallback families while device interfaces are unknown
 * Returns { node, binaries } where binaries() gives the drivers of the
 * picked device and connection, or null while nothing is picked.
 */
export function buildDevicePicker(client, scope, { role, picked, onStarted = () => {}, onChange = () => {}, exclude = () => [], families = null, onPickedChange = () => {} }) {
  const root = el("div", { class: "device-picker" });
  const radioName = `device-conn-${++pickerCount}`;

  // ---- list mode
  const search = el("input", {
    type: "search", class: "field-input device-picker-search",
    placeholder: t("wizard.picker.search"), "aria-label": t("wizard.picker.search"),
  });
  const detectBtn = el("button", { type: "button", class: "btn btn-sm", onclick: detect }, [icon("usb", { small: true }), t("wizard.picker.detect")]);
  const detectMsg = el("div", { class: "small muted hidden", text: t("wizard.picker.detecting") });
  const listEl = el("div", { class: "device-picker-list" });
  let showAll = false;
  const moreBtn = el("button", { type: "button", class: "btn-link small hidden", onclick: () => { showAll = !showAll; renderList(true); } });
  const emptyEl = el("div", { class: "small muted hidden", text: t("wizard.picker.noMatch") });
  const listMode = el("div", { class: "device-picker-browse" }, [
    el("div", { class: "device-picker-tools" }, [search, detectBtn]),
    detectMsg, listEl, moreBtn, emptyEl,
  ]);

  // ---- picked mode
  const titleEl = el("span", { class: "device-picked-title" });
  const changeBtn = el("button", { type: "button", class: "btn-link small", text: t("wizard.picker.change"), onclick: unpick });
  const connSlot = el("div", { class: "device-picked-connections hidden" });
  const statusText = el("span");
  const retryBtn = el("button", { type: "button", class: "btn btn-sm hidden", text: t("wizard.status.retry"), onclick: retry });
  const statusEl = el("div", { class: "indi-hint device-status small" }, [statusText, retryBtn]);
  const pickedMode = el("div", { class: "device-picked hidden" }, [
    el("div", { class: "device-picked-head" }, [icon("check_circle", { small: true }), titleEl, changeBtn]),
    connSlot, statusEl,
  ]);

  root.appendChild(listMode);
  root.appendChild(pickedMode);

  let devices = [];
  let catalogSig = null;
  let listSig = null;
  let serverAsked = false;   // YA sent by this picker
  let startAsked = false;    // YL sent for the current pick
  let startAskedAt = 0;
  let lastState = null;
  let detectBaseline = null; // binaries loaded when Detect was pressed
  let detectUntil = 0;
  let detectWaiting = false; // YX waits for the INDI server to be up

  const data = (key) => client.controllerData(key);

  function current() {
    const p = picked.get();
    if (!p) return null;
    const device = devices.find((d) => d.id === p.id);
    return device ? { device, connection: p.connection } : null;
  }

  function binaries() {
    const c = current();
    if (!c || !c.connection) return null;
    return deviceBinaries(c.device, c.connection);
  }

  function onCatalog(list) {
    const sig = JSON.stringify(list || []);
    if (sig === catalogSig) return;
    catalogSig = sig;
    devices = buildDeviceCatalog(DEVICE_CATALOG, list || []);
    render(true);
  }

  let lastPickedState = null;
  function render(force) {
    const c = current();
    if (!!c !== lastPickedState) { lastPickedState = !!c; onPickedChange(!!c); }
    listMode.classList.toggle("hidden", !!c);
    pickedMode.classList.toggle("hidden", !c);
    if (c) renderPicked(c);
    else renderList(force);
  }

  // ---- list mode rendering
  function deviceRow(d) {
    return el("button", { type: "button", class: "device-row", onclick: () => pick(d) }, [
      el("span", { class: "device-row-title", text: deviceTitle(d) }),
      d.installed ? null : el("span", { class: "indi-badge", text: t("indi.notInstalled") }),
    ]);
  }

  function renderList(force) {
    const query = search.value.trim();
    const running = query ? [] : runningDevices(devices, role, data("indidriverstatus"), data("indiactivedrivers"));
    const res = searchDevices(devices, { role, query });
    const sig = JSON.stringify([query, showAll, running.map((d) => d.id), res.total, devices.length]);
    if (!force && sig === listSig) return;
    listSig = sig;

    listEl.innerHTML = "";
    if (running.length) {
      listEl.appendChild(el("div", { class: "device-picker-brand", text: t("wizard.picker.running") }));
      for (const d of running) listEl.appendChild(deviceRow(d));
    }
    const limit = showAll ? Infinity : MAX_ROWS;
    let shown = 0;
    for (const g of res.groups) {
      if (shown >= limit) break;
      listEl.appendChild(el("div", { class: "device-picker-brand", text: g.brand || t("wizard.picker.otherBrand") }));
      for (const d of g.devices) {
        if (shown >= limit) break;
        listEl.appendChild(deviceRow(d));
        shown++;
      }
    }
    const hidden = res.total - shown;
    moreBtn.textContent = hidden > 0 ? t("indi.showMore", { count: String(hidden) }) : t("indi.showLess");
    moreBtn.classList.toggle("hidden", hidden <= 0 && !(showAll && res.total > MAX_ROWS));
    emptyEl.classList.toggle("hidden", res.total > 0 || running.length > 0 || !devices.length);
    detectBtn.disabled = data("indiserver") === "N";
  }

  // ---- picked mode rendering
  function renderPicked({ device, connection }) {
    titleEl.textContent = deviceTitle(device);
    const conns = distinctConnections(device);
    connSlot.innerHTML = "";
    connSlot.classList.toggle("hidden", conns.length < 2);
    if (conns.length > 1) {
      connSlot.appendChild(el("div", { class: "small", text: t("wizard.picker.connection") }));
      for (const c of conns) {
        const radio = el("input", { type: "radio", name: radioName });
        radio.checked = c.id === connection;
        radio.addEventListener("change", () => {
          picked.set({ id: device.id, connection: c.id, binaries: deviceBinaries(device, c.id) });
          startAsked = false;
          onChange();
          render();
        });
        connSlot.appendChild(el("label", { class: "wizard-select-row small" }, [radio, el("span", { text: connectionLabel(c) })]));
      }
    }
    updateStatus();
  }

  function connectionLabel(c) {
    const key = `wizard.picker.conn.${c.method || "default"}`;
    const label = t(key);
    return label === key ? c.labels.join(", ") : label;
  }

  function updateStatus() {
    if (detectWaiting && data("indiserver") === "U") { detectWaiting = false; client.indiStartAndScan(); }
    noteDetected();
    const c = current();
    if (!c) { renderList(false); return; }
    const bins = binaries();
    statusEl.classList.toggle("hidden", !bins);
    if (!bins) return;
    const indiserver = data("indiserver");
    const status = pickStatus({
      binaries: bins, role, indiserver, families, exclude: exclude(),
      driverStatus: data("indidriverstatus"), activeDevices: data("indiactivedrivers"),
    });
    lastState = status.state;

    if (status.state === "server" && !serverAsked) { serverAsked = true; client.indiStart(); }
    if (status.state === "idle" && !startAsked) startDrivers(bins);

    const labels = deviceConnection(c.device, c.connection).labels;
    const names = status.names.map((n) => liveModelName(n, labels)).join(", ");
    statusText.textContent = t(`wizard.status.${status.state}`, { name: names });
    statusEl.className = `indi-hint device-status small level-${STATUS_LEVEL[status.state] || "idle"}`;
    const stuck = status.state === "idle" && startAsked && Date.now() - startAskedAt >= START_TIMEOUT_MS;
    retryBtn.classList.toggle("hidden", !["notfound", "failed", "offline"].includes(status.state) && !stuck);
  }

  function startDrivers(bins) {
    startAsked = true;
    startAskedAt = Date.now();
    // Show Retry if nothing happened by then (the step may be gone).
    setTimeout(() => { if (root.isConnected) updateStatus(); }, START_TIMEOUT_MS + 100);
    const loaded = loadedBinaries(data("indidriverstatus"), data("indiactivedrivers"));
    const started = bins.filter((b) => !loaded.has(b));
    for (const b of started) client.indiLoadDriver(b);
    if (started.length) onStarted(started);
  }

  // ---- actions
  function pick(device) {
    const conns = distinctConnections(device);
    const connection = conns.length === 1 ? conns[0].id : null;
    picked.set({ id: device.id, connection, binaries: connection ? deviceBinaries(device, connection) : [] });
    startAsked = false;
    onChange();
    render();
  }

  function unpick() {
    picked.set(null);
    startAsked = false;
    onChange();
    render(true);
  }

  // offline: ask the drivers to connect again (YC). Otherwise start the
  // drivers that are not loaded and restart the others, except a driver
  // that also serves a device of another role (restarting it would drop
  // that device).
  function retry() {
    const bins = binaries() || [];
    if (lastState === "offline") {
      for (const b of bins) client.indiConnectDriver(b);
      return;
    }
    const loaded = loadedBinaries(data("indidriverstatus"), data("indiactivedrivers"));
    const used = new Set(exclude());
    const shared = new Set((data("indiactivedrivers") || [])
      .filter((d) => d && used.has(deviceName(d))).map(deviceBinary));
    const started = [];
    for (const b of bins) {
      if (!loaded.has(b)) { client.indiLoadDriver(b); started.push(b); }
      else if (!shared.has(b)) client.indiReloadDriver(b);
    }
    if (started.length) onStarted(started);
    startDrivers([]); // restart the Retry delay
  }

  // YX starts the drivers of the USB hardware the server recognizes
  // (Controller::startAndScan). What it started shows up under "Ready to
  // use"; the binaries loaded in the next DETECT_WINDOW_MS that were not
  // loaded before count as started here.
  function detect() {
    detectBaseline = new Set(loadedBinaries(data("indidriverstatus"), data("indiactivedrivers")).keys());
    detectUntil = Date.now() + DETECT_WINDOW_MS;
    if (data("indiserver") === "U") client.indiStartAndScan();
    else { detectWaiting = true; if (!serverAsked) { serverAsked = true; client.indiStart(); } }
    detectMsg.classList.remove("hidden");
  }

  function noteDetected() {
    if (!detectBaseline) return;
    if (Date.now() > detectUntil) { detectBaseline = null; return; }
    const loaded = loadedBinaries(data("indidriverstatus"), data("indiactivedrivers"));
    const fresh = [...loaded.keys()].filter((b) => !detectBaseline.has(b));
    fresh.forEach((b) => detectBaseline.add(b));
    if (fresh.length) onStarted(fresh);
  }

  search.addEventListener("input", () => { showAll = false; renderList(true); });
  scope.subscribe(client.topics.controllerData("indidrivers"), onCatalog);
  scope.subscribe(client.topics.controllerData("indidriverstatus"), updateStatus);
  scope.subscribe(client.topics.controllerData("indiactivedrivers"), updateStatus);
  scope.subscribe(client.topics.controllerData("indiserver"), updateStatus);
  return { node: root, binaries };
}
