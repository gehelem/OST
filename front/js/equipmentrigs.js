// equipmentrigs.js - "Equipment rigs" panel of the GlobalDatastore screen.
//
// One card per distinct name of the GlobalDatastore "equipments" grid,
// grouping that rig's own rows - one row per device now (issue #368
// follow-up: a fixed one-column-per-role row could not describe two
// cameras sharing one mount/guide camera on the same rig):
//   - Start / Stop the rig: the server starts the indiserver if needed,
//     starts every driver of the rig and connects its devices (YE / YF).
//   - The status of the rig and of each device row (camera, mount, ...).
//
// A rig holds no optic: the same rig is used with several tubes, so the
// pairing of a rig with its optics belongs to a configuration
// (CONFIGURATIONSETUPS, issue #365), not to the equipments rows.
//
// Data: GlobalDatastore "equipments" property, controllerdata
// indiactivedrivers, indidriverstatus, activeequipment and indiserver.
// The data logic is in equipmentmodel.js. A card is re-rendered only when
// its own view changes.

import { el, icon, iconButton, levelDot } from "./dom.js";
import { t } from "./i18n.js";
import { rigViews, EQUIPMENT_ROLES } from "./equipmentmodel.js";
import { buildRoleEditor } from "./roleeditor.js";

const MODULE = "GlobalDatastore";

/**
 * Saves the GlobalDatastore profile, so grid edits (equipments, optics,
 * locations) are kept after a server restart. Uses the current profile
 * name, else "default" (the only profile the server creates for it).
 */
export function saveGlobalDatastore(client) {
  const mod = client.get(client.topics.module(MODULE));
  client.saveProfile(MODULE, (mod && mod.profile && mod.profile.name) || "default");
}

// Live equipments rows, freshly read every call rather than kept in a
// stale closure - every action below (add/edit/delete a device row) must
// act on whatever the grid holds right now, not what it held when this
// rig card last rendered.
function equipRows(client) {
  return ((client.get(client.topics.property(MODULE, "equipments")) || {}).rows) || [];
}

// Index of the row matching this exact (name, device, role) identity, or
// -1. Rows have no id of their own - identity is their own content, same
// as the rest of this file's "resolve against the live grid at call
// time" pattern (roleeditor.js's own device-name field works the same
// way, waiting for change/blur rather than racing a live update).
function findRowIndex(client, name, device, role) {
  return equipRows(client).findIndex((r) => r.name === name && r.device === device && r.role === role);
}

