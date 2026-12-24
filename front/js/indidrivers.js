// indidrivers.js - shared INDI driver widgets, used by the INDI panel
// (views.js buildIndiPanel) and the setup wizard device steps (wizard.js).
//
// buildDriverStatus(): "Loaded drivers" - which device is loaded by which
//   driver, the health of each driver process and of each device
//   connection, with the actions that make sense for each state.
// buildDriverCatalog(): "Available drivers" - the whole driver catalog as
//   one flat list, browsable without typing, with a filter box and one
//   chip per device type.
//
// Data comes from controllerdata (indidrivers, indiactivedrivers,
// indidriverstatus, indiserver); the data logic lives in indimodel.js.
// Both widgets only touch their own nodes when that data changes, and the
// catalog filter input is created once and never rebuilt.

import { el, icon, iconButton, levelDot } from "./dom.js";
import { t } from "./i18n.js";
import {
  familyKey, groupCatalog, driverLevel, buildStatusView, filterStatusView, summarize, loadedBinaries,
  DRIVER_STATES, isInstalled,
} from "./indimodel.js";


// DRIVER_INFO.DRIVER_INTERFACE names the server can send (indiactivedrivers[].interfaces).
const INTERFACES = new Set([
  "telescope", "ccd", "guider", "focuser", "filter", "dome", "gps", "weather", "ao", "dustcap",
  "lightbox", "detector", "rotator", "spectrograph", "correlator", "aux", "output", "input", "power",
]);

// States that get a one-line explanation under the driver name.
const STATE_HINTS = new Set(["starting", "nodevice", "duplicate", "exited", "unknown"]);


// Known device types get a translated name; other INDI groups keep their own name.
export function familyLabel(family) {
  const key = familyKey(family);
  if (key === "other") return family || t("indi.family.other");
  return t("indi.family." + key);
}

function interfaceLabel(name) {
  return INTERFACES.has(name) ? t("indi.iface." + name) : name;
}

function driverStateLabel(state) {
  return t("indi.state." + (DRIVER_STATES.includes(state) ? state : "unknown"));
}

function formatTime(iso) {
  const d = new Date(iso);
  return isNaN(d.getTime()) ? "" : d.toLocaleTimeString();
}

/**
 * "Loaded drivers" list. Options:
 *   families  INDI family names to show (null = all), e.g. ["CCDs"] in the wizard
 *   compact   hides PIDs and versions (wizard)
 *   managed   force the "OST manages the INDI server" flag; by default it is
 *             controllerdata.indiserver !== "N". Reload/Stop/Restart need it.
 *   onChange  called with the status view after each re-render
 * Returns the root node. Subscriptions go through `scope`.
 */
