// templates/globaldatastore.js — bespoke, DOCKED screen for
// GlobalDatastore (infos.template "globaldatastore", see
// src/globaldatastore.cpp): general backend-wide config (optics,
// equipment, locations), not a live instrument - reads better as a
// fixed settings-style block than as floating panels someone has to
// arrange, same DOCKED escape hatch as indipanel.js.
//
// Sections, sidebar nav (a numbered tab row across the top read as a
// step sequence it never was, and kept wrapping as sections were
// added). Issue #262 equipment-screen regroup (2026-12) first merged
// INDI/equipment/optics-locations/configurations into one "Equipment"
// tab with nested <details> disclosures inside it, to spare a beginner
// four tabs to hop between - then (2026-12-17, same issue) flattened
// back into one entry per concern, since a beginner now goes through
// the setup wizard instead - then (2026-12-17, still #262) regrouped
// equipment rigs and INDI under one "Hardware" entry, the two halves
// of "what's actually plugged in", while Configurations and
// Optics/locations keep their own. files/logs/infos stay as before.
// The wizard itself has no sidebar panel - its entry opens the wizard
// dialog directly (see the sidebar loop below).

import { renderProperty, renderInfosTab, updateQuickNav, getDisableTemplates, setDisableTemplates } from "../render.js";
import { buildIndiPanel, buildConfigurationsPanel, buildLogsPanel } from "../views.js";
import { buildFileExportPanel } from "../fileexport.js";
import { buildEquipmentRigs } from "../equipmentrigs.js";
import { openSetupWizard } from "../wizard.js";
import { openBasicSetupWizard } from "../basicwizard.js";
import { openCitySearchDialog } from "../citysearch.js";
import { el, icon } from "../dom.js";
import { t } from "../i18n.js";

export const DOCKED = true;
// No quicknav at all for this screen (app.js's own renderContentNow()) -
// no nav entries left to show (the sidebar nav below replaces that
// role) and no use for the generic Parameters/gear button either, which
// would otherwise be the only thing left in an empty bar - this module's
// own data never needs loading/saving as a NAMED profile, just its single
// always-"default" one (see the comment below on saveGlobalDatastore()).
export const NO_QUICKNAV = true;

// GlobalDatastore's own data (equipment/optics/locations) lives under a
// single profile the backend always names "default" (Controller's own
// constructor: `new GlobalDatastore(..., "default", {})` +
// `loadProfile("default")`, never anything else). Every equipment/rig
// edit already calls saveGlobalDatastore() itself (equipmentrigs.js,
// wizard.js); optics/locations save themselves on the backend side
// instead (GlobalDatastore::onExternalEvent()) - no frontend call needed
// either way.