// Assigning a device to a role is an all-or-nothing action (pick a
// product, wait for its driver to expose the device, confirm the name) -
// a modal dialog keeps it from fighting the rig card's own layout for
// space while it is open, instead of expanding inline among the other
// roles.
// `original` is the (device, role) identity of the row being edited
// (null when adding a new one): captured once, on open, so a role or
// device change inside the dialog does not lose track of which grid row
// to update.
function openRoleDialog(client, equipName, original, exclude) {
  const scope = client.scope();
  // A pure local draft while the dialog is open - nothing touches the
  // grid until close(). buildDeviceNameField() runs its sync() once
  // right away on mount (and again on every role switch, since
  // renderEditor() remounts it), which can auto-pick the sole connected
  // device of a role/family synchronously: writing to the grid straight
  // from that would create/overwrite a row from the dialog just opening
  // or the role select merely changing, before the user actually chose
  // anything.
  let role = (original && original.role) || EQUIPMENT_ROLES[0].role;
  let device = (original && original.device) || "";

  function close() {
    if (device !== (original ? original.device : "") || role !== (original ? original.role : "")) {
      const idx = original ? findRowIndex(client, equipName, original.device, original.role) : -1;
      if (idx >= 0) {
        if (device) client.gridUpdate(MODULE, "equipments", idx, { name: equipName, device, role });
        else client.gridDelete(MODULE, "equipments", idx);
        saveGlobalDatastore(client);
      } else if (device) {
        client.gridCreate(MODULE, "equipments", { name: equipName, device, role });
        saveGlobalDatastore(client);
      }
    }
    document.removeEventListener("keydown", onKeydown);
    scope.dispose();
    overlay.remove();
  }
  function onKeydown(ev) { if (ev.key === "Escape") close(); }

  const roleSelect = el("select", { class: "field-input" });
  for (const er of EQUIPMENT_ROLES) roleSelect.appendChild(el("option", { value: er.role, text: t("equipment.role." + er.key) }));
  roleSelect.appendChild(el("option", { value: "driver", text: t("equipment.role.driver") }));
  roleSelect.value = role;

  const editorSlot = el("div");
  const body = el("div", { class: "role-editor-dialog-body" }, [roleSelect, editorSlot]);
  const dialog = el("div", { class: "dialog role-editor-dialog" }, [
    el("div", { class: "panel-header-row" }, [
      el("h3", { text: original ? t("equipment.editDeviceTitle") : t("equipment.addDeviceTitle") }),
      el("button", { class: "btn-icon", title: t("common.close"), onclick: close }, [icon("close")]),
    ]),
    body,
  ]);
  const overlay = el("div", { class: "dialog-overlay" }, [dialog]);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  document.addEventListener("keydown", onKeydown);

  function renderEditor() {
    editorSlot.innerHTML = "";
    if (role === "driver") {
      const input = el("input", { type: "text", class: "field-input", placeholder: t("equipment.driverPlaceholder"), value: device });
      input.addEventListener("change", () => { device = input.value.trim(); if (device) close(); });
      editorSlot.appendChild(input);
      return;
    }
    const er = EQUIPMENT_ROLES.find((e) => e.role === role);
    // mounting stays true for buildRoleEditor()'s own synchronous setup
    // below: buildDeviceNameField() runs sync() once right away on
    // mount, which can auto-pick the sole connected device of this
    // role/family before the user did anything - that pick must not
    // close the dialog. Flipped to false right after, so any LATER
    // set() - the user typing/choosing in the field, or clicking a
    // product in the picker above it, both still routed through this
    // same set() - closes the dialog once a device is actually picked.
    let mounting = true;
    buildRoleEditor(client, scope, editorSlot, {
      id: equipName + "-" + role + "-" + (original ? "edit" : "add"), role, family: er.family,
      get: () => device,
      set: (value) => { device = value || ""; if (!mounting && device) close(); },
      exclude,
    });
    mounting = false;
  }
  roleSelect.addEventListener("change", () => {
    role = roleSelect.value;
    device = "";
    renderEditor();
  });
  renderEditor();

  document.getElementById("dialog-root").appendChild(overlay);
}

