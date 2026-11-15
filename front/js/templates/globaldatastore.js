// templates/globaldatastore.js — bespoke, DOCKED screen for
// GlobalDatastore (infos.template "globaldatastore", see
// src/globaldatastore.cpp): general backend-wide config (optics,
// equipment, locations), not a live instrument - reads better as a
// fixed settings-style block than as floating panels someone has to
// arrange, same DOCKED escape hatch as indipanel.js.
//
// Sections, sidebar nav (a numbered tab row across the top read as a
// step sequence it never was, and kept wrapping as sections were
// added): overview (incl. the setup wizard shortcut) and infos (raw
// dump) stand alone, the rest cluster into two groups - setup (INDI
// server & drivers, equipment/optics/locations) and manage (load/unload
// modules, named configurations, file export, backend-wide logs).

import { renderProperty, renderInfosTab, updateQuickNav, getDisableTemplates, setDisableTemplates } from "../render.js";
import { buildIndiPanel, buildModulesConfPanel, buildConfigurationsPanel, buildLogsPanel } from "../views.js";
import { buildFileExportPanel } from "../fileexport.js";
import { openSetupWizard } from "../wizard.js";
import { el, icon } from "../dom.js";
import { t } from "../i18n.js";

export const DOCKED = true;
// No quicknav at all for this screen (app.js's own renderContentNow()) -
// no nav entries left to show (the sidebar nav below replaces that
// role) and no use for the Parameters/gear button either, which would
// otherwise be the only thing left in an empty bar - this module's own
// single always-"default" profile has its own plain Save action inside
// the Configurations tab instead (buildOwnProfileNote() below).
export const NO_QUICKNAV = true;

// GlobalDatastore's own data (equipment/optics/locations) lives under a
// single profile the backend always names "default" (Controller's own
// constructor: `new GlobalDatastore(..., "default", {})` +
// `loadProfile("default")`, never anything else) - nothing to name or
// choose, just a "keep my latest changes" action. Shown as its own short
// note ahead of the (unrelated) named Configurations list below, rather
// than left for the generic per-module Parameters/profile dialog to
// explain - that one is built for modules with several real profiles to
// pick between, not this module's single always-"default" case.
function buildOwnProfileNote(client) {
  const body = el("div");
  body.appendChild(el("p", { class: "muted small", text: t("views.globalDatastoreProfileNote") }));
  let profileName = null;
  const saveBtn = el("button", { class: "btn btn-sm", text: t("common.save"), onclick: () => { if (profileName) client.saveProfile("GlobalDatastore", profileName); } });
  body.appendChild(el("div", { class: "form-row" }, [saveBtn]));
  const unsub = client.subscribe(client.topics.module("GlobalDatastore"), (m) => {
    profileName = (m && m.profile && m.profile.name) || null;
    saveBtn.disabled = !profileName;
  });
  body._dispose = unsub;
  return body;
}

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

  // Equipment, optics and locations share one section - three short
  // grids, not worth a section switch each.
  const configGridsNode = el("div", {}, [propertyPanel("equipments"), propertyPanel("optics"), propertyPanel("locations")]);

  const ownProfileNote = buildOwnProfileNote(client);
  miscDisposers.push(ownProfileNote._dispose);
  const configurationsNode = el("div", {}, [ownProfileNote, el("div", { class: "settings-sep" }), buildConfigurationsPanel(client, scope, { includeWizardButton: false })]);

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

  // group: null for the two standalone entries (Overview, Infos) that
  // bracket the screen; "setup"/"manage" cluster the rest - see this
  // file's own header comment.
  const sections = [
    { id: "overview", label: t("views.globalDatastoreOverviewTab"), node: overviewNode, group: null },
    { id: "indi", label: "INDI", node: buildIndiPanel(client, scope), group: "setup" },
    { id: "config-grids", label: t("views.globalDatastoreConfigGridsTab"), node: configGridsNode, group: "setup" },
    { id: "modules", label: t("views.globalDatastoreModulesTab"), node: buildModulesConfPanel(client, scope, { includeConfigurations: false }), group: "manage" },
    { id: "configurations", label: t("views.configurations"), node: configurationsNode, group: "manage" },
    { id: "files", label: t("views.globalDatastoreFilesTab"), node: buildFileExportPanel(client, scope), group: "manage" },
    { id: "logs", label: t("views.logs"), node: buildLogsPanel(client, scope), group: "manage" },
    { id: "infos", label: t("common.moduleInfo"), node: infosNode, group: null },
  ];
  const GROUP_LABELS = { setup: t("views.globalDatastoreGroupSetup"), manage: t("views.globalDatastoreGroupManage") };

  // Sidebar + content, side by side (.gds-shell) - sole navigation for
  // this screen now, see this file's own header comment on why no
  // quicknav alongside it. Group labels/separators are inserted as the
  // group actually changes while walking `sections` in order, rather
  // than kept as a parallel structure, so the two can't drift apart.
  const shell = el("div", { class: "gds-shell" });
  const sidebar = el("nav", { class: "gds-sidebar" });
  const content = el("div", { class: "gds-content" });
  shell.append(sidebar, content);
  root.appendChild(shell);

  let lastGroup;
  for (const s of sections) {
    if (s.group !== lastGroup) {
      if (s.group) sidebar.appendChild(el("div", { class: "gds-nav-group-label", text: GROUP_LABELS[s.group] }));
      else if (lastGroup !== undefined) sidebar.appendChild(el("div", { class: "gds-nav-sep" }));
      lastGroup = s.group;
    }
    s.navBtn = el("button", { class: "gds-nav-btn", text: s.label, onclick: () => setActive(s.id) });
    sidebar.appendChild(s.navBtn);
  }

  for (const s of sections) { s.node.classList.remove("panel"); s.node.classList.add("hidden"); content.appendChild(s.node); }

  // Persisted across remounts (leaving/reopening this module, reload)
  // the same way lastview/theme/zoom already are - otherwise every visit
  // silently drops back to Overview, which reads as a bug once there are
  // several sections instead of one scrolling panel.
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

  function build(mod) {
    infosDump.innerHTML = "";
    if (mod) infosDump.appendChild(renderInfosTab(mod));
  }

  const unsub = client.subscribe(client.topics.module(moduleName), build);
  return { node: root, dispose: () => { unsub(); scope.dispose(); miscDisposers.forEach((d) => d()); } };
}