// One entry per section, a sidebar nav (below) as the sole navigation
// for this screen - no quicknav (this module's own Parameters/gear
// button stays reachable regardless since it lives in #quicknav's own
// always-visible actions zone, not the per-section nav list this screen
// used to drive). `scope` is shared/kept alive for every section
// regardless of which is currently shown, so switching sections is
// instant (no resubscribe) and a hidden section's own data still stays
// current in the background - cheap here, this is a handful of
// low-traffic sections, not indipanel's dozens-of-properties-per-device
// case.
export function mount(client, moduleName, onTemplateToggle) {
  const root = el("div", { class: "globaldatastore-view panel" });
  const scope = client.scope();

  // Equipments/optics/locations are plain GlobalDatastore grid properties -
  // same default renderProperty() every other module's own "Other" panel
  // falls back to for a property with no bespoke rendering (header, grid
  // table, Add row/edit/delete included for free). renderProperty() tracks
  // its own subscription via its returned node's `_dispose` rather than
  // `scope` - collected separately below.
  const miscDisposers = [];
  function propertyPanel(propName) {
    const node = renderProperty(client, "GlobalDatastore", propName);
    miscDisposers.push(node._dispose);
    return node;
  }

  // Optics/locations: a plain pair of raw grids, their own top-level
  // tab now - mainly still needed to name a named optic, not something
  // that needs folding once it has a whole tab to itself. The raw
  // equipments grid itself is gone (Gilles, 2026-12-15): naming a new
  // rig and deleting one are right in buildEquipmentRigs() below, and
  // every other column is set through a card's own role editor.
  // Both grids now save themselves on every edit (GlobalDatastore::
  // onExternalEvent(), backend) - no manual Save button here anymore.
  // Same modal as the wizard's own location step (js/citysearch.js) - a
  // new row with real coordinates by picking a place instead of typing
  // latitude/longitude/altitude into the raw grid's own Add row form.
  const searchCityBtn = el("button", {
    class: "btn btn-sm",
    onclick: () => openCitySearchDialog(({ name, lat, lon, alt }) => {
      client.gridCreate("GlobalDatastore", "locations", { name, lat, lon, alt });
    }),
  }, [icon("travel_explore", { small: true }), t("wizard.location.searchCity")]);
  const opticsLocationsNode = el("div", {}, [
    propertyPanel("optics"),
    el("div", { class: "form-row" }, [searchCityBtn]),
    propertyPanel("locations"),
  ]);
  // .panel stripped below: each piece is its own full section
  // elsewhere, but here it's a plain child of one unboxed tab content
  // div, not its own boxed-and-shadowed panel.
  const { bar: indiBar, driverList: indiDriverList } = buildIndiPanel(client, scope);
  indiBar.classList.remove("panel");
  indiDriverList.classList.remove("panel");
  // The loaded-drivers list is the bulkiest part of buildIndiPanel() -
  // still folded behind a <details> right under the server bar it
  // belongs to, even on its own tab now.
  const indiNode = el("div", {}, [
    indiBar,
    el("details", { class: "prop-group" }, [
      el("summary", { text: t("indi.loadedDrivers") }),
      el("div", { class: "prop-group-body" }, [indiDriverList]),
    ]),
  ]);
  // Hardware tab: equipment rigs and INDI are the two sides of the same
  // "what's actually plugged in and running" concern, so they share one
  // nav entry - rig cards first (what matters day to day), INDI below
  // a separator (the lower-level, less often visited half). The live
  // "which rig is running" status used to sit in this <details>'s own
  // <summary> - now that this is a top-level nav entry rather than a
  // folded block, the same status text rides along as a small line
  // under the nav label instead (hardwareNavSub, wired into the
  // sections/sidebar loop below).
  const hardwareNavSub = el("span", { class: "gds-nav-sub", text: t("hwstatus.noEquipment") });
  const hardwareNode = el("div", {}, [
    buildEquipmentRigs(client, scope, {
      onChange: (views) => {
        const active = views.find((v) => v.active);
        hardwareNavSub.textContent = active ? t("equipment.summaryStarted", { name: active.name }) : t("hwstatus.noEquipment");
      },
    }),
    el("div", { class: "settings-sep" }),
    indiNode,
  ]);
  // Configurations is the entry point (issue #262 follow-up: "list what
  // exists" beats a form to load/loaded-modules someone has to wade
  // through first) - adding/killing a module instance is a dedicated
  // action behind its own modal (buildModuleInstancesPanel/
  // openModuleInstancesDialog, views.js), its own entry button on the
  // same line as "+ New configuration" (includeManageModulesButton).
  const configurationsNode = buildConfigurationsPanel(client, scope, { includeWizardButton: false, includeHeading: false, includeManageModulesButton: true });
  configurationsNode.classList.remove("panel");

  // Raw infos dump - same plain key/value renderInfosTab() the generic
  // Parameters box's own "Info" tab uses, refreshed from build(mod) below
  // (the only section here that needs the live mod object rather than
  // its own property subscription).
  const infosDump = el("div");

  // Same dev-mode escape hatch as render.js's own renderProfileBar() -
  // this module has no Parameters box to carry it (NO_QUICKNAV above),
  // so it rides along at the bottom of its own Infos tab instead, same
  // discreet small-checkbox shape.
  const templateCb = el("input", { type: "checkbox" });
  templateCb.checked = getDisableTemplates(client.backendId, moduleName);
  templateCb.addEventListener("change", () => {
    setDisableTemplates(client.backendId, moduleName, templateCb.checked);
    if (onTemplateToggle) onTemplateToggle();
  });
  const infosNode = el("div", {}, [
    infosDump,
    el("div", { class: "settings-sep" }),
    el("label", { class: "profile-bar-dev-toggle muted small", title: t("common.disableTemplatesHint"), style: "cursor:pointer" }, [
      templateCb, el("span", { text: t("common.disableTemplates") }),
    ]),
  ]);

  const sections = [
    { id: "hardware", label: t("views.globalDatastoreHardwareTab"), sub: hardwareNavSub, node: hardwareNode },
    { id: "configurations", label: t("views.configurations"), node: configurationsNode },
    { id: "opticslocations", label: t("views.globalDatastoreRawTables"), node: opticsLocationsNode },
    { id: "files", label: t("views.globalDatastoreFilesTab"), node: buildFileExportPanel(client, scope) },
    { id: "logs", label: t("views.logs"), node: buildLogsPanel(client, scope) },
    { id: "infos", label: t("common.moduleInfo"), node: infosNode },
  ];

  // Sidebar + content, side by side (.gds-shell) - sole navigation for
  // this screen now, see this file's own header comment on why no
  // quicknav alongside it.
  const shell = el("div", { class: "gds-shell" });
  const sidebar = el("nav", { class: "gds-sidebar" });
  const content = el("div", { class: "gds-content" });
  shell.append(sidebar, content);
  root.appendChild(shell);

  // The wizard has no content of its own worth a tab (issue #262's own
  // unresolved suggestion - "mettre l'assistant en avant-plan") - its
  // sidebar entry IS the call to action, opening the wizard dialog
  // directly instead of switching to a panel that only ever held this
  // same button plus text nobody needed.
  sidebar.appendChild(el("button", { class: "gds-nav-btn gds-nav-wizard", onclick: () => openSetupWizard(client) }, [
    icon("auto_fix_high", { small: true }), t("views.globalDatastoreWizardTab"),
  ]));
  // Experimental second entry (issue #262/#273, 2026-12-18): a drastically
  // shorter 3-screen flow, offered alongside the full wizard rather than
  // replacing it, so Gilles can compare both before picking one.
  sidebar.appendChild(el("button", { class: "gds-nav-btn gds-nav-wizard", onclick: () => openBasicSetupWizard(client) }, [
    icon("bolt", { small: true }), t("views.globalDatastoreBasicWizardTab"),
  ]));

  for (const s of sections) {
    s.navBtn = el("button", { class: "gds-nav-btn", onclick: () => setActive(s.id) }, s.sub ? [s.label, s.sub] : [s.label]);
    sidebar.appendChild(s.navBtn);
  }

  for (const s of sections) { s.node.classList.remove("panel"); s.node.classList.add("hidden"); content.appendChild(s.node); }

  // Persisted across remounts (leaving/reopening this module, reload)
  // the same way lastview/theme/zoom already are - otherwise every visit
  // silently drops back to the first tab, which reads as a bug once
  // there are several sections instead of one scrolling panel.
  const TAB_KEY = "ostcore-ui3.globaldatastore.tab";
  let stored = null;
  try { stored = localStorage.getItem(TAB_KEY); } catch (e) { /* ignore */ }
  let activeId = sections.some((s) => s.id === stored) ? stored : sections[0].id;
  function setActive(id) {
    activeId = id;
    for (const s of sections) {
      s.node.classList.toggle("hidden", s.id !== activeId);
      s.navBtn.classList.toggle("active", s.id === activeId);
    }
    try { localStorage.setItem(TAB_KEY, id); } catch (e) { /* ignore */ }
  }
  setActive(activeId);
  // No quicknav entries for this screen (see header comment) - cleared
  // defensively rather than assumed already empty from whatever view was
  // open before this one.
  updateQuickNav([]);

  // Issue #262 follow-up: offer the wizard right away the first time this
  // screen is seen with nothing configured yet, instead of only ever being
  // a button someone has to notice on their own. Once per browser session
  // (sessionStorage, not localStorage) so closing it without finishing
  // doesn't reopen it on every single visit to this screen - it still
  // offers again on a fresh reload if still nothing is set up.
  const AUTO_WIZARD_KEY = "ostcore-ui3.globaldatastore.autowizardshown:" + client.backendId;
  try {
    if (!sessionStorage.getItem(AUTO_WIZARD_KEY)) {
      const rows = (client.get(client.topics.property("GlobalDatastore", "equipments")) || {}).rows || [];
      if (!rows.length) {
        sessionStorage.setItem(AUTO_WIZARD_KEY, "1");
        openSetupWizard(client);
      }
    }
  } catch (e) { /* ignore */ }

  function build(mod) {
    infosDump.innerHTML = "";
    if (mod) infosDump.appendChild(renderInfosTab(mod));
  }

  const unsub = client.subscribe(client.topics.module(moduleName), build);
  return { node: root, dispose: () => { unsub(); scope.dispose(); miscDisposers.forEach((d) => d()); } };
}