// `onChange` (optional) fires with the current rigViews() array whenever
// it is recomputed - lets a caller show which rig is started without its
// own separate subscriptions (globaldatastore.js's own collapsed
// summary, issue #262 regroup).
export function buildEquipmentRigs(client, scope, { onChange } = {}) {
  const root = el("div", { class: "rig-panel" });
  root.appendChild(el("h3", { class: "indi-section-title", text: t("equipment.title") }));
  root.appendChild(el("p", { class: "muted small", text: t("equipment.intro") }));
  const managedHint = el("p", { class: "muted small hidden", text: t("equipment.notManaged") });
  root.appendChild(managedHint);
  const listEl = el("div", { class: "rig-list" });
  root.appendChild(listEl);
  const emptyEl = el("div", { class: "muted small indi-empty hidden", text: t("equipment.empty") });
  root.appendChild(emptyEl);

  // A bare name with no device row yet - renderRole()/rigView() both
  // skip an empty device, so this stays an "empty" rig until a real
  // device is added (addDeviceToRig() below then drops it).
  const addNameInput = el("input", { type: "text", class: "field-input", placeholder: t("equipment.addPlaceholder") });
  function addRig() {
    const name = addNameInput.value.trim();
    if (!name) return;
    client.gridCreate(MODULE, "equipments", { name, device: "", role: "" });
    saveGlobalDatastore(client);
    addNameInput.value = "";
  }
  addNameInput.addEventListener("keydown", (ev) => { if (ev.key === "Enter") addRig(); });
  root.appendChild(el("div", { class: "form-row" }, [addNameInput, el("button", { class: "btn btn-sm", onclick: addRig }, [icon("add", { small: true }), t("equipment.add")])]));

  // name -> { node, body, sig, rows: Map<"device\u0000role", entry> }
  const cards = new Map();

  // Names already used by this rig's other device rows (the mount
  // doubling as guidest4 is fine, same exception the wizard itself
  // makes), excluding the row currently being edited.
  function otherDeviceNames(equipName, excludeIdentity) {
    return equipRows(client)
      .filter((r) => r.name === equipName && r.role !== "guidest4" && r.role !== "driver")
      .filter((r) => !excludeIdentity || r.device !== excludeIdentity.device || r.role !== excludeIdentity.role)
      .map((r) => r.device).filter(Boolean);
  }

  // A <details> rather than a plain div - collapsed by default, its
  // <summary> (the existing head row: status dot, name, started badge,
  // state text, start/stop actions) still says everything that matters
  // without opening it; only the per-device breakdown is behind the fold.
  function newCard() {
    const summary = el("summary", { class: "rig-head" });
    const body = el("div", { class: "rig-body" });
    const node = el("details", { class: "rig-card" }, [summary, body]);
    return { node, summary, body, sig: null, rows: new Map() };
  }

  function stateText(v) {
    return t("equipment.state." + v.state, { connected: String(v.connected), total: String(v.total) });
  }

  // One device row: the live status line, a pencil opening the same
  // device picker the wizard uses in a modal (issue #262 equipment-screen
  // regroup), a trash can removing just this row.
  function renderDeviceRow(card, equipName, r) {
    const key = r.device + "\u0000" + r.role;
    let entry = card.rows.get(key);
    if (!entry) {
      entry = { node: el("div", { class: "rig-role" }), sig: null };
      card.rows.set(key, entry);
    }
    const sig = JSON.stringify(r);
    if (sig === entry.sig) return entry.node;
    entry.sig = sig;

    const identity = { device: r.device, role: r.role };
    // One actions cell, not two - .rig-roles' grid-template-columns has a
    // single max-content track for row-end actions (inherited from the
    // original single-pencil layout); two separate icon cells there
    // desynced every row by one column, scrambling the whole grid.
    const actions = el("span", { class: "rig-role-actions" }, [
      iconButton("edit", t("common.editProperty"), () => openRoleDialog(client, equipName, identity, () => otherDeviceNames(equipName, identity))),
      iconButton("delete", t("equipment.deleteDeviceHint"), () => {
        if (!confirm(t("equipment.deleteDeviceConfirm", { device: r.device }))) return;
        const idx = findRowIndex(client, equipName, r.device, r.role);
        if (idx >= 0) { client.gridDelete(MODULE, "equipments", idx); saveGlobalDatastore(client); }
      }, { danger: true }),
    ]);
    entry.node.replaceChildren(
      el("span", { class: "rig-role-name small muted", text: t("equipment.role." + r.role) }),
      el("span", { class: "rig-role-device", text: r.device, title: r.device }),
      el("span", { class: "rig-role-state small" }, [levelDot(r.level, ""), el("span", { class: "indi-conn level-" + r.level, text: t("equipment.device." + r.state) })]),
      el("span", { class: "mono small muted rig-role-binary", text: r.binary || "" }),
      actions,
    );
    return entry.node;
  }

  function renderBody(card, v, managed) {
    // Buttons live inside <summary> (the head row) - stop their click
    // from also toggling the <details> open/closed, same preventDefault
    // trick buildConfigurationsPanel() already uses for its own
    // per-row buttons.
    const act = (fn) => (ev) => { ev.preventDefault(); fn(); };
    card.node.className = "rig-card level-" + v.level + (v.active ? " active" : "");
    const actions = el("div", { class: "rig-actions" });
    const startLabel = v.active ? t("equipment.startAgain") : t("equipment.start");
    actions.appendChild(el("button", {
      class: "btn btn-sm" + (v.active ? "" : " btn-primary"), title: t("equipment.startHint"),
      disabled: v.state === "empty", onclick: act(() => client.indiStartEquipment(v.name)),
    }, [icon("play_arrow", { small: true }), startLabel]));
    if (v.active || v.connected > 0) {
      actions.appendChild(el("button", {
        class: "btn btn-sm", title: managed ? t("equipment.stopHint") : t("equipment.stopHintNotManaged"),
        onclick: act(() => client.indiStopEquipment(v.name)),
      }, [icon("stop", { small: true }), t("equipment.stop")]));
    }

    // Resolved at click time against the live rows, not the index at
    // render time (same reasoning as findRowIndex() above) - deleting
    // stays correct even if another row was added/removed/reordered
    // since this card last rendered.
    const deleteBtn = iconButton("delete", t("equipment.deleteHint"), act(() => {
      if (!confirm(t("equipment.deleteConfirm", { name: v.name }))) return;
      const rows = equipRows(client);
      for (let i = rows.length - 1; i >= 0; i--) if (rows[i].name === v.name) client.gridDelete(MODULE, "equipments", i);
      saveGlobalDatastore(client);
    }), { danger: true });

    card.summary.replaceChildren(...[
      levelDot(v.level, stateText(v)),
      el("span", { class: "rig-name", text: v.name, title: v.name }),
      v.active ? el("span", { class: "indi-badge small", text: t("equipment.started") }) : null,
      el("span", { class: "indi-state small level-" + v.level, text: stateText(v) }),
      el("span", { class: "spacer" }),
      actions,
      deleteBtn,
    ].filter(Boolean));

    const roles = el("div", { class: "rig-roles" });
    const seenRows = new Set();
    for (const r of v.roles) {
      seenRows.add(r.device + "\u0000" + r.role);
      roles.appendChild(renderDeviceRow(card, v.name, r));
    }
    for (const [key, entry] of card.rows) if (!seenRows.has(key)) { entry.node.remove(); card.rows.delete(key); }

    const addDeviceBtn = el("button", {
      class: "btn btn-sm", onclick: act(() => openRoleDialog(client, v.name, null, () => otherDeviceNames(v.name, null))),
    }, [icon("add", { small: true }), t("equipment.addDevice")]);

    const hints = [];
    if (v.drivers.length) hints.push(el("div", { class: "muted small", text: t("equipment.driversLabel", { drivers: v.drivers.join(", ") }) }));
    if (v.unresolved.length) hints.push(el("div", { class: "indi-hint small level-error", text: t("equipment.unresolvedHint", { devices: v.unresolved.join(", ") }) }));
    if (v.failedDrivers.length) hints.push(el("div", { class: "indi-hint small level-error", text: t("equipment.failedHint", { drivers: v.failedDrivers.join(", ") }) }));

    card.body.replaceChildren(roles, el("div", { class: "form-row" }, [addDeviceBtn]), ...hints);
  }

  function render() {
    const rows = equipRows(client);
    const managed = client.controllerData("indiserver") !== "N";
    managedHint.classList.toggle("hidden", managed);
    const views = rigViews(rows, client.controllerData("indiactivedrivers"), client.controllerData("indidriverstatus"),
      client.controllerData("activeequipment"));

    const seen = new Set();
    let i = 0;
    for (const v of views) {
      if (seen.has(v.name)) continue; // duplicate rig names: first one wins
      seen.add(v.name);
      let card = cards.get(v.name);
      if (!card) { card = newCard(); cards.set(v.name, card); }
      // Keep the DOM order equal to the grid order; unchanged nodes stay.
      const at = listEl.children[i++];
      if (at !== card.node) listEl.insertBefore(card.node, at || null);
      const sig = JSON.stringify([v, managed]);
      if (sig !== card.sig) { card.sig = sig; renderBody(card, v, managed); }
    }
    for (const [name, card] of cards) {
      if (!seen.has(name)) { card.node.remove(); cards.delete(name); }
    }
    emptyEl.classList.toggle("hidden", views.length > 0);
    if (onChange) onChange(views);
  }

  scope.subscribe(client.topics.property(MODULE, "equipments"), render);
  scope.subscribe(client.topics.controllerData("indiactivedrivers"), render);
  scope.subscribe(client.topics.controllerData("indidriverstatus"), render);
  scope.subscribe(client.topics.controllerData("activeequipment"), render);
  // subscribe() calls render() right away.
  scope.subscribe(client.topics.controllerData("indiserver"), render);
  return root;
}