export function buildDriverStatus(client, scope, { families = null, compact = false, managed, onChange } = {}) {
  const root = el("div", { class: "indi-status" + (compact ? " compact" : "") });
  // Only shown when something is wrong: in the normal case the counts
  // just repeat what the list already shows.
  const summaryEl = el("div", { class: "indi-summary small hidden" });
  const listEl = el("div", { class: "indi-driver-list" });
  const emptyEl = el("div", { class: "muted small indi-empty hidden", text: t("indi.noDriverLoaded") });
  root.appendChild(summaryEl);
  root.appendChild(listEl);
  root.appendChild(emptyEl);
  let lastSig = null;
  // Driver key (binary, or "" for the unknown-driver group) -> { node, sig }.
  // Only the drivers whose own data changed get a new node, so a click on
  // another driver's button is not lost in a rebuild.
  const nodes = new Map();
  // Drivers whose details block the user opened, by the same key. Kept
  // across rebuilds of their node.
  const openDetails = new Set();

  function isManaged() {
    return managed !== undefined ? !!managed : client.controllerData("indiserver") !== "N";
  }

  function render() {
    const view = filterStatusView(
      buildStatusView(client.controllerData("indidriverstatus"), client.controllerData("indiactivedrivers"), client.controllerData("indidrivers")),
      families,
    );
    const mgd = isManaged();
    // indiactivedrivers is pushed on every system watch tick even when
    // nothing changed: skip the DOM work if the result is the same.
    const sig = JSON.stringify([view, mgd]);
    if (sig === lastSig) return;
    lastSig = sig;

    emptyEl.classList.toggle("hidden", view.length > 0);
    const problems = view.length ? summarize(view).problems : 0;
    summaryEl.classList.toggle("hidden", problems === 0);
    summaryEl.textContent = problems ? t("indi.summaryProblems", { problems: String(problems) }) : "";

    const seen = new Set();
    view.forEach((d, i) => {
      const key = d.unknown ? "" : d.binary;
      seen.add(key);
      const sig = JSON.stringify([d, mgd]);
      let entry = nodes.get(key);
      if (!entry || entry.sig !== sig) {
        const node = driverNode(d, mgd, key);
        if (entry) entry.node.replaceWith(node);
        entry = { node, sig };
        nodes.set(key, entry);
      }
      // Keep the DOM order equal to the view order.
      const at = listEl.children[i];
      if (at !== entry.node) listEl.insertBefore(entry.node, at || null);
    });
    for (const [key, entry] of nodes) {
      if (!seen.has(key)) { entry.node.remove(); nodes.delete(key); }
    }
    if (onChange) onChange(view);
  }

  // One line per driver (dot, name, state, actions) and one per device
  // (dot, name, connection, Connect/Disconnect). Problem hints stay
  // visible; binary, PID, version, interfaces and device messages are in
  // a details block behind the chevron.
  function driverNode(d, mgd, key) {
    const stateText = driverStateLabel(d.state);
    const actions = el("div", { class: "icon-btn-row" });
    if (!d.unknown) {
      if (d.state === "exited") {
        if (mgd) actions.appendChild(iconButton("replay", t("indi.restart"), () => client.indiLoadDriver(d.binary)));
        // YS on an exited driver only clears it from the list.
        actions.appendChild(iconButton("close", t("indi.dismiss"), () => client.indiStopDriver(d.binary)));
      } else if (mgd) {
        actions.appendChild(iconButton("refresh", t("views.reload"), () => client.indiReloadDriver(d.binary)));
        actions.appendChild(iconButton("stop", t("views.stop"), () => client.indiStopDriver(d.binary), { danger: true }));
      }
    }

    const details = detailsNode(d);
    let toggle = null;
    if (details) {
      toggle = iconButton("expand_more", "", () => setOpen(!openDetails.has(key)));
      toggle.classList.add("indi-details-toggle");
      actions.appendChild(toggle);
    }

    const node = el("div", { class: "indi-driver level-" + d.level }, [
      el("div", { class: "indi-driver-head" }, [
        levelDot(d.level, stateText),
        el("span", { class: "indi-driver-name", text: d.unknown ? t("indi.unknownDriver") : d.label, title: d.label }),
        el("span", { class: "indi-state small level-" + d.level, text: stateText }),
        el("span", { class: "spacer" }),
        actions,
      ]),
      STATE_HINTS.has(d.state) ? el("div", { class: "indi-hint small level-" + d.level, text: t("indi.stateHint." + d.state) }) : null,
    ]);
    if (d.devices.length) {
      const devList = el("div", { class: "indi-device-list" });
      for (const dev of d.devices) devList.appendChild(deviceNode(dev, d));
      node.appendChild(devList);
    }
    if (details) node.appendChild(details);

    function setOpen(open) {
      if (open) openDetails.add(key); else openDetails.delete(key);
      node.classList.toggle("open", open);
      details.classList.toggle("hidden", !open);
      toggle.title = t(open ? "indi.hideDetails" : "indi.showDetails");
      toggle.setAttribute("aria-expanded", String(open));
    }
    if (details) setOpen(openDetails.has(key));
    return node;
  }

  // Binary / PID / version, then each device's interfaces and last
  // message. Null when there is nothing to show.
  function detailsNode(d) {
    const meta = [];
    if (d.binary) meta.push(el("span", { class: "mono", text: d.binary }));
    if (!compact && d.pids.length) meta.push(el("span", { class: "mono", text: "PID " + d.pids.join(", ") }));
    if (!compact) {
      const version = (d.devices.find((x) => x.driverVersion) || {}).driverVersion;
      if (version) meta.push(el("span", { text: "v" + version }));
    }
    const rows = [];
    for (const dev of d.devices) {
      if (!dev.interfaces.length && !dev.message) continue;
      const time = dev.message ? formatTime(dev.messageTime) : "";
      rows.push(el("div", { class: "indi-details-device" }, [
        d.devices.length > 1 ? el("span", { class: "indi-details-devname", text: dev.name }) : null,
        dev.interfaces.length
          ? el("span", { class: "indi-chips" }, dev.interfaces.map((i) => el("span", { class: "indi-chip", text: interfaceLabel(i) })))
          : null,
        dev.message
          ? el("span", { class: "indi-device-msg muted", text: (time ? time + " · " : "") + dev.message, title: dev.message })
          : null,
      ]));
    }
    if (!meta.length && !rows.length) return null;
    return el("div", { class: "indi-driver-details small hidden" }, [
      meta.length ? el("div", { class: "indi-driver-meta muted" }, meta) : null,
      ...rows,
    ]);
  }

  function deviceNode(dev, driver) {
    const connText = t("indi.conn." + dev.connection);
    // YC/YD act on every device of a binary: say so when there are several.
    const binary = dev.binary || driver.binary;
    const shared = driver.devices.length > 1 ? t("indi.appliesToAllDevices", { binary }) : undefined;
    const connectBtn = () => el("button", { class: "btn btn-sm", disabled: !binary, title: shared, onclick: () => client.indiConnectDriver(binary) }, [icon("link", { small: true }), t("views.connect")]);
    const disconnectBtn = () => el("button", { class: "btn btn-sm", disabled: !binary, title: shared, onclick: () => client.indiDisconnectDriver(binary) }, [icon("link_off", { small: true }), t("views.disconnect")]);
    // "unknown" = old server without the connection field: state is not
    // known, so offer both actions.
    let btns;
    if (dev.connection === "unknown") btns = [connectBtn(), disconnectBtn()];
    else if (dev.connection === "connected" || dev.connection === "connecting") btns = [disconnectBtn()];
    else btns = [connectBtn()];

    return el("div", { class: "indi-device" }, [
      el("div", { class: "indi-device-head" }, [
        levelDot(dev.level, connText),
        el("span", { class: "indi-device-name", text: dev.name, title: dev.name }),
        el("span", { class: "indi-conn small level-" + dev.level, text: connText }),
        el("span", { class: "spacer" }),
        ...btns,
      ]),
    ]);
  }

  scope.subscribe(client.topics.controllerData("indidriverstatus"), render);
  scope.subscribe(client.topics.controllerData("indiactivedrivers"), render);
  scope.subscribe(client.topics.controllerData("indiserver"), render);
  scope.subscribe(client.topics.controllerData("indidrivers"), render);
  return root;
}

