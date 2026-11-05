// templates/globaldatastore.js — bespoke, DOCKED screen for
// GlobalDatastore (infos.template "globaldatastore", see
// src/globaldatastore.cpp): general backend-wide config (optics,
// equipment, locations), not a live instrument - reads better as a
// fixed settings-style block than as floating panels someone has to
// arrange, same DOCKED escape hatch as indipanel.js.
//
// Tabs: 1) overview (incl. the setup wizard shortcut), 2) INDI server &
// drivers, 3) equipment/optics/locations (one tab, three short grids),
// 4) load/unload modules, 5) named configurations (save/load).

import { updateQuickNav, getQuickNavButton, renderProperty } from "../render.js";
import { buildIndiPanel, buildModulesConfPanel, buildConfigurationsPanel } from "../views.js";
import { openSetupWizard } from "../wizard.js";
import { el, icon } from "../dom.js";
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

  // Overview: what this module is for and why the rest of this screen is
  // grouped the way it is - the wizard shortcut lives here now, framed as
  // a suggestion for a first-time setup rather than buried in the modules
  // panel's own form row (buildModulesConfPanel's own includeWizardButton:
  // false below).
  const overviewNode = el("div", {}, [
    el("p", { text: t("views.globalDatastoreOverviewText") }),
    el("div", { class: "settings-sep" }),
    el("p", { class: "muted small", text: t("views.globalDatastoreWizardHint") }),
    el("button", { class: "btn btn-primary btn-sm", onclick: () => openSetupWizard(client) }, [icon("auto_fix_high", { small: true }), t("wizard.title")]),
  ]);

  const sections = [
    { id: "overview", label: t("views.globalDatastoreOverviewTab"), node: overviewNode },
    { id: "indi", label: "INDI", node: buildIndiPanel(client, scope) },
    { id: "config-grids", label: `${t("wizard.step.equipment")}, ${t("wizard.step.optics")} & ${t("wizard.step.location")}`, node: configGridsNode },
    { id: "modules", label: t("views.modulesPanelTitle"), node: buildModulesConfPanel(client, scope, { includeConfigurations: false }) },
    { id: "configurations", label: t("views.configurations"), node: buildConfigurationsPanel(client, scope, { includeWizardButton: false }) },
  ];

  // A classic, numbered tab bar (.tab-bar/.tab-btn, same look as
  // render.js's own level1/level2 property tabs) - the quicknav alone
  // doesn't read as "step 1/2/3 of this module", Gilles wants that more
  // visible than the quicknav's own plain button row conveys. Kept
  // alongside the quicknav for now rather than replacing it - both drive
  // the same setActive() below, so they can never disagree.
  const tabBar = el("div", { class: "tab-bar" });
  root.appendChild(tabBar);
  sections.forEach((s, i) => {
    s.tabBtn = el("button", { class: "tab-btn", text: `${i + 1}. ${s.label}`, onclick: () => setActive(s.id) });
    tabBar.appendChild(s.tabBtn);
  });

  for (const s of sections) { s.node.classList.remove("panel"); s.node.classList.add("hidden"); root.appendChild(s.node); }

  let activeId = sections[0].id;
  function setActive(id) {
    activeId = id;
    for (const s of sections) {
      s.node.classList.toggle("hidden", s.id !== activeId);
      s.tabBtn.classList.toggle("active", s.id === activeId);
      const quickNavBtn = getQuickNavButton(s.id);
      if (quickNavBtn) quickNavBtn.classList.toggle("active", s.id === activeId);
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
