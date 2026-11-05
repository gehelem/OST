// templates/globaldatastore.js — bespoke, DOCKED screen for
// GlobalDatastore (infos.template "globaldatastore", see
// src/globaldatastore.cpp): general backend-wide config (optics,
// equipment, locations), not a live instrument - reads better as a
// fixed settings-style block than as floating panels someone has to
// arrange, same DOCKED escape hatch as indipanel.js.
//
// Priority order: 1) INDI server & drivers, 2) modules & confs (incl. the
// setup wizard shortcut), 3) equipment/optics/locations (one tab, three
// short grids).

import { updateQuickNav, getQuickNavButton, renderProperty } from "../render.js";
import { buildIndiPanel, buildModulesConfPanel } from "../views.js";
import { el } from "../dom.js";
import { t } from "../i18n.js";

export const DOCKED = true;

// One tab per section, quicknav acting as the tab strip - same recipe as
// indipanel.js's own level1-group switcher, rather than every section
// stacked at once. `scope` is shared/kept alive for all of them regardless
// of which is currently shown, so switching tabs is instant (no
// resubscribe) and a hidden tab's own data still stays current in the
// background - cheap here, this is a handful of low-traffic sections, not
// indipanel's dozens-of-properties-per-device case.
export function mount(client, moduleName) {
  const root = el("div", { class: "globaldatastore-view panel" });
  const scope = client.scope();

  // Equipments/optics/locations are plain GlobalDatastore grid properties -
  // same default renderProperty() every other module's own "Other" panel
  // falls back to for a property with no bespoke rendering (header, grid
  // table, Add row/edit/delete included for free). renderProperty() tracks
  // its own subscription via its returned node's `_dispose` rather than
  // `scope` - collected separately below.
  const propertyDisposers = [];
  function propertyPanel(propName) {
    const node = renderProperty(client, "GlobalDatastore", propName);
    propertyDisposers.push(node._dispose);
    return node;
  }

  // Equipment, optics and locations share one tab - three short grids,
  // not worth a tab switch each.
  const configGridsNode = el("div", {}, [propertyPanel("equipments"), propertyPanel("optics"), propertyPanel("locations")]);

  const sections = [
    { id: "indi", label: "INDI", node: buildIndiPanel(client, scope) },
    { id: "modules", label: t("views.modulesPanelTitle"), node: buildModulesConfPanel(client, scope) },
    { id: "config-grids", label: `${t("wizard.step.equipment")}, ${t("wizard.step.optics")} & ${t("wizard.step.location")}`, node: configGridsNode },
  ];
  for (const s of sections) { s.node.classList.remove("panel"); s.node.classList.add("hidden"); root.appendChild(s.node); }

  let activeId = sections[0].id;
  function setActive(id) {
    activeId = id;
    for (const s of sections) s.node.classList.toggle("hidden", s.id !== activeId);
    for (const s of sections) {
      const btn = getQuickNavButton(s.id);
      if (btn) btn.classList.toggle("active", s.id === activeId);
    }
  }
  setActive(activeId);
  updateQuickNav(sections.map((s) => ({ id: s.id, label: s.label, onClick: () => setActive(s.id) })));

  function build(mod) {
    // Nothing yet beyond the sections above.
  }

  const unsub = client.subscribe(client.topics.module(moduleName), build);
  return { node: root, dispose: () => { unsub(); scope.dispose(); propertyDisposers.forEach((d) => d()); updateQuickNav([]); } };
}