/**
 * "Available drivers" list: a filter box, one chip per device type and
 * one flat list (each type starts with a small label). Options:
 *   families  INDI family names to show (null = all). With exactly one
 *             family there are no chips and no type labels (wizard).
 *   compact   denser layout (wizard)
 *   maxRows   show at most this many matching drivers, with a "Show N
 *             more" / "Show less" toggle for the rest (null = no limit)
 * Returns the root node. Subscriptions go through `scope`.
 */
export function buildDriverCatalog(client, scope, { families = null, compact = false, maxRows = null } = {}) {
  const singleFamily = !!families && families.length === 1;
  const root = el("div", { class: "indi-catalog" + (compact ? " compact" : "") });
  const filterInput = el("input", {
    type: "search", class: "field-input indi-catalog-filter",
    placeholder: t("indi.filterPlaceholder"), "aria-label": t("indi.filterPlaceholder"),
  });
  const notInstalledBox = el("input", { type: "checkbox" });
  const notInstalledText = el("span");
  const notInstalledLabel = el("label", { class: "indi-catalog-toggle small muted hidden" }, [notInstalledBox, notInstalledText]);
  const hintEl = el("div", { class: "indi-hint small muted hidden" });
  const chipsEl = el("div", { class: "indi-catalog-chips" + (singleFamily ? " hidden" : "") });
  const listEl = el("div", { class: "indi-catalog-list" });
  const emptyEl = el("div", { class: "small muted indi-catalog-empty hidden" });
  let showAll = false;
  const moreBtn = el("button", {
    type: "button", class: "btn-link small indi-catalog-more hidden",
    onclick: () => { showAll = !showAll; applyFilter(); },
  });
  root.appendChild(el("div", { class: "indi-catalog-tools" }, [filterInput, notInstalledLabel]));
  root.appendChild(hintEl);
  root.appendChild(chipsEl);
  root.appendChild(listEl);
  root.appendChild(moreBtn);
  root.appendChild(emptyEl);

  let drivers = [];
  let familyHeads = new Map();  // family -> type label node in the list
  let chips = new Map();        // family (null = all) -> { btn, countEl }
  let rowByDriver = new Map();  // catalog entry -> row node
  let rowsByBinary = new Map(); // binary -> [{ driver, action }]
  let selected = null;          // family of the active chip, null = all
  let lastStateSig = null;
  let lastCatalogSig = null;

  // Rows and chips are built once per indidrivers change; filtering only
  // hides them.
  function build(list) {
    const sig = JSON.stringify(list || []);
    if (sig === lastCatalogSig) return;
    lastCatalogSig = sig;
    drivers = Array.isArray(list) ? list : [];
    listEl.innerHTML = "";
    chipsEl.innerHTML = "";
    familyHeads = new Map();
    chips = new Map();
    rowByDriver = new Map();
    rowsByBinary = new Map();
    const { groups } = groupCatalog(drivers, { families, showNotInstalled: true });
    chipsEl.appendChild(chip(null, t("indi.allFamilies")));
    for (const g of groups) {
      const head = el("div", { class: "indi-catalog-family", text: familyLabel(g.family) });
      listEl.appendChild(head);
      familyHeads.set(g.family, head);
      for (const d of g.drivers) listEl.appendChild(driverRow(d));
      chipsEl.appendChild(chip(g.family, familyLabel(g.family)));
    }
    if (!familyHeads.has(selected)) selected = null;
    lastStateSig = null;
    applyFilter();
    updateStates();
  }

  function chip(family, label) {
    const countEl = el("span", { class: "indi-chip-count" });
    const btn = el("button", {
      type: "button", class: "btn btn-sm toggle-btn",
      onclick: () => { selected = family; applyFilter(); },
    }, [label, countEl]);
    chips.set(family, { btn, countEl });
    return btn;
  }

  function driverRow(d) {
    const action = el("span", { class: "indi-catalog-action" });
    const installed = isInstalled(d);
    const row = el("div", { class: "indi-catalog-row" + (installed ? "" : " not-installed"), title: d.version ? `${d.binary} ${d.version}` : d.binary }, [
      el("div", { class: "indi-catalog-text" }, [
        el("span", { class: "indi-catalog-label", text: d.label || d.binary }),
        d.manufacturer ? el("span", { class: "small muted", text: d.manufacturer }) : null,
      ]),
      action,
    ]);
    rowByDriver.set(d, row);
    if (!rowsByBinary.has(d.binary)) rowsByBinary.set(d.binary, []);
    rowsByBinary.get(d.binary).push({ driver: d, action });
    return row;
  }

  function applyFilter() {
    const query = filterInput.value.trim();
    // Counts per type ignore the active chip, so each chip says how many
    // drivers match the filter in its type.
    const res = groupCatalog(drivers, { query, families, showNotInstalled: notInstalledBox.checked });
    const counts = new Map(res.groups.map((g) => [g.family, g.drivers.length]));
    const visible = new Set();
    for (const g of res.groups) {
      if (selected === null || g.family === selected) for (const d of g.drivers) visible.add(d);
    }
    // Rows are in list order, so the first maxRows visible ones stay.
    const limit = maxRows && !showAll ? maxRows : Infinity;
    let shown = 0;
    for (const [d, row] of rowByDriver) {
      const show = visible.has(d) && shown < limit;
      if (show) shown++;
      row.classList.toggle("hidden", !show);
    }
    // "Show N more" while capped, "Show less" once expanded; no link when
    // everything fits under the cap anyway.
    const hiddenCount = visible.size - shown;
    const canCollapse = showAll && maxRows && visible.size > maxRows;
    moreBtn.textContent = hiddenCount > 0 ? t("indi.showMore", { count: String(hiddenCount) }) : canCollapse ? t("indi.showLess") : "";
    moreBtn.classList.toggle("hidden", hiddenCount <= 0 && !canCollapse);
    for (const [family, head] of familyHeads) {
      head.classList.toggle("hidden", singleFamily || selected !== null || !counts.get(family));
    }
    for (const [family, c] of chips) {
      const n = family === null ? res.total : counts.get(family) || 0;
      c.countEl.textContent = String(n);
      c.btn.classList.toggle("active", family === selected);
      c.btn.classList.toggle("hidden", family !== null && family !== selected && n === 0);
    }

    notInstalledText.textContent = t("indi.showNotInstalled", { count: String(res.notInstalled) });
    notInstalledLabel.classList.toggle("hidden", res.notInstalled === 0 && !notInstalledBox.checked);

    let empty = "";
    if (!drivers.length) empty = t("indi.catalogEmpty");
    else if (!familyHeads.size) empty = t("indi.noDriverOfType");
    else if (!visible.size) empty = t("indi.noMatch");
    emptyEl.textContent = empty;
    emptyEl.classList.toggle("hidden", !empty);
    listEl.classList.toggle("hidden", !visible.size);
  }

  // Start button / Loaded badge / Not installed badge on each row.
  function updateStates() {
    const indiserver = client.controllerData("indiserver");
    const loaded = loadedBinaries(client.controllerData("indidriverstatus"), client.controllerData("indiactivedrivers"));
    const sig = JSON.stringify([indiserver, [...loaded]]);
    if (sig === lastStateSig) return;
    lastStateSig = sig;

    let hint = "";
    if (indiserver === "N") hint = t("indi.startDisabledExternal");
    else if (indiserver !== "U") hint = t("indi.startDisabledStopped");
    hintEl.textContent = hint;
    hintEl.classList.toggle("hidden", !hint);

    for (const [binary, entries] of rowsByBinary) {
      const state = loaded.get(binary);
      for (const { driver, action } of entries) {
        action.innerHTML = "";
        if (state) {
          action.appendChild(el("span", { class: "indi-badge level-" + driverLevel(state), title: driverStateLabel(state) }, [
            levelDot(driverLevel(state)), t("indi.loaded"),
          ]));
        } else if (driver.installed === false) {
          action.appendChild(el("span", { class: "indi-badge", text: t("indi.notInstalled") }));
        } else {
          action.appendChild(el("button", {
            class: "btn btn-sm",
            disabled: !!hint,
            title: hint || undefined,
            onclick: () => client.indiLoadDriver(binary),
          }, [icon("play_arrow", { small: true }), t("views.start")]));
        }
      }
    }
  }

  filterInput.addEventListener("input", applyFilter);
  notInstalledBox.addEventListener("change", applyFilter);
  scope.subscribe(client.topics.controllerData("indidrivers"), build);
  scope.subscribe(client.topics.controllerData("indidriverstatus"), updateStates);
  scope.subscribe(client.topics.controllerData("indiactivedrivers"), updateStates);
  scope.subscribe(client.topics.controllerData("indiserver"), updateStates);
  return root;
}

/**
 * "Add driver" dialog: the whole catalog (buildDriverCatalog) in a modal,
 * so the INDI tab itself only shows the server and the loaded drivers.
 * Its subscriptions live in their own scope, dropped on close.
 */
export function openDriverCatalogDialog(client) {
  const scope = client.scope();
  const overlay = el("div", { class: "dialog-overlay" });
  function close() {
    scope.dispose();
    document.removeEventListener("keydown", onKey);
    overlay.remove();
  }
  function onKey(ev) { if (ev.key === "Escape") close(); }
  const catalog = buildDriverCatalog(client, scope);
  const dialog = el("div", { class: "dialog indi-catalog-dialog", role: "dialog", "aria-label": t("indi.availableDrivers") }, [
    el("div", { class: "dialog-header" }, [
      el("h3", { text: t("indi.availableDrivers") }),
      iconButton("close", t("common.close"), close),
    ]),
    catalog,
  ]);
  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  document.addEventListener("keydown", onKey);
  document.getElementById("dialog-root").appendChild(overlay);
  const filter = catalog.querySelector(".indi-catalog-filter");
  if (filter) filter.focus();
}
