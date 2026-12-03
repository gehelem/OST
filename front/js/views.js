// views.js — the non-module screens: sidebar, home dashboard, file
// browser, log panel, login dialog. Same functional coverage as
// ostcore/UI2/js/views.js (verified against a real server), re-skinned for
// UI3's design. Screens that stay on-screen and need live data (files/
// logs) subscribe themselves through client.scope() and return {node,
// dispose}; the sidebar and login dialog don't hold any subscription
// open, so they just return a node. Connection/general settings is a
// plain modal dialog instead (app.js's own openSettingsDialog()), not a
// screen of its own here.

import { el, icon, iconButton, moduleIcon, statusDot, updateStatusDot } from "./dom.js";
import { togglePanel, isPanelVisible } from "./panels.js";
import { t } from "./i18n.js";
// Reused as-is on the Home dashboard's bigger focus/guider cards (Gilles,
// 2026-10-05: "mets les graphes correspondants" then "Focus: values/curve /
// Guide: rms/guidegraph/drift") - the module's own panel-building
// functions, not reinvented here, see renderHome() below.
import { buildCompactFocusResult, buildFocusCurvePanel } from "./templates/focus.js";
import { buildCompactRms, buildGuidingChartPanel, buildDriftChartPanel } from "./templates/guider.js";
// Sequencer's own "last shot" mini thumbnail on its Home card (Gilles,
// 2026-10-06: "ajoute une 'toute petite' vignette de la derniere image
// prise") - same urljpeg/urlthumbnail resolution showBackgroundImage()
// itself uses, not reinvented here.
import { jpegSrc, openImageViewer, refreshImageViewer, buildImageGridPanel } from "./imagelayer.js";
import { openSetupWizard } from "./wizard.js";
// Inspector's own 4 control maps (hfr/shape/collim/corners), same list its
// own "maps" panel already uses (Gilles, 2026-10-06: "sur inspector ajoute
// les 4 images de controle en vignettes toutes petites").
import { MAP_ITEMS as INSPECTOR_MAP_ITEMS } from "./templates/inspector.js";
// monitor's own "Session graph" (Gilles, 2026-10-06: "la vignette home du
// monitor avec le graphe 'session graph' sans les labels de serie").
import { buildMonitorGraphPanel } from "./templates/monitor.js";

// index == the wire's own `l` field (server-messages.en.md's "l" message:
// 0 Debug, 1 Info, 2 Warning, 3 Error, 4 Critical) - used by the logs
// sections further down.
const LOG_LEVELS = ["debug", "info", "warning", "error", "critical"];

// Horizontal module bar (ostnoctua's .on-modbar/.on-mod, see panels.css) —
// only the actually-loaded OST modules. Connection/general settings is
// reached from the power button instead (app.js's own conn-toggle
// handler, a plain modal dialog, not a modbar destination) — Gilles,
// 2026-09-25: "deplace les boutons controller/files/logs dans les
// settings", then 2026-10-18: folded Files/connection settings into one
// screen rather than keeping them as separate destinations, then
// 2026-11-05: that screen itself became the modal it is today.
//
// Returns {node, dispose}: node is a DocumentFragment, not a wrapping <div>
// — #modbar itself is the flex row (panels.css), and .mod-btn is
// `display:flex` for its own icon-over-label stacking — that makes each
// button a block-level box, so wrapping them in an unstyled <div> stacked
// them vertically instead of letting #modbar's flex row lay them out
// (caught live, 2026-09-25: "la barre de menu est a nouveau verticale"). A
// fragment leaves no such wrapper behind: the buttons become #modbar's
// direct children. `dispose` must be called before the caller rebuilds the
// bar (app.js's renderModbarNow()) — see the per-module subscription below.
// `backends` is the full pool (app.js, an iterable of {id, client}) -
// needed to know how many backends are active at all (gates both the
// Home button and the switch button below) independently of which one,
// if any, is currently focused. `client` is the FOCUSED backend's
// client, or null when no backend is focused yet (fresh Home, nothing
// opened) - module buttons only ever come from this one client, never
// mixed across backends (the "module display unchanged" part of issue
// #256's direction). `onToggleSwitch(buttonEl)` is called with the
// switch button's own element on click, so app.js can position its
// flyout under it.
export function renderModbar(backends, client, activeKey, onSelect, onToggleSwitch) {
  const bar = document.createDocumentFragment();
  const names = client ? client.get(client.topics.modules()) : [];
  const disposers = [];
  const backendList = [...backends];
  const connectedBackends = backendList.filter((e) => e.client.connection.status === "connected");
  const anyConnected = connectedBackends.length > 0;
  // "Home" dashboard - Gilles, 2026-10-05: "une home en premier dans la
  // liste des modules [...] inspire toi de osterix qui a une telle page".
  // Not a real backend module (no entry in `names`, no "signals" to
  // subscribe to), but it belongs IN the modbar itself, first position,
  // same look as a module button - unlike settings, which is this
  // client's own chrome and is reached from the power button instead.
  // "__home" follows that same sentinel naming convention for app.js's
  // activeView. Hidden while nothing is connected: its cards are
  // per-module (plus the system-load card), so with no modules loaded it
  // would just show that one card and look like a broken/pointless
  // destination.
  if (anyConnected) {
    // Keeps whichever backend is currently focused (client, already
    // resolved by app.js) rather than clearing it - Gilles, 2026-11-02:
    // "quand on est sur la home on ne voit plus la navbar des modules,
    // il faudrait afficher celle du backend actif". Home is a dashboard
    // overlay on top of that focus, not a reason to drop it - same
    // treatment the gear/settings button already gave it.
    bar.appendChild(el("button", {
      class: "mod-btn" + (activeKey === "__home" ? " active" : ""), title: t("views.home"),
      onclick: () => onSelect(client ? client.backendId : null, "__home"),
    }, [icon("home"), el("span", { class: "mod-btn-label", text: t("views.home") })]));
  }
  // Switch-server button (issue #256, "Direction retenue": a button
  // after Home to change which backend is at focus) - right after Home,
  // same .mod-btn look. Its own flyout (app.js's #backend-switch-panel)
  // is built/positioned by app.js, this just toggles it open against its
  // own button element. Carries the FOCUSED backend's own color (Gilles,
  // 2026-11-02: a colour touch per backend, same idea as the status dots
  // elsewhere but a plain flex bar under the label instead of a corner
  // dot, so it doesn't get mistaken for one of those) - a plain flex
  // child under the label, not an absolute-positioned dot, so it reads
  // as a distinct "this button = this backend" marker rather than
  // another status indicator. Hidden on Home (client is null there - no
  // single backend to represent). Counted on CONNECTED backends only,
  // not the whole pool (Gilles, 2026-11-05, after the button staying
  // visible/listing dead entries while one backend was down read as
  // glitchy) - a backend stuck retrying isn't a real switch target, and
  // the whole point of this button is picking between ones that are.
  if (connectedBackends.length > 1) {
    const children = [icon("swap_horiz"), el("span", { class: "mod-btn-label", text: t("views.switchBackend") })];
    if (client) children.push(el("span", { class: "mod-btn-color-bar", style: `background:${client.color}` }));
    bar.appendChild(el("button", {
      id: "backend-switch-toggle", class: "mod-btn", title: t("views.switchBackend"),
      onclick: (ev) => onToggleSwitch(ev.currentTarget),
    }, children));
  }
  for (const name of names) {
    const mod = client.get(client.topics.module(name));
    const label = (mod && (mod.infos.modulelabel || mod.infos.label)) || name;
    // Global-state dot (Gilles, 2026-09-27): the same "signals.state" light
    // element the module's own header panel already shows (see render.js's
    // renderProperty()), so a module in trouble is visible without opening
    // it. GlobalDatastore doesn't declare "signals" (it never calls
    // Basemodule::setStateEvent()) - this dot would just stay absent
    // (.hidden) there forever, so it's repurposed below instead: the worst
    // level among this backend's own log entries, now that Settings hosts
    // that backend's full Logs section (same level-warning/error/critical
    // vocabulary the per-module quicknav logs badge uses - app.js's own
    // updateModuleLogsBadge() - not the signals-state one every other
    // module's dot uses here). Subscribes directly to the "signals"
    // *property* for the normal case, not topics.module(name) - that one
    // only fires on module add/remove/profile events (see datastore.js's
    // own doc comment on it), never on an element value change (ea/ee),
    // which is exactly how "state" itself updates; only topics.property()
    // covers that.
    const dot = statusDot(0);
    dot.classList.add("mod-btn-dot", "hidden");
    // GlobalDatastore isn't a module instance someone names or loads a
    // profile into like the rest of this bar - icon only, no text.
    const iconOnly = mod && mod.infos && mod.infos.template === "globaldatastore";
    if (iconOnly) {
      dot.classList.add("log-badge-dot");
      disposers.push(client.subscribe(client.topics.logs(), (logs) => {
        let worst = 0;
        for (const e of logs || []) if ((e.l | 0) > worst) worst = e.l | 0;
        dot.classList.remove("level-warning", "level-error", "level-critical");
        dot.classList.toggle("hidden", worst < 2);
        if (worst === 2) dot.classList.add("level-warning");
        else if (worst === 3) dot.classList.add("level-error");
        else if (worst >= 4) dot.classList.add("level-critical");
      }));
    } else {
      // client.subscribe() fires immediately with the current value (same
      // convention as renderProperty()'s own subscription), so no separate
      // initial call is needed here.
      disposers.push(client.subscribe(client.topics.property(name, "signals"), (prop) => {
        const state = prop && prop.elements && prop.elements.state;
        dot.classList.toggle("hidden", !state);
        if (state) updateStatusDot(dot, state.value);
      }));
    }
    // Second corner dot, top-left - this module's own worst log level
    // (same level-warning/error/critical vocabulary as the GlobalDatastore
    // one above, just filtered to this one module's own entries instead of
    // the whole backend). GlobalDatastore's own dot above already carries
    // its backend-wide equivalent, no second one needed there.
    const logDot = iconOnly ? null : statusDot(0);
    if (logDot) {
      logDot.classList.add("mod-btn-log-dot", "log-badge-dot", "hidden");
      disposers.push(client.subscribe(client.topics.logs(), (logs) => {
        let worst = 0;
        for (const e of logs || []) if (e.c === name && (e.l | 0) > worst) worst = e.l | 0;
        logDot.classList.remove("level-warning", "level-error", "level-critical");
        logDot.classList.toggle("hidden", worst < 2);
        if (worst === 2) logDot.classList.add("level-warning");
        else if (worst === 3) logDot.classList.add("level-error");
        else if (worst >= 4) logDot.classList.add("level-critical");
      }));
    }
    // Loaded profile name plus its own "unsaved changes" dot (same
    // underlying flag as the params gear button's own has-changes marker,
    // app.js's updateParamsToggle(), just shown per module here instead of
    // only for the currently active one) - on the same line as the name
    // itself rather than a separate corner dot, so the two read together
    // as one fact ("this profile has unsaved changes") instead of two
    // unrelated-looking signals. The whole row starts hidden: a module can
    // be loaded with no profile at all (profile.name === ""), and
    // base.css's own .hidden takes care of not reserving blank space then.
    const profileEl = el("span", { class: "mod-btn-profile" });
    const changedDot = el("span", { class: "mod-btn-changed-dot hidden" });
    const profileRow = el("div", { class: "mod-btn-profile-row hidden" }, [profileEl, changedDot]);
    const children = iconOnly
      ? [dot, icon(moduleIcon(mod))]
      : [dot, logDot, icon(moduleIcon(mod)), el("span", { class: "mod-btn-label", text: label }), profileRow];
    const btn = el("button", { class: "mod-btn" + (activeKey === name ? " active" : "") + (iconOnly ? " mod-btn-icon-only" : ""), title: label, onclick: () => onSelect(client.backendId, name) }, children);
    disposers.push(client.subscribe(client.topics.module(name), (m) => {
      changedDot.classList.toggle("hidden", !(m && m.profile && m.profile.changed));
      const profileName = (m && m.profile && m.profile.name) || "";
      profileEl.textContent = profileName;
      profileEl.title = profileName;
      profileRow.classList.toggle("hidden", !profileName);
    }));
    bar.appendChild(btn);
  }
  return { node: bar, dispose: () => disposers.forEach((d) => d()) };
}

/**
 * The per-module "quick nav" bar (#quicknav, bottom-center): one button per
 * {id, label, icon?} entry, showing/hiding that panel and reflecting
 * whether it's currently visible (Gilles, 2026-09-27: "l'action du bouton
 * doit masquer/demasquer la fenetre et l'etat du bouton doit montrer si la
 * fenetre est visible ou pas") — Panels.togglePanel()/isPanelVisible() are
 * the *only* shared piece (render.js/templates own the entry list; see
 * render.js's setQuickNavRoot()). `data-panel-id` lets app.js's single
 * "panelvisibility" listener find and update this same button if the
 * panel's visibility is ever changed some other way than this button's
 * own click - decoupled on purpose, even with no such caller today.
 * Same DocumentFragment pattern as renderModbar, for the same reason (no
 * unstyled wrapper element). `icon` (a material-icons name) is optional —
 * most entries are text-only; a template can ask for an icon instead when
 * the button represents an action rather than "jump to this panel" (e.g.
 * navigator's "Settings" button, Gilles, 2026-09-30: "l'icone avec 3
 * sliders").
 */
export function renderQuickNav(entries) {
  const bar = document.createDocumentFragment();
  for (const { id, label, icon: iconName, iconOnly, onClick, disabled } of entries) {
    // `iconOnly` (render.js's own renderActionsPanel(): the actions
    // window's button, Gilles, 2026-10-03: "bouton = juste une icone
    // 'dashboard_customize'") drops the text span entirely - `title`
    // still carries the label as a tooltip either way. Every other entry
    // keeps its previous icon+label (icon given) or plain-text (no icon)
    // shape, unchanged.
    const content = iconOnly ? [icon(iconName)] : iconName ? [icon(iconName), el("span", { text: label })] : label;
    // `onClick` (Gilles, 2026-10-06: "ajoute un bouton ... pas de fenetre
    // associee" - navigator's "center on mount" button) opts a button out
    // of the panel-toggle behaviour entirely: it fires its own callback
    // instead of togglePanel(id), and never gets the "active" class (there
    // is no panel visibility for it to reflect). `disabled` sets the
    // button's initial enabled state at creation time (the caller is
    // responsible for updating it later itself, e.g. from a property
    // subscription - getQuickNavButton() below finds this same element by
    // `data-panel-id` for that).
    const btn = el("button", {
      class: "quicknav-btn" + (iconOnly ? " quicknav-btn-icon-only" : "") + (!onClick && isPanelVisible(id) ? " active" : ""),
      title: label, "data-panel-id": id, disabled: !!disabled,
      onclick: onClick ? onClick : () => btn.classList.toggle("active", togglePanel(id)),
    }, content);
    bar.appendChild(btn);
  }
  return bar;
}

// ---- home dashboard -------------------------------------------------------
// Gilles, 2026-10-05: "une home en premier dans la liste des modules [...]
// doit montrer une fenetre par module, si je clique dessus ca ouvre le
// module en question [...] inspire toi de osterix qui a une telle page
// [...] les apercus ne permettent pas de faire de mise a jour directement
// mais donnent les infos utiles de chaque module". Modeled on OstErix's
// own src/app/pages/home/home.component.ts (read directly): one card per
// loaded module, status dot + icon + label in the header, a handful of
// read-only key figures in the body, click anywhere on the card to open
// that module. Everything but focus/guider stays a plain metric row or,
// lacking even that, a "click to open" card — same as Rooster's own
// default case for any template without a custom widget.
// sequencer and navigator used to share a generic "plain metric row"
// mechanism here (HOME_METRIC_PROPERTY/homeCardMetrics) until each needed
// something its single-property shape couldn't give it - sequencer got its
// own ring gauge (Gilles, 2026-10-06: "fais moi un truc joli qui ne prend
// pas trop de place"), navigator a second property (target) alongside
// mountposition. Removed once nothing used it any more rather than left
// as a never-taken dead branch - see buildHomeCard's own
// template === "sequencer"/"navigator" branches below for both.

// Gilles, 2026-10-05: "fais plutot des presentations en mode horizontal pour
// guider et focus / Focus: values/curve / Guide: rms/guidegraph/drift" —
// each entry lays out that many columns side by side (.home-card-row-layout,
// components.css) instead of the plain metric row every other card gets.
// Every builder is one of the module's own bespoke panel-builders, reused
// as-is (self-subscribed, returns a node with its own `_dispose`) rather
// than reinvented here — same "no duplicated chart/figure logic" approach
// the previous (stacked) version already established. guider's own entry
// went 3 columns -> 2 (Gilles, 2026-10-06: "tu lui fais occuper 3 zones,
// passe a deux" then "limiter ... a 2 paves ... 2/3 pour guidegraphe et
// 1/3 pour drift sur un pave") -> back to 3 (Gilles, 2026-10-06, next:
// "fait prendre plus de place au graphe de drift du guidage, en faisant
// occupe 3 zones a la vignette") once splitting one zone 2:1 left drift
// too small to read - each chart gets its own full column again, drift's
// own column just wider than its original equal share (components.css's
// .home-card-column.gd-chart-square).
const HOME_HORIZONTAL_BUILDERS = {
  focus: [buildCompactFocusResult, (client, name) => buildFocusCurvePanel(client, name, { compact: true })],
  guider: [
    buildCompactRms,
    (client, name) => buildGuidingChartPanel(client, name, { compact: true }),
    (client, name) => buildDriftChartPanel(client, name, { compact: true }),
  ],
};

// Same touches[0]-or-clientX/Y split as panels.js's own pointXY() - not
// imported from there (it isn't exported, and this is two lines) but the
// same reasoning: a MouseEvent and a TouchEvent carry the pointer
// differently, callers below shouldn't have to care which one they got.
function pointXY(ev) {
  const touch = ev.touches && ev.touches[0];
  return touch ? { x: touch.clientX, y: touch.clientY } : { x: ev.clientX, y: ev.clientY };
}

// Manual mouse+touch drag for card reordering - see buildHomeCard's own
// comment on why this isn't native HTML5 drag-and-drop. Tracks the pointer
// with document-level move/up listeners (panels.js's startDrag() pattern),
// highlights whichever other card it is currently over (drop-before/
// drop-after, components.css), and hands the actual reorder off to
// onReorder(draggedName, targetName, insertAfter) once released over one -
// the drop decision reads back whatever the live pointer tracking already
// settled on, same as panels.js's own up() reads the panel's own
// already-updated style.left/top rather than re-deriving anything from the
// release event itself.
function startCardDrag(card, name, ev, onReorder) {
  ev.preventDefault();
  const start = pointXY(ev);
  card.classList.add("dragging");
  // pointer-events:none while dragging so elementFromPoint below can "see
  // through" the dragged card itself to whatever's underneath it once it's
  // translated on top of a neighbour - without this, hovering a card onto
  // another one would keep hitting itself, never the card underneath.
  card.style.pointerEvents = "none";
  let dropTarget = null;
  let dropAfter = false;
  const clearMark = () => { if (dropTarget) dropTarget.classList.remove("drop-before", "drop-after"); };
  const move = (e) => {
    const p = pointXY(e);
    // Gilles, 2026-10-06: "on a deja des fenetres drag/drop qui marchent
    // tres bien, t'es encore en train de me reinventer la poudre pour
    // rien" - panels.js's own startDrag() visibly moves the panel WITH
    // the cursor in real time; the previous version of this only dimmed
    // the card and left it sitting in place, with nothing at all tracking
    // the pointer - looked completely dead even though the reorder logic
    // underneath was already working. Same real-time-follow feedback here.
    card.style.transform = `translate(${p.x - start.x}px, ${p.y - start.y}px)`;
    const hit = document.elementFromPoint(p.x, p.y);
    const target = hit && hit.closest(".home-card");
    if (target !== dropTarget) clearMark();
    if (target && target !== card) {
      const rect = target.getBoundingClientRect();
      dropAfter = p.x - rect.left > rect.width / 2;
      target.classList.toggle("drop-before", !dropAfter);
      target.classList.toggle("drop-after", dropAfter);
      dropTarget = target;
    } else {
      dropTarget = null;
    }
    if (e.touches) e.preventDefault(); // stop the page itself from scrolling under the drag
  };
  const up = () => {
    document.removeEventListener("mousemove", move);
    document.removeEventListener("mouseup", up);
    document.removeEventListener("touchmove", move);
    document.removeEventListener("touchend", up);
    document.removeEventListener("touchcancel", up);
    card.classList.remove("dragging");
    card.style.pointerEvents = "";
    card.style.transform = "";
    clearMark();
    if (dropTarget) onReorder(name, dropTarget.dataset.moduleName, dropAfter);
  };
  document.addEventListener("mousemove", move);
  document.addEventListener("mouseup", up);
  document.addEventListener("touchmove", move, { passive: false });
  document.addEventListener("touchend", up);
  document.addEventListener("touchcancel", up);
}

/** Backend color for a home card header, at 50% opacity instead of a
 * solid fill - softer than issue #256's original full-color pass while
 * keeping the default (white) title/icon text, no per-color contrast
 * concern. Exported for app.js's own settings-dialog backend cards too
 * (same tinted-header look, same reason to use it). */
export function tintHeader(header, color) {
  header.style.background = `color-mix(in srgb, ${color} 50%, transparent)`;
}

function buildHomeCard(client, backendId, name, onSelect, onReorder) {
  const mod = client.get(client.topics.module(name));
  const template = mod && mod.infos.template;
  const label = (mod && (mod.infos.modulelabel || mod.infos.label)) || name;
  const columnBuilders = HOME_HORIZONTAL_BUILDERS[template];
  // The card's own exposed identity (drag/drop ordering, dataset, click
  // target) is this pair, not the bare module name alone — two backends
  // can each have a module of the same name, same reasoning as
  // Panels.setScope()'s own backendId prefix (render.js).
  const cardId = backendId + "::" + name;

  const dot = statusDot(0);
  dot.classList.add("hidden");
  // Drag handle (Gilles, 2026-10-06: "ajoute la possibilite de deplacer les
  // vignettes + position remanente"). Deliberately NOT native HTML5
  // drag-and-drop (draggable=true/dragstart/dragover/drop) - this exact
  // codebase already hit that wall once, panels.js's own startDrag(), on
  // this project's own floating panels: "sur smartphone je ne peux pas
  // deplacer les fenetres" - a touch's mousedown/mousemove (and, same
  // story, native HTML5 DnD) aren't reliably delivered by mobile/touch
  // browsers at all. Caught again here the same way: native DnD "worked"
  // under Playwright's own synthetic/CDP-driven mouse, but Gilles still
  // couldn't drag for real. Same fix as panels.js: a manual
  // mouse+touch pointer handler (startCardDrag below), not the browser's
  // own drag semantics. stopPropagation on a plain click so tapping the
  // handle without dragging doesn't also fire the card's onclick.
  const handle = icon("drag_indicator", { small: true });
  handle.classList.add("home-card-handle");
  handle.title = t("views.homeDragHint");
  handle.addEventListener("click", (ev) => ev.stopPropagation());
  const header = el("div", { class: "home-card-header" }, [handle, dot, icon(moduleIcon(mod)), el("span", { class: "home-card-title", text: label })]);
  // Issue #256, Gilles: "les titres des widgets ont l'arriere-plan
  // selon la couleur choisie pour le backend correspondant" - an
  // arbitrary per-backend color (app.js's BACKEND_COLOR_PALETTE), not
  // a theme value, hence inline rather than a CSS class.
  tintHeader(header, client.color);
  const card = el("div", {
    class: "home-card" + (columnBuilders ? ` home-card-big home-card-cols-${columnBuilders.length}` : ""), title: t("views.homeGeneric"), onclick: () => onSelect(backendId, name),
  }, [header]);
  card.dataset.moduleName = cardId;
  handle.addEventListener("mousedown", (ev) => startCardDrag(card, cardId, ev, onReorder));
  handle.addEventListener("touchstart", (ev) => startCardDrag(card, cardId, ev, onReorder), { passive: false });

  const disposers = [];
  disposers.push(client.subscribe(client.topics.property(name, "signals"), (prop) => {
    const state = prop && prop.elements && prop.elements.state;
    dot.classList.toggle("hidden", !state);
    if (state) updateStatusDot(dot, state.value);
  }));

  if (columnBuilders) {
    // Side-by-side columns (results/RMS boxes + chart(s)), each the
    // module's own panel-building function.
    const row = el("div", { class: "home-card-columns" });
    for (const build of columnBuilders) {
      const node = build(client, name);
      node.classList.add("home-card-column");
      row.appendChild(node);
      disposers.push(node._dispose);
    }
    card.appendChild(row);
    return { node: card, dispose: () => disposers.forEach((d) => d()) };
  }

  const body = el("div", { class: "home-card-body muted small", text: t("views.homeGeneric") });
  card.appendChild(body);

  // Gilles, 2026-10-06: "affiche sur la vignette sequencer l'avancement,
  // fais moi un truc joli qui ne prend pas trop de place" - the same
  // compact ring gauge the system card's own RAM/disk figures use
  // (ringGauge, same conic-gradient "prg" spinner recipe), instead of the
  // generic plain-text row every other template without a bespoke widget
  // gets below.
  if (template === "sequencer") {
    body.classList.remove("muted", "small");
    body.innerHTML = "";
    // The ring (rebuilt on every "progress" update, via ringSlot below)
    // and the last-shot thumbnail (updated independently, its own "image"
    // subscription - a different property entirely) sit side by side in
    // the same row - Gilles, 2026-10-06: "ajoute une 'toute petite'
    // vignette de la derniere image prise (apres/a droite du spinner de
    // 'global progress'), pas plus haut)". A plain img.src swap rather
    // than rebuilding it each time keeps it independent of the ring's own
    // update cadence.
    const row = el("div", { class: "home-ring-row" });
    const ringSlot = el("div", { class: "muted small", text: t("views.homeGeneric") });
    const thumb = el("img", { class: "home-seq-thumb hidden", alt: "" });
    let lastThumbSrc = null;
    thumb.addEventListener("click", (ev) => { ev.stopPropagation(); if (lastThumbSrc) openImageViewer(lastThumbSrc); });
    row.appendChild(ringSlot);
    row.appendChild(thumb);
    body.appendChild(row);
    const extra = el("div");
    body.appendChild(extra);

    disposers.push(client.subscribe(client.topics.property(name, "progress"), (prop) => {
      const e = prop && prop.elements;
      const g = e && e.global && e.global.value;
      ringSlot.innerHTML = "";
      extra.innerHTML = "";
      if (!g) { ringSlot.classList.add("muted", "small"); ringSlot.textContent = t("views.homeGeneric"); return; }
      ringSlot.classList.remove("muted", "small");
      ringSlot.appendChild(ringGauge(g.value, g.dynlabel || t("views.homeProgress")));
      // Gilles, 2026-10-06, right after the ring-only version shipped:
      // "bah ? tu n'as mis que le global: ajoute le 'remaining time' et un
      // progress bar pour l'exposition en cours" - theoreticalremaining is
      // a plain string field (server-formatted duration, not a "prg"), the
      // current exposure gets its own compact bar (prg-bar-*, same
      // component render.js's own non-ring prg type already uses, just
      // narrower here to fit the card).
      if (e.theoreticalremaining && e.theoreticalremaining.value) {
        extra.appendChild(el("div", { class: "home-card-row" }, [
          el("span", { class: "muted small", text: e.theoreticalremaining.label || t("views.homeRemaining") }),
          el("span", { class: "mono", text: e.theoreticalremaining.value }),
        ]));
      }
      const exposure = e.exposure && e.exposure.value;
      if (exposure) {
        const pct = Math.max(0, Math.min(100, exposure.value || 0));
        const bar = el("div", { class: "home-exposure-bar" }, [
          el("div", { class: "muted small", text: e.exposure.label || t("views.homeExposure") }),
          el("div", { class: "prg-bar-outer home-bar-full" }, [el("div", { class: "prg-bar-inner", style: `width:${pct}%` })]),
        ]);
        if (exposure.dynlabel) bar.appendChild(el("div", { class: "muted small", text: exposure.dynlabel }));
        extra.appendChild(bar);
      }
    }));

    disposers.push(client.subscribe(client.topics.property(name, "image"), (prop) => {
      const src = jpegSrc(client, prop && prop.elements && prop.elements.image);
      thumb.classList.toggle("hidden", !src);
      if (src) { thumb.src = src; lastThumbSrc = src; refreshImageViewer(src); }
    }));

    return { node: card, dispose: () => disposers.forEach((d) => d()) };
  }

  // Gilles, 2026-10-06: "sur inspector ajoute les 4 images de controle en
  // vignettes toutes petites (2x2 qui doivent tenir dans la zone
  // actuelle, sans stretch)" - the module's own "maps" panel
  // (buildImageGridPanel, same 4 properties/MAP_ITEMS), just scaled down
  // (.home-img-grid, components.css) to fit this plain card's normal
  // size instead of a wide floating panel - no cols-N/home-card-big
  // treatment here, unlike focus/guider, since the request was to fit
  // the CURRENT card area, not grow it.
  if (template === "inspector") {
    body.classList.remove("muted", "small");
    body.innerHTML = "";
    const grid = buildImageGridPanel(client, name, INSPECTOR_MAP_ITEMS);
    grid.classList.add("home-img-grid");
    // buildImageGridPanel's own thumbnail click (openImageViewer) has
    // nothing to stopPropagation against in its usual home (a floating
    // panel with no ancestor click handler) - here it bubbles straight
    // into the card's own onclick (navigate to the module), opening the
    // viewer AND navigating away at once. Caught live.
    grid.addEventListener("click", (ev) => ev.stopPropagation());
    body.appendChild(grid);
    disposers.push(grid._dispose);
    return { node: card, dispose: () => disposers.forEach((d) => d()) };
  }

  // Gilles, 2026-10-06: "la vignette home du monitor avec le graphe
  // 'session graph' sans les labels de serie" - the module's own chart
  // (buildMonitorGraphPanel), compact (no legend), filling this plain
  // card's normal body instead of growing it into a multi-column one.
  if (template === "monitor") {
    body.classList.remove("muted", "small");
    body.innerHTML = "";
    const chart = buildMonitorGraphPanel(client, name, { compact: true });
    chart.classList.add("home-embedded-chart");
    body.appendChild(chart);
    disposers.push(chart._dispose);
    return { node: card, dispose: () => disposers.forEach((d) => d()) };
  }

  // Gilles, 2026-10-06: "sur la vignette navigator tu peux ajouter le nom
  // de la cible" - a second property (target.targetname) alongside
  // mountposition's own RA/DEC, so each needs its own subscription/slot
  // that doesn't get wiped out by the other updating independently (same
  // split-slots approach as sequencer's ring vs. thumbnail above).
  if (template === "navigator") {
    body.classList.remove("muted", "small");
    body.innerHTML = "";
    const targetRow = el("div");
    const posRows = el("div");
    body.appendChild(targetRow);
    body.appendChild(posRows);

    disposers.push(client.subscribe(client.topics.property(name, "target"), (prop) => {
      const e = prop && prop.elements;
      const tn = e && e.targetname && e.targetname.value;
      targetRow.innerHTML = "";
      if (tn) {
        targetRow.appendChild(el("div", { class: "home-card-row" }, [
          el("span", { class: "muted small", text: e.targetname.label || t("views.homeTarget") }),
          el("span", { class: "mono", text: tn }),
        ]));
      }
    }));
    disposers.push(client.subscribe(client.topics.property(name, "mountposition"), (prop) => {
      const e = prop && prop.elements;
      posRows.innerHTML = "";
      if (!e) return;
      const num = (v, d) => (typeof v === "number" ? v.toFixed(d) : "—");
      posRows.appendChild(el("div", { class: "home-card-row" }, [el("span", { class: "muted small", text: (e.RA && e.RA.label) || "RA" }), el("span", { class: "mono", text: num(e.RA && e.RA.value, 3) })]));
      posRows.appendChild(el("div", { class: "home-card-row" }, [el("span", { class: "muted small", text: (e.DEC && e.DEC.label) || "DEC" }), el("span", { class: "mono", text: num(e.DEC && e.DEC.value, 3) })]));
    }));

    return { node: card, dispose: () => disposers.forEach((d) => d()) };
  }

  // Gilles, 2026-10-06: "sur la vignette planner tu peux afficher la
  // valeur courante de la target (name/RA/DEC) sans aller chercher sur la
  // grille" - a lightweight read of "liveplanning", planner's own run
  // snapshot grid (hasGrid:true, one row per planned object: object/ra/
  // dec/profile/progress/status - confirmed live against the real server,
  // not guessed; see planner.cpp's writeLiveSequenceStats()-style snapshot
  // taken from the editable "planning" grid at run start - "planning"
  // itself never carries "progress" at all). The active row is whichever
  // one's own "progress" dynlabel names an in-progress step (planner.cpp's
  // real setDynLabel() calls: "Checking visibility"/"Slewing"/"Shooting"
  // while working a line, "Queued" before it and "Finished"/"Cancelled"/
  // "Failed: ..."/"Skipped: ..." once resolved) - picks the first match,
  // same order the grid itself processes lines in. Gilles, 2026-10-16:
  // was still reading the (now progress-less) "planning" grid, so this
  // card's "active" row search could never match - fixed to read
  // "liveplanning" instead.
  const PLANNER_ACTIVE_STATES = new Set(["Checking visibility", "Slewing", "Shooting"]);
  if (template === "planner") {
    disposers.push(client.subscribe(client.topics.property(name, "liveplanning"), (prop) => {
      const rows = (prop && prop.rows) || [];
      const active = rows.find((r) => r.progress && PLANNER_ACTIVE_STATES.has(r.progress.dynlabel));
      body.classList.toggle("muted", !active);
      body.classList.toggle("small", !active);
      body.innerHTML = "";
      if (!active) { body.textContent = t("views.homeGeneric"); return; }
      const num = (v, d) => (typeof v === "number" ? v.toFixed(d) : "—");
      const e = prop.elements;
      // Gilles, 2026-10-06, after two earlier attempts ("ca prend trop de
      // place" on a 3-row version, then "c'est moche" on a ring+name row
      // above a RA/DEC row): "l'affichage doit etre separe en deux
      // parties: a gauche nom objet puis RA/DEC en dessous, a droite
      // spinner sur deux lignes" - two side-by-side columns instead of
      // stacked rows: left column (name, then RA/DEC folded into one row
      // via rms-compact-sub/-item, same compact pair guider's RMS boxes
      // use), right column just the ring, vertically centered against the
      // left column's own two-line height.
      const left = el("div", { class: "home-planner-left" });
      left.appendChild(el("div", { class: "mono home-ring-object", text: active.object }));
      const posRow = el("div", { class: "rms-compact-sub" });
      posRow.appendChild(el("div", { class: "rms-compact-item" }, [el("span", { class: "muted small", text: (e.ra && e.ra.label) || "RA" }), el("span", { class: "mono", text: num(active.ra, 3) })]));
      posRow.appendChild(el("div", { class: "rms-compact-item" }, [el("span", { class: "muted small", text: (e.dec && e.dec.label) || "DEC" }), el("span", { class: "mono", text: num(active.dec, 3) })]));
      left.appendChild(posRow);
      const row = el("div", { class: "home-planner-row" });
      row.appendChild(left);
      row.appendChild(ringGauge(active.progress.value, active.progress.dynlabel || t("views.homeProgress")));
      body.appendChild(row);
    }));
    return { node: card, dispose: () => disposers.forEach((d) => d()) };
  }

  return { node: card, dispose: () => disposers.forEach((d) => d()) };
}

// Gilles, 2026-10-06: "ajoute une vignette 'en dur' (qui ne correspond pas
// a un module) avec les donnees systeme ('server load') et fais un truc
// joli avec des spinners" - reuses controllerData()'s own systemwatcher
// data, just a compact dashboard-card version of the full numbers.
// A real determinate ring per percentage figure (RAM, each disk) - same
// conic-gradient recipe as render.js's own "prg" spinner type
// (components.css's .prg-ring*, reused here directly rather than
// reinvented), just bigger (.home-ring). CPU load averages don't have a
// clean 0-100 denominator without knowing the core count (which
// systemwatcher doesn't report) - shown as plain numbers instead of a
// ring that would misrepresent them.
function ringGauge(pct, caption) {
  const p = Math.max(0, Math.min(100, pct || 0));
  return el("div", { class: "home-ring-item" }, [
    el("div", { class: "prg-ring-wrap home-ring" }, [
      el("div", { class: "prg-ring", style: `--pct:${p}` }),
      el("span", { class: "prg-ring-value", text: Math.round(p) + "%" }),
    ]),
    el("div", { class: "muted small home-ring-caption", text: caption }),
  ]);
}

const HOME_SYSTEM_ID = "__system";

// Gilles, 2026-10-06, right after this card shipped: "je ne peux pas
// drag/drop cette vignette !!" - it's "en dur" (not a real module) but
// still expected to move around like every other one. Same handle/
// startCardDrag wiring as buildHomeCard, with HOME_SYSTEM_ID standing in
// for a module name - onReorder/orderedModuleNames (below) don't care
// what the ids mean, any string works, so no special-casing needed there
// beyond seeding it into the id list renderHome() builds cards from.
function buildSystemCard(client, backendId, onReorder) {
  const cardId = backendId + "::" + HOME_SYSTEM_ID;
  const handle = icon("drag_indicator", { small: true });
  handle.classList.add("home-card-handle");
  handle.title = t("views.homeDragHint");
  handle.addEventListener("click", (ev) => ev.stopPropagation());
  const body = el("div", { class: "home-system-body" });
  const header = el("div", { class: "home-card-header" }, [handle, icon("dns"), el("span", { class: "home-card-title", text: t("views.serverLoad") }), iconButton("list_alt", t("views.indiProcesses"), () => openIndiProcessesDialog(client))]);
  tintHeader(header, client.color); // issue #256, see buildHomeCard()'s own comment
  const card = el("div", { class: "home-card home-card-system home-card-cols-2" }, [header, body]);
  card.dataset.moduleName = cardId;
  handle.addEventListener("mousedown", (ev) => startCardDrag(card, cardId, ev, onReorder));
  handle.addEventListener("touchstart", (ev) => startCardDrag(card, cardId, ev, onReorder), { passive: false });
  const unsub = client.subscribe(client.topics.controllerData(), (cd) => {
    body.innerHTML = "";
    const sw = cd && cd.systemwatcher;
    if (!sw) { body.appendChild(el("div", { class: "muted small", text: t("views.homeGeneric") })); return; }
    const rings = el("div", { class: "home-ring-row" });
    if (sw.ram) rings.appendChild(ringGauge((sw.ram.used_mb / sw.ram.total_mb) * 100, t("views.ramLabel")));
    for (const d of (sw.disks || []).slice(0, 2)) rings.appendChild(ringGauge((d.used_gb / d.total_gb) * 100, d.mountpoint));
    if (rings.children.length) body.appendChild(rings);
    if (sw.cpu) body.appendChild(el("div", { class: "home-card-row" }, [el("span", { class: "muted small", text: t("views.cpuLabel") }), el("span", { class: "mono", text: `${sw.cpu.load_1m} / ${sw.cpu.load_5m} / ${sw.cpu.load_15m}` })]));
    for (const temp of sw.temperatures || []) body.appendChild(el("div", { class: "home-card-row" }, [el("span", { class: "muted small", text: temp.type }), el("span", { class: "mono", text: `${temp.temp_c.toFixed(1)} °C` })]));
    // Which network this machine actually joined and how strong the signal
    // is matters most for wifi - half the time in the field this is a
    // phone/hotspot connection, not a fixed LAN.
    const networks = sw.network || [];
    if (networks.length) {
      const netList = el("div", { class: "home-compact-list" });
      for (const net of networks) {
        const left = net.isWifi && net.ssid ? `${net.iface} · ${net.ssid}` : net.iface;
        const right = [net.ip, net.isWifi && net.signalDbm !== undefined ? `${net.signalDbm} dBm` : null]
          .filter(Boolean).join(" · ");
        netList.appendChild(el("div", { class: "home-card-row" }, [
          el("span", { class: "muted small", text: left }),
          el("span", { class: "mono", text: right }),
        ]));
      }
      body.appendChild(netList);
    }
    // Root hubs omitted - just the actual devices, so a USB3 peripheral
    // stuck on a USB2 port/cable/hub stands out at a glance. Tighter list
    // than the plain rows above (home-compact-list) so a handful of
    // peripherals doesn't tower over every other home card; the
    // double-width card still avoids wrapping the longer product/speed
    // text onto a second line.
    const usbDevices = (sw.usb || []).filter((d) => !d.isRootHub);
    if (usbDevices.length) {
      const usbList = el("div", { class: "home-compact-list" });
      for (const dev of usbDevices) {
        usbList.appendChild(el("div", { class: "home-card-row" }, [
          el("span", { class: "muted small", text: dev.product }),
          el("span", { class: "mono", text: dev.speed }),
        ]));
      }
      body.appendChild(usbList);
    }
  });
  return { node: card, dispose: unsub };
}

// Gilles, 2026-10-06: "ajoute la possibilite de deplacer les vignettes +
// position remanente" - same idea as OstErix's own home page (localStorage
// key "ost-home-card-order", source read directly), just this client's own
// key-naming convention (LOG_FILTER_KEY above). Modules never in the
// saved order (not yet dragged, or loaded since) keep the datastore's own
// relative order, appended after every module the saved order does cover.
const HOME_ORDER_KEY = "ostcore-ui3:home:order";
function loadHomeOrder() {
  try { return JSON.parse(localStorage.getItem(HOME_ORDER_KEY)) || []; } catch (e) { return []; }
}
function saveHomeOrder(order) {
  try { localStorage.setItem(HOME_ORDER_KEY, JSON.stringify(order)); } catch (e) { /* ignore */ }
}
function orderedModuleNames(names) {
  const saved = loadHomeOrder();
  const known = names.filter((n) => saved.includes(n)).sort((a, b) => saved.indexOf(a) - saved.indexOf(b));
  const rest = names.filter((n) => !saved.includes(n));
  return [...known, ...rest];
}

// `backends` is an iterable of {id, client} — one entry per active
// backend (app.js's pool). Every backend's cards land in the same flat
// grid, mixed together rather than grouped into per-backend sections
// (Gilles, 2026-11-02, issue #256: "tout mélangé et personnalisable
// comme actuellement") — the composite id (backendId + "::" + name,
// see buildHomeCard/buildSystemCard) is what keeps two backends'
// same-named modules from colliding in the drag/drop order below,
// `onSelect(backendId, moduleName)` is what tells app.js which
// backend's client to focus when a card is clicked.
export function renderHome(backends, onSelect) {
  // Gilles, 2026-10-06: "sur cette page home, il ne sert a rien d'afficher
  // 'home' avec son icone" - no redundant "Home" heading here; the
  // modbar's own "Home" button is already highlighted active, that's
  // enough to tell a visitor where they are.
  const root = el("div", { class: "home-view" });
  const grid = el("div", { class: "home-grid" });
  root.appendChild(grid);

  // Reorder on drop (startCardDrag's own callback, see buildHomeCard) -
  // reads the currently-displayed card list straight from the DOM (grid's
  // own children), so it's always exactly what's on screen right now
  // regardless of any async timing, rather than a separately-tracked array.
  function onReorder(draggedName, targetName, insertAfter) {
    if (draggedName === targetName) return;
    const order = [...grid.querySelectorAll(".home-card")].map((c) => c.dataset.moduleName).filter((n) => n !== draggedName);
    let idx = order.indexOf(targetName);
    if (insertAfter) idx += 1;
    order.splice(idx, 0, draggedName);
    saveHomeOrder(order);
    rebuild();
  }

  // The "en dur" system card (Gilles, 2026-10-06) takes part in the exact
  // same ordered id list as real module names - HOME_SYSTEM_ID is just
  // another entry orderedModuleNames() sorts/persists like any other
  // (Gilles, right after it first shipped fixed in place: "je ne peux pas
  // drag/drop cette vignette !!"). Same treatment per backend now: one
  // system card per backend, each its own composite id.
  let cardDisposers = [];
  function rebuild() {
    cardDisposers.forEach((d) => d());
    cardDisposers = [];
    grid.innerHTML = "";
    const allIds = [];
    const builders = {};
    for (const { id: backendId, client } of backends) {
      // Only while actually connected (Gilles, 2026-11-05: "le backend
      // est mort, il est mort, point barre" - a dead backend's hardware
      // reading is just as gone as everything else of its, not a
      // special case). ds.reset() on a drop already empties
      // topics.modules() below, which is what makes this rebuild() run
      // in the first place; the system card just needs the same
      // connected-only gate those module cards get for free from an
      // empty module list.
      if (client.connection.status === "connected") {
        const sysId = backendId + "::" + HOME_SYSTEM_ID;
        allIds.push(sysId);
        builders[sysId] = () => buildSystemCard(client, backendId, onReorder);
      }
      for (const name of client.get(client.topics.modules())) {
        const cardId = backendId + "::" + name;
        allIds.push(cardId);
        builders[cardId] = () => buildHomeCard(client, backendId, name, onSelect, onReorder);
      }
    }
    for (const id of orderedModuleNames(allIds)) {
      const { node, dispose } = builders[id]();
      cardDisposers.push(dispose);
      grid.appendChild(node);
    }
  }
  rebuild();

  // Only the module SET (add/remove/profile swap, which can change
  // infos.template) needs a full rebuild - each card's own figures stay
  // live through its own metric-property subscription above, same
  // division of labour as renderModbar()'s per-module "signals" dot. One
  // such subscription per backend - the pool itself changing (a backend
  // added/removed) is app.js's own concern, it re-renders Home entirely
  // when that happens rather than this view tracking it.
  const unsubModules = [...backends].map(({ client }) => client.subscribe(client.topics.modules(), rebuild));

  return { node: root, dispose: () => { unsubModules.forEach((u) => u()); cardDisposers.forEach((d) => d()); } };
}

export function renderLogin(client, onDone) {
  const overlay = el("div", { class: "dialog-overlay" });
  const user = el("input", { type: "text", class: "field-input", placeholder: t("views.userPlaceholder"), style: "width:100%" });
  const pw = el("input", { type: "password", class: "field-input", placeholder: t("views.passwordPlaceholder"), style: "width:100%" });
  // Gilles, 2026-10-03: "on ne peut pas fermer la fenetre de login si on
  // veut" - same close convention as render.js's own grid create/edit
  // dialog (backdrop click + an explicit button, no onclick-only way out).
  // Dismissing it without logging in is fine even for the auto-popup case
  // (grant-client "-1") - it just means staying denied, not a dead end.
  const close = () => overlay.remove();
  const submit = () => { client.login(user.value, pw.value); close(); if (onDone) onDone(); };
  pw.addEventListener("keydown", (ev) => { if (ev.key === "Enter") submit(); });
  const dialog = el("div", { class: "dialog" }, [
    el("h3", { text: t("views.loginRequired") }),
    el("div", { class: "muted small", text: t("views.loginRequiresAuth") }),
    el("div", { class: "form-row" }, [el("label", { text: t("views.user") }), user]),
    el("div", { class: "form-row" }, [el("label", { text: t("views.password") }), pw]),
    el("div", { class: "dialog-actions" }, [
      el("button", { class: "btn", onclick: close }, t("common.close")),
      el("button", { class: "btn btn-primary", onclick: submit }, t("views.login")),
    ]),
  ]);
  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  document.body.appendChild(overlay);
}

// ---- INDI OS-level process taskmanager (issue #272) -----------------------
// Raw dump of controllerdata.systemwatcher.indiosprocesses - every
// indiserver/indi_* process the OS actually has running right now
// (Controller::scanIndiOsProcesses(), refreshed on every systemwatcher
// tick, independent of _indiserver mode), each with a kill button
// (YT/indiKillProcess). A modal, not an inline panel (Gilles: no value in
// seeing this without a specific reason to look) - opened from both the
// home "Server load" card and the INDI server panel below.
function openIndiProcessesDialog(client) {
  const list = el("ul");
  // .panel li's flex row rule (components.css) is scoped to that
  // ancestor class - without it each <li> falls back to block layout
  // (icon button stacked above the label instead of beside it). Same
  // wrapper every other such list already sits in (e.g. buildIndiPanel's
  // own activeDriversList), just reused here inside a dialog instead.
  const listPanel = el("section", { class: "panel" }, [list]);
  const unsubscribe = client.subscribe(client.topics.controllerData("systemwatcher"), (sw) => {
    const processes = (sw && sw.indiosprocesses) || [];
    list.innerHTML = "";
    if (!processes.length)
    {
      list.appendChild(el("li", { class: "muted small", text: t("views.noIndiProcesses") }));
      return;
    }
    for (const p of processes) {
      const li = el("li");
      const actions = el("div", { class: "icon-btn-row" });
      actions.appendChild(iconButton("close", t("views.kill"), () => {
        if (confirm(t("views.killIndiProcessConfirm", { binary: p.binary, pid: String(p.pid) }))) client.indiKillProcess(p.pid);
      }, { danger: true }));
      li.appendChild(actions);
      const label = `PID ${p.pid} — ${p.binary}` + (p.ppid ? ` (ppid ${p.ppid})` : "");
      li.appendChild(el("span", { class: "spacer small mono", text: label }));
      list.appendChild(li);
    }
  });
  const overlay = el("div", { class: "dialog-overlay" });
  const close = () => { unsubscribe(); overlay.remove(); };
  const dialog = el("div", { class: "dialog" }, [
    el("h3", { text: t("views.indiProcessesTitle") }),
    listPanel,
    el("div", { class: "dialog-actions" }, [
      el("button", { class: "btn", onclick: close }, t("common.close")),
    ]),
  ]);
  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  document.getElementById("dialog-root").appendChild(overlay);
}

// ---- INDI server & drivers panel -----------------------------------------
// Shared (issue #238) between the setup wizard's own first step
// (wizard.js) and GlobalDatastore's own INDI tab (templates/
// globaldatastore.js) - a second copy would drift the moment one of
// the two got a fix/tweak the other didn't. `scope` is the caller's
// own client.scope() (its subscriptions are torn down together with
// the rest of the caller's own screen/step, not separately).
// `onChange` (optional) fires every time this panel's own live data
// redraws - the wizard step uses it to know when to recompute "is
// there at least one active driver yet" (see its own `canProceed`
// gate), GlobalDatastore has no use for it and omits it.
//
// Same overlay/select/confirm shape as render.js's own openLoadProfileDialog -
// picks a name from controllerdata.indiconfigurations (object keyed by
// configuration name, see YK) and sends it as-is.
function openIndiConfigDialog(client) {
  const select = el("select", { class: "field-input" });
  const unsubscribe = client.subscribe(client.topics.controllerData("indiconfigurations"), (confs) => {
    const names = Object.keys(confs || {});
    const current = select.value;
    select.innerHTML = "";
    select.appendChild(el("option", { value: "", text: names.length ? t("views.chooseIndiConfiguration") : t("views.noIndiConfigurationsYet") }));
    for (const name of names) select.appendChild(el("option", { value: name, text: name }));
    if (names.includes(current)) select.value = current;
  });
  const overlay = el("div", { class: "dialog-overlay" });
  const close = () => { unsubscribe(); overlay.remove(); };
  const dialog = el("div", { class: "dialog" }, [
    el("h3", { text: t("views.loadIndiConfigurationTitle") }),
    select,
    el("div", { class: "dialog-actions" }, [
      el("button", { class: "btn", onclick: close }, t("common.cancel")),
      el("button", { class: "btn btn-primary", onclick: () => { if (select.value) client.indiLoadConfiguration(select.value); close(); } }, t("views.loadIndiConfiguration")),
    ]),
  ]);
  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  document.getElementById("dialog-root").appendChild(overlay);
}

// ---- USB-serial manual pairing (tier 2, issue #282) ------------------------
// A generic USB-serial adapter's own idVendor/idProduct says nothing about
// what's actually wired to it (see Controller::scanSerialDevices()'s own
// doc comment) - list whatever's connected right now (YQ) and let the user
// say what each one is (YW). Same catalogue search idiom as
// buildIndiPanel's own manageControlsBottom below, confined to whichever
// device row is currently being paired instead of one search box for the
// whole dialog.
function openSerialPairingDialog(client) {
  const list = el("ul");
  let pairingKeyOpen = null; // the one row currently showing its own driver search, if any

  function normalizeForSearch(s) {
    return s.normalize("NFD").replace(/[̀-ͯ]/g, "").toLowerCase();
  }

  function render(devices) {
    devices = devices || [];
    list.innerHTML = "";
    if (!devices.length) {
      list.appendChild(el("li", { class: "muted small", text: t("views.noSerialDevices") }));
      return;
    }
    for (const dev of devices) {
      const li = el("li");
      const label = `${dev.devnode} — ${dev.manufacturer || dev.product || (dev.vendorId + ":" + dev.productId)}`;
      li.appendChild(el("span", { class: "spacer small", text: label }));
      if (dev.knownBinary) {
        li.appendChild(el("span", { class: "muted small mono", text: dev.knownBinary }));
        li.appendChild(el("button", {
          class: "btn btn-sm",
          onclick: () => { client.indiUnpairSerialDevice(dev.pairingKey); client.indiListSerialDevices(); },
        }, t("views.unpairDevice")));
      } else {
        li.appendChild(el("button", {
          class: "btn btn-sm",
          onclick: () => { pairingKeyOpen = pairingKeyOpen === dev.pairingKey ? null : dev.pairingKey; render(devices); },
        }, t("views.pairDevice")));
      }
      list.appendChild(li);
      if (pairingKeyOpen !== dev.pairingKey) continue;

      const searchInput = el("input", { type: "text", class: "field-input", placeholder: t("views.indiDriverSearchPlaceholder") });
      const results = el("ul");
      searchInput.addEventListener("input", () => {
        const query = normalizeForSearch(searchInput.value.trim());
        results.innerHTML = "";
        if (query.length < 3) return;
        const drivers = client.get(client.topics.controllerData("indidrivers")) || [];
        for (const d of drivers) {
          if (!normalizeForSearch(`${d.label} (${d.family})`).includes(query)) continue;
          const rli = el("li");
          rli.appendChild(el("span", { class: "spacer small", text: `${d.label} (${d.family})` }));
          rli.appendChild(el("button", {
            class: "btn btn-sm btn-primary",
            onclick: () => {
              client.indiPairSerialDevice(dev.pairingKey, dev.devnode, d.binary);
              pairingKeyOpen = null;
              // The server already has the new pairing stored by the time
              // this reply comes back (pairSerialDevice() persists before
              // starting the driver) - re-asking now, rather than waiting
              // for some other trigger, is what actually shows it in this
              // same dialog as paired instead of leaving it looking stuck.
              client.indiListSerialDevices();
            },
          }, t("views.confirmPairing")));
          results.appendChild(rli);
        }
      });
      list.appendChild(el("li", {}, [searchInput, results]));
    }
  }

  const unsubscribe = client.subscribe(client.topics.controllerData("serialdevices"), render);
  client.indiListSerialDevices();

  const overlay = el("div", { class: "dialog-overlay" });
  const close = () => { unsubscribe(); overlay.remove(); };
  const dialog = el("div", { class: "dialog" }, [
    el("h3", { text: t("views.serialPairingTitle") }),
    el("div", { class: "muted small", text: t("views.serialPairingHint") }),
    el("section", { class: "panel" }, [list]),
    el("div", { class: "dialog-actions" }, [
      el("button", { class: "btn", onclick: close }, t("common.close")),
    ]),
  ]);
  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  document.getElementById("dialog-root").appendChild(overlay);
}

// indiserver: "N" means OST isn't managing INDI at all (a separately-run
// indiserver, or none). Starting/stopping/loading a driver process goes
// through a FIFO only OST's own embedded instance owns, so that part stays
// hidden in that case - but the active-drivers list below comes from a
// plain bus query (indi_getprop) that works against ANY reachable INDI
// server, so it still shows even then, and stays live afterwards too (see
// Controller::onSystemWatch(), which re-checks the bus on every tick
// regardless of this mode). Connect/disconnect (indi_setprop) act on the
// live device itself and are bus-level too, so they stay available either
// way; reload/stop act on the driver's process through the FIFO, so
// they're only shown once OST actually manages it.
export function buildIndiPanel(client, scope, onChange) {
  const indiSec = el("section", { class: "panel" });
  const indiTitle = el("h3");
  // Always visible, even when OST doesn't manage the embedded server
  // ("N" mode) - scanIndiOsProcesses() runs regardless of _indiserver, so
  // this stays useful to spot a rogue externally-run indiserver/indi_*
  // too (issue #272).
  const indiProcessesBtn = el("button", { class: "btn btn-sm", onclick: () => openIndiProcessesDialog(client) }, [icon("list_alt", { small: true }), t("views.indiProcesses")]);
  indiSec.appendChild(el("div", { class: "panel-header-row" }, [indiTitle, indiProcessesBtn]));
  const indiExternalMsg = el("div", { class: "muted small hidden", text: t("views.indiServerManagedElsewhere") });
  indiSec.appendChild(indiExternalMsg);

  // FIFO-only controls: starting/stopping the embedded process itself,
  // loading a saved driver configuration. Hidden whenever OST doesn't
  // manage the server. Split from manageControlsBottom below (the
  // catalogue search/start section) so Active drivers can sit between the
  // two - both halves still hide/show together, see renderIndi().
  const manageControlsTop = el("div", { class: "hidden" });
  const indiServerToggleBtn = el("button", { class: "btn btn-sm" }, t("views.startServer"));
  // Only meaningful while the embedded server is actually confirmed
  // running ("U") - loading a configuration while it's down or starting
  // would just fail silently, same reasoning as the rest of this panel's
  // own enabled/disabled split.
  const indiLoadConfigBtn = el("button", { class: "btn btn-sm hidden", onclick: () => openIndiConfigDialog(client) }, [icon("folder_open", { small: true }), t("views.loadIndiConfiguration")]);
  // Hardware auto-detect (issue #282) - same "only once the embedded
  // server is actually running" gating as loadConfigBtn above: scanning
  // just writes "start <binary>" to the same FIFO loading a driver does.
  const scanHardwareBtn = el("button", { class: "btn btn-sm hidden", onclick: () => client.indiStartAndScan() }, [icon("usb", { small: true }), t("views.scanKnownHardware")]);
  const pairSerialBtn = el("button", { class: "btn btn-sm hidden", onclick: () => openSerialPairingDialog(client) }, [icon("cable", { small: true }), t("views.pairSerialDevices")]);
  manageControlsTop.appendChild(el("div", { class: "form-row" }, [indiServerToggleBtn, indiLoadConfigBtn]));
  manageControlsTop.appendChild(el("div", { class: "form-row" }, [scanHardwareBtn, pairSerialBtn]));
  indiSec.appendChild(manageControlsTop);

  // Active drivers (indiactivedrivers) - shown either way, see this
  // function's own doc comment above. Ahead of the "start a driver"
  // catalogue below it (a separate, less-often-used action), with a
  // separator between the two.
  const connectAllBtn = el("button", { class: "btn btn-sm", onclick: connectAll }, t("views.connectAll"));
  indiSec.appendChild(el("div", { class: "panel-header-row" }, [
    el("div", { class: "muted small", text: t("views.activeIndiDrivers") }),
    connectAllBtn,
  ]));
  const activeDriversList = el("ul");
  indiSec.appendChild(activeDriversList);

  const manageControlsBottom = el("div", { class: "hidden" });
  manageControlsBottom.appendChild(el("div", { class: "settings-sep" }));
  indiSec.appendChild(manageControlsBottom);

  // Gilles, 2026-10-13 (both here and the setup wizard's own step 1, which
  // reuses this same panel - see this function's own doc comment): one
  // click to connect every currently active driver's device, instead of
  // each one individually. Same indiConnectDriver() the per-driver button
  // already calls, just looped.
  function connectAll() {
    const activeDrivers = client.get(client.topics.controllerData("indiactivedrivers")) || [];
    for (const d of activeDrivers) client.indiConnectDriver(d.binary);
  }

  // Free-text search (driverSearchInput is created once, outside any
  // subscription, same caution as labelInput above - never touched again
  // after creation) over the full driver catalogue (indidrivers), each
  // result with its own "start" button. Filtering only kicks in from 3
  // characters - the catalogue is in the hundreds on a full INDI install,
  // not worth listing unfiltered. Starting a new driver needs the FIFO,
  // so this whole zone lives in manageControlsBottom too.
  manageControlsBottom.appendChild(el("div", { class: "muted small", text: t("views.startIndiDriver") }));
  const driverSearchInput = el("input", { type: "text", class: "field-input", placeholder: t("views.indiDriverSearchPlaceholder") });
  manageControlsBottom.appendChild(driverSearchInput);
  const availableDriversList = el("ul");
  manageControlsBottom.appendChild(availableDriversList);

  // Case- and accent-insensitive: NFD-normalize then strip the combining
  // diacritical marks Unicode splits accents into, so "é" and "e" compare
  // equal (e.g. "Celestron" / "télescope").
  function normalizeForSearch(s) {
    return s.normalize("NFD").replace(/[̀-ͯ]/g, "").toLowerCase();
  }

  function renderAvailableDrivers() {
    const query = normalizeForSearch(driverSearchInput.value.trim());
    availableDriversList.innerHTML = "";
    if (query.length < 3) return;
    const drivers = client.get(client.topics.controllerData("indidrivers")) || [];
    for (const d of drivers) {
      if (!normalizeForSearch(`${d.label} (${d.family})`).includes(query)) continue;
      const li = el("li");
      li.appendChild(el("span", { class: "spacer small", text: `${d.label} (${d.family})` }));
      li.appendChild(el("button", { class: "btn btn-sm", onclick: () => client.indiLoadDriver(d.binary) }, t("views.start")));
      availableDriversList.appendChild(li);
    }
  }
  driverSearchInput.addEventListener("input", renderAvailableDrivers);

  function renderIndi() {
    const indiserver = client.get(client.topics.controllerData("indiserver"));
    const enabled = indiserver !== "N";
    indiTitle.textContent = t("views.indiServerPrefix") + (enabled ? t("views.enabled") : t("views.disabled"));
    indiExternalMsg.classList.toggle("hidden", enabled);
    manageControlsTop.classList.toggle("hidden", !enabled);
    manageControlsBottom.classList.toggle("hidden", !enabled);
    if (enabled) {
      const running = indiserver === "U";
      indiServerToggleBtn.textContent = running ? t("views.stopServer") : t("views.startServer");
      indiServerToggleBtn.onclick = running ? () => client.indiStop() : () => client.indiStart();
      indiLoadConfigBtn.classList.toggle("hidden", !running);
      scanHardwareBtn.classList.toggle("hidden", !running);
      pairSerialBtn.classList.toggle("hidden", !running);
    }
    const activeDrivers = client.get(client.topics.controllerData("indiactivedrivers")) || [];
    connectAllBtn.disabled = activeDrivers.length === 0;
    activeDriversList.innerHTML = "";
    for (const d of activeDrivers) {
      // Buttons first, label last (.spacer - takes the rest of the row,
      // truncating label text before button text) - denser than label
      // above/buttons below, wraps onto its own line only if the row
      // genuinely has no room left.
      const li = el("li");
      const actions = el("div", { class: "icon-btn-row" });
      // Connect/disconnect act on the device itself (YC/YD), separate from
      // the driver process (reload/stop). Controller::startIndiDriver()
      // now connects automatically shortly after starting (issue #273),
      // so these mostly serve as a manual override (e.g. disconnecting on
      // purpose, or reconnecting one that failed to come up on its own).
      // Reload/stop act on the process through the FIFO, so they only
      // make sense once OST actually manages the server.
      actions.appendChild(iconButton("link", t("views.connect"), () => client.indiConnectDriver(d.binary)));
      actions.appendChild(iconButton("link_off", t("views.disconnect"), () => client.indiDisconnectDriver(d.binary)));
      if (enabled) {
        actions.appendChild(iconButton("refresh", t("views.reload"), () => client.indiReloadDriver(d.binary)));
        actions.appendChild(iconButton("stop", t("views.stop"), () => client.indiStopDriver(d.binary), { danger: true }));
      }
      li.appendChild(actions);
      // d.name (controller.cpp's activeIndiDriversToVariant()) is the
      // live device name, not the generic catalogue label - always at
      // least as specific, and the only way to tell two physical units
      // of the same mdpd driver apart (e.g. two PlayerOne cameras would
      // otherwise both read "PlayerOne CCD" here).
      li.appendChild(el("span", { class: "spacer small indi-driver-label", text: `${d.name} (${d.family})` }));
      activeDriversList.appendChild(li);
    }
    if (onChange) onChange();
  }
  scope.subscribe(client.topics.controllerData("indiserver"), renderIndi);
  scope.subscribe(client.topics.controllerData("indidrivers"), renderIndi);
  scope.subscribe(client.topics.controllerData("indiactivedrivers"), renderIndi);
  scope.subscribe(client.topics.controllerData("indidrivers"), renderAvailableDrivers);

  return indiSec;
}

// Wraps a live-rebuild function (e.g. a <select>'s options, torn down and
// recreated from a backend push) so it's deferred while `selectEl` itself
// is focused/mid-interaction instead of running right away. A native
// select's own dropdown is a one-shot OS gesture tied to the tap that
// opens it - rebuilding its options out from under that exact gesture
// cancels it silently on Android, same root cause as panels.js's
// raisePanel, just triggered by the select's own live update instead of
// an ancestor's. Flushes with whatever the latest call provided once the
// select settles (change or blur).
function guardSelectRebuild(selectEl, rebuild) {
  let pending = null;
  function flush() {
    if (!pending) return;
    const args = pending;
    pending = null;
    rebuild(...args);
  }
  selectEl.addEventListener("change", flush);
  selectEl.addEventListener("blur", flush);
  return (...args) => {
    if (document.activeElement === selectEl) { pending = args; return; }
    rebuild(...args);
  };
}

// Named configurations (save current state as/load) - its own section,
// extracted out of buildModulesConfPanel() below so GlobalDatastore's own
// docked template (templates/globaldatastore.js) can give it its own tab
// instead of bundling it with Load a module/Loaded modules.
// `includeWizardButton` - false there, since the setup wizard shortcut
// already has its own spot elsewhere (GlobalDatastore's overview tab).
export function buildConfigurationsPanel(client, scope, { includeWizardButton = true } = {}) {
  const body = el("section", { class: "panel" });
  body.appendChild(el("div", { class: "muted small", text: t("views.configurations") }));
  const confList = el("ul");
  body.appendChild(confList);
  const nameInput = el("input", { type: "text", class: "field-input", placeholder: t("views.configNamePlaceholder") });
  const saveRow = [nameInput, el("button", { class: "btn btn-primary btn-sm", onclick: () => { if (nameInput.value) client.saveConfiguration(nameInput.value); } }, t("views.saveCurrentAs"))];
  if (includeWizardButton) saveRow.push(el("button", { class: "btn btn-sm", onclick: () => openSetupWizard(client) }, [icon("auto_fix_high", { small: true }), t("wizard.title")]));
  body.appendChild(el("div", { class: "form-row" }, saveRow));
  // Each configuration is a collapsible <details> (same .prop-group look as
  // render.js's own property groups) rather than a plain <li> - issue #263,
  // reproducing what OstErix (rooster) already does: let Gilles see a
  // configuration's actual contents (which module instances + which INDI
  // drivers it will start) before loading it, not just a module count.
  function renderConfigurations() {
    const confs = client.get(client.topics.controllerData("availableconfs")) || {};
    const indiConfs = client.get(client.topics.controllerData("indiconfigurations")) || {};
    const currentconf = client.get(client.topics.controllerData("currentconf"));
    confList.innerHTML = "";
    for (const [name, modlist] of Object.entries(confs)) {
      const details = el("details", { class: "prop-group" });
      const summary = el("summary");
      summary.appendChild(el("span", { class: "spacer", text: `${name}${currentconf === name ? t("views.current") : ""} — ${(modlist || []).length} ${t("views.moduleCountSuffix")}` }));
      // Buttons nested in a <summary> still trigger its native open/close
      // toggle by default (the click bubbles up to the <details> disclosure
      // behavior) - preventDefault() here, same trick used to keep
      // mat-expansion-panel-header's own action button independent of the
      // panel's expand/collapse in OstErix.
      summary.appendChild(el("button", { class: "btn btn-sm", onclick: (ev) => { ev.preventDefault(); client.loadConfiguration(name); } }, t("views.load")));
      summary.appendChild(iconButton("delete", t("views.deleteConfiguration"), (ev) => {
        ev.preventDefault();
        if (confirm(t("views.deleteConfigurationConfirm", { name }))) client.deleteConfiguration(name);
      }, { danger: true }));
      details.appendChild(summary);

      const bodyEl = el("div", { class: "prop-group-body" });
      bodyEl.appendChild(el("div", { class: "muted small", text: t("views.configModulesLabel") }));
      const modUl = el("ul");
      for (const m of modlist || []) {
        const li = el("li");
        const profileSuffix = m.profilename ? ` (${m.profilename})` : "";
        li.appendChild(el("span", { class: "mono small", text: `${m.modulelabel} — ${m.moduletype}${profileSuffix}` }));
        modUl.appendChild(li);
      }
      bodyEl.appendChild(modUl);

      bodyEl.appendChild(el("div", { class: "muted small", text: t("views.configIndiDriversLabel") }));
      const drivers = indiConfs[name] || [];
      if (drivers.length) {
        const drvUl = el("ul");
        for (const d of drivers) drvUl.appendChild(el("li", {}, [el("span", { class: "mono small", text: d })]));
        bodyEl.appendChild(drvUl);
      } else {
        bodyEl.appendChild(el("div", { class: "muted small", text: t("views.configNoIndiDrivers") }));
      }
      details.appendChild(bodyEl);
      confList.appendChild(details);
    }
  }
  // availableconfs, indiconfigurations and currentconf arrive as independent
  // uc keys (a uc only ever carries one) but all three feed this same list
  // — any one of them redraws it, each reading the others' latest value
  // fresh.
  scope.subscribe(client.topics.controllerData("availableconfs"), renderConfigurations);
  scope.subscribe(client.topics.controllerData("indiconfigurations"), renderConfigurations);
  scope.subscribe(client.topics.controllerData("currentconf"), renderConfigurations);
  return body;
}

// Load a module + Loaded modules, plus the Configurations panel above
// unless the caller already shows it elsewhere (GlobalDatastore's own
// dedicated tab - `includeConfigurations: false`, its only caller today).
export function buildModulesConfPanel(client, scope, { includeConfigurations = true } = {}) {
  const confBody = el("section", { class: "panel" });
  if (includeConfigurations) {
    const confNode = buildConfigurationsPanel(client, scope);
    confNode.classList.remove("panel");
    confBody.appendChild(confNode);
    confBody.appendChild(el("div", { class: "settings-sep" }));
  }

  // ---- Load a module ----
  // labelInput is created once, outside any subscription — this is the
  // field issue #231 was filed about, it must never be touched again
  // after the user starts typing in it. profileSelect is a dropdown, not
  // a free-text field, matching OstErix's own Load module dialog
  // (global-parameters.component.ts LoadModuleDialogComponent): options
  // come from controllerdata.profiles, keyed by the library name with its
  // first letter uppercased and the rest lowercased (see
  // controller.en.md's "profiles keying" warning — not a plain capitalize,
  // and not the same string as libSelect's own stripped value).
  confBody.appendChild(el("div", { class: "muted small", text: t("views.loadAModule") }));
  const libSelect = el("select", { class: "field-input" });
  const labelInput = el("input", { type: "text", class: "field-input", placeholder: t("views.instanceLabelPlaceholder") });
  const profileSelect = el("select", { class: "field-input" });
  confBody.appendChild(el("div", { class: "form-row" }, [libSelect, labelInput, profileSelect,
    el("button", { class: "btn btn-primary btn-sm", onclick: () => { if (labelInput.value) client.loadModule(libSelect.value, labelInput.value, profileSelect.value || undefined); } }, t("views.load")),
    iconButton("refresh", t("views.rescanLibraries"), () => client.rescanModuleLibraries()),
  ]));

  // Rebuilds profileSelect's options for whichever library is currently
  // selected. Called both when `profiles` itself updates and when the
  // user switches libraries (via libSelect's own "change" listener below)
  // — a library switch naturally resets the selection to "none" here,
  // same as OstErix's onLibraryChange(), since the old value almost never
  // matches an option in the new library's own profile list.
  function renderProfilesNow() {
    const profiles = client.get(client.topics.controllerData("profiles")) || {};
    const profileKey = libSelect.value ? libSelect.value.charAt(0).toUpperCase() + libSelect.value.slice(1).toLowerCase() : "";
    const options = Array.isArray(profiles[profileKey]) ? profiles[profileKey] : [];
    const prevValue = profileSelect.value;
    profileSelect.innerHTML = "";
    profileSelect.appendChild(el("option", { value: "", text: t("views.profileOptionalPlaceholder") }));
    for (const p of options) profileSelect.appendChild(el("option", { value: p, text: p }));
    if (options.includes(prevValue)) profileSelect.value = prevValue;
  }
  const renderProfiles = guardSelectRebuild(profileSelect, renderProfilesNow);
  libSelect.addEventListener("change", renderProfiles);

  const rebuildLibSelect = guardSelectRebuild(libSelect, (libs) => {
    // libraries is static in practice (scanned once at server startup) but
    // keep the currently selected library across a redraw regardless.
    const prevValue = libSelect.value;
    libSelect.innerHTML = "";
    for (const key of Object.keys(libs || {})) {
      const stripped = key.startsWith("libost") ? key.slice(6) : key;
      // Each library's own "description" metadata (every module's own
      // constructor sets one, e.g. "Allsky camera module") reads far
      // better than the raw libost* file name - falls back to the key
      // itself for the rare case an older server sent none.
      const label = (libs[key] && libs[key].description) || key;
      libSelect.appendChild(el("option", { value: stripped, text: label }));
    }
    if ([...libSelect.options].some((o) => o.value === prevValue)) libSelect.value = prevValue;
    renderProfiles();
  });
  scope.subscribe(client.topics.controllerData("libraries"), rebuildLibSelect);
  scope.subscribe(client.topics.controllerData("profiles"), renderProfiles);

  confBody.appendChild(el("div", { class: "settings-sep" }));

  // ---- Loaded modules ----
  // "Kill all" (Gilles, 2026-10-13, this panel only - explicitly
  // NOT the setup wizard) - same client.killModule() loop a user would do
  // by hand one row at a time, GlobalDatastore excluded same as the
  // per-row button below (the backend itself refuses to kill it anyway,
  // Controller::onExternalEvent's MK case). Disabled whenever there is
  // nothing to kill, kept in sync by the same subscription that redraws
  // the list.
  confBody.appendChild(el("div", { class: "muted small", text: t("views.loadedModules") }));
  const killAllBtn = el("button", { class: "btn btn-sm btn-danger", text: t("views.killAll"), onclick: killAll });
  confBody.appendChild(el("div", { class: "form-row" }, [killAllBtn]));
  const modList = el("ul");
  confBody.appendChild(modList);
  function killAll() {
    const names = (client.get(client.topics.modules()) || []).filter((n) => n !== "GlobalDatastore");
    if (names.length === 0) return;
    if (!confirm(t("views.killAllConfirm", { count: String(names.length) }))) return;
    for (const name of names) client.killModule(name);
  }
  scope.subscribe(client.topics.modules(), (names) => {
    modList.innerHTML = "";
    const killable = (names || []).filter((n) => n !== "GlobalDatastore");
    killAllBtn.disabled = killable.length === 0;
    for (const name of names || []) {
      const li = el("li");
      li.appendChild(el("span", { class: "spacer mono small", text: name }));
      if (name !== "GlobalDatastore") li.appendChild(el("button", { class: "btn btn-sm btn-danger", onclick: () => { if (confirm(t("views.unloadConfirm", { name }))) client.killModule(name); } }, t("views.kill")));
      modList.appendChild(li);
    }
  });

  return confBody;
}

// ---- logs: shared row/level-select building -------------------------------
// Two different screens used to be one floating panel trying to serve
// both at once: buildModuleLogsBody() below fills a per-module panel
// (quicknav's own "this module's messages", no module picker needed -
// the module is already known), while buildLogsPanel() further down is
// the full backend-wide browser (module + level filters) embedded in
// GlobalDatastore's own Logs section. Only the row rendering and the
// level <select> are actually identical between the two, so just those
// are shared.
function buildLogRow(entry) {
  return el("div", { class: "log-panel-row log-" + (LOG_LEVELS[entry.l] || "info") }, [
    el("span", { class: "log-panel-time", text: String(entry.d || "").replace(/^.*[ T]/, "").slice(0, 8) }),
    el("span", { class: "log-panel-src", text: entry.c || "" }),
    el("span", { class: "log-panel-msg", text: entry.t || "" }),
  ]);
}
// Newest first (reversed from the wire's own append order) so the most
// recent entry is visible without scrolling, and the "stay pinned so new
// entries remain visible without having to re-scroll" check flips from
// atBottom to atTop to match: new rows now land at the TOP, not the
// bottom.
function rebuildLogRows(list, logs, passes) {
  const atTop = list.scrollTop < 24;
  list.innerHTML = "";
  for (const entry of (logs || []).filter(passes).slice().reverse()) list.appendChild(buildLogRow(entry));
  if (atTop) list.scrollTop = 0;
}
function buildLevelSelect(initialValue) {
  const levelSel = el("select", { class: "field-input log-filter-level" });
  for (const [key, label] of [
    ["0", t("views.logLevelAll")], ["1", t("views.logLevelInfo")], ["2", t("views.logLevelWarning")],
    ["3", t("views.logLevelError")], ["4", t("views.logLevelCritical")],
  ]) {
    levelSel.appendChild(el("option", { value: key }, label));
  }
  levelSel.value = initialValue;
  return levelSel;
}

// ---- per-module floating logs panel ----------------------------------------
// A plain Panels.make() panel like any other module panel (Values, Tilt,
// ...) rather than a persistent cross-module singleton - app.js's own
// module-mount code calls Panels.setScope()+this, same (backendId,
// moduleName) scope every other panel of that module already uses, so
// its position and collapsed/visible state come for free from the same
// per-module storage, survive a profile reload exactly like Values/Tilt
// do, and don't leak into whatever module is opened next. No module
// picker here - always the one module that owns it. Returns an unsub
// function for the caller's own dispose chain.
const LOG_LEVEL_KEY = "ostcore-ui3:logs:level";
export function buildModuleLogsBody(body, client, moduleName) {
  body.classList.add("log-panel-body");

  let level = "0";
  try { level = localStorage.getItem(LOG_LEVEL_KEY) || "0"; } catch (e) { /* ignore */ }

  const toolbar = el("div", { class: "log-toolbar" });
  const levelSel = buildLevelSelect(level);
  const purgeBtn = iconButton("delete", t("views.logPurge"), () => {
    if (confirm(t("views.logPurgeModuleConfirm", { module: moduleName }))) client.purgeLogs([moduleName]);
  }, { danger: true });
  toolbar.append(levelSel, purgeBtn);
  body.appendChild(toolbar);

  const list = el("div", { class: "log-panel-list" });
  body.appendChild(list);

  function passes(entry) {
    if ((entry.l | 0) < (level | 0)) return false;
    return entry.c === moduleName;
  }

  const unsub = client.subscribe(client.topics.logs(), (logs) => rebuildLogRows(list, logs, passes));
  levelSel.addEventListener("change", () => {
    level = levelSel.value;
    try { localStorage.setItem(LOG_LEVEL_KEY, level); } catch (e) { /* ignore */ }
    rebuildLogRows(list, client.get(client.topics.logs()), passes);
  });
  return unsub;
}

// ---- GlobalDatastore's own backend-wide Logs section -----------------------
// Full browser - every emitter that has logged something (a module, but
// also Controller, GlobalDatastore itself, the websocket layer, ...) plus
// the minimum level, embedded as a plain settings-screen section
// (templates/globaldatastore.js) rather than a floating panel: no
// position to manage, no draggable chrome, it's just always there.
//
// Emitters are a row of toggles (All/None plus one per emitter, each
// carrying its own worst-level dot) instead of a single-choice dropdown,
// so several can be watched at once - an emitter isn't necessarily a
// module (Controller and GlobalDatastore itself log too). Three
// states drive which emitters pass: "all" and "none" are a single flag
// (so a brand new emitter that starts logging later is included/excluded
// without having to touch it by hand), "custom" is the explicit set below
// - the usual "select all / select none / pick some" idiom. Toggling one
// emitter while in "all" or "none" switches to "custom" seeded from every
// currently-known emitter minus/plus the one just clicked.
const LOG_FILTER_KEY = "ostcore-ui3:logs:filter";
function loadLogFilter() {
  try { return JSON.parse(localStorage.getItem(LOG_FILTER_KEY)) || {}; } catch (e) { return {}; }
}
function saveLogFilter(f) {
  try { localStorage.setItem(LOG_FILTER_KEY, JSON.stringify(f)); } catch (e) { /* ignore */ }
}

export function buildLogsPanel(client, scope) {
  const filter = loadLogFilter();
  if (!filter.level) filter.level = "0";
  if (filter.sourcesMode !== "none" && filter.sourcesMode !== "custom") filter.sourcesMode = "all";
  if (!Array.isArray(filter.sources)) filter.sources = [];

  const root = el("div", { class: "log-panel-body" });
  const sourceBar = el("div", { class: "log-source-filter" });
  root.appendChild(sourceBar);
  const toolbar = el("div", { class: "log-toolbar" });
  const levelSel = buildLevelSelect(filter.level);
  const purgeBtn = iconButton("delete", t("views.logPurge"), () => {
    openPurgeLogsDialog(client, knownSources(client.get(client.topics.logs())).sort());
  }, { danger: true });
  toolbar.append(levelSel, purgeBtn);
  root.appendChild(toolbar);

  const list = el("div", { class: "log-panel-list" });
  root.appendChild(list);

  function sourceSelected(src) {
    if (filter.sourcesMode === "all") return true;
    if (filter.sourcesMode === "none") return false;
    return filter.sources.includes(src);
  }
  function passes(entry) {
    if ((entry.l | 0) < (filter.level | 0)) return false;
    return sourceSelected(entry.c || "");
  }
  function knownSources(logs) {
    return [...new Set((logs || []).map((e) => e.c).filter(Boolean))];
  }
  function toggleSource(src, logs) {
    if (filter.sourcesMode === "all") filter.sources = knownSources(logs).filter((s) => s !== src);
    else if (filter.sourcesMode === "none") filter.sources = [src];
    else if (filter.sources.includes(src)) filter.sources = filter.sources.filter((s) => s !== src);
    else filter.sources = [...filter.sources, src];
    filter.sourcesMode = "custom";
    saveLogFilter(filter);
    refresh(client.get(client.topics.logs()));
  }

  const allBtn = el("button", { class: "btn btn-sm toggle-btn", text: t("views.logSourceAll") });
  const noneBtn = el("button", { class: "btn btn-sm toggle-btn", text: t("views.logSourceNone") });
  allBtn.addEventListener("click", () => {
    filter.sourcesMode = "all"; filter.sources = [];
    saveLogFilter(filter);
    refresh(client.get(client.topics.logs()));
  });
  noneBtn.addEventListener("click", () => {
    filter.sourcesMode = "none"; filter.sources = [];
    saveLogFilter(filter);
    refresh(client.get(client.topics.logs()));
  });

  // Rebuilt on every log update: the emitter list grows as new ones start
  // logging, and each one's own badge dot (its current worst level) needs
  // to stay live too. A custom selection keeps any emitter it names even
  // if that one has gone quiet (no entries right now) or disappeared
  // (module unloaded) - same reasoning the old module dropdown already
  // had for its own current selection.
  function refresh(logs) {
    const sources = knownSources(logs);
    for (const s of filter.sources) if (!sources.includes(s)) sources.push(s);
    sources.sort();

    const worstBySource = new Map();
    for (const e of logs || []) {
      if (!e.c) continue;
      if ((e.l | 0) > (worstBySource.get(e.c) || 0)) worstBySource.set(e.c, e.l | 0);
    }

    sourceBar.innerHTML = "";
    allBtn.classList.toggle("active", filter.sourcesMode === "all");
    noneBtn.classList.toggle("active", filter.sourcesMode === "none");
    sourceBar.append(allBtn, noneBtn);
    for (const src of sources) {
      const worst = worstBySource.get(src) || 0;
      const dot = el("span", { class: "log-source-dot" });
      if (worst === 2) dot.classList.add("level-warning");
      else if (worst === 3) dot.classList.add("level-error");
      else if (worst >= 4) dot.classList.add("level-critical");
      const btn = el("button", { class: "btn btn-sm toggle-btn" + (sourceSelected(src) ? " active" : "") }, [src, dot]);
      btn.addEventListener("click", () => toggleSource(src, logs));
      sourceBar.appendChild(btn);
    }

    rebuildLogRows(list, logs, passes);
  }

  scope.subscribe(client.topics.logs(), refresh);
  levelSel.addEventListener("change", () => {
    filter.level = levelSel.value;
    saveLogFilter(filter);
    rebuildLogRows(list, client.get(client.topics.logs()), passes);
  });

  return root;
}

// Trash button's own popup (buildLogsPanel above) - a plain checkbox per
// known emitter, same .dialog-overlay/.dialog shell as every other simple
// dialog in this app (credits.js's openCreditsDialog(), for one). Not the
// same selection as the display filter above (that one decides what you
// currently SEE; this one decides what gets permanently removed), so it
// starts with nothing checked rather than mirroring it.
function openPurgeLogsDialog(client, sources) {
  const overlay = el("div", { class: "dialog-overlay" });
  const closeBtn = el("button", { class: "btn-icon", title: t("common.close"), onclick: () => overlay.remove() }, [icon("close")]);

  const checks = [];
  const list = el("div", { class: "log-purge-list" });
  for (const src of sources) {
    const cb = el("input", { type: "checkbox" });
    checks.push({ src, cb });
    list.appendChild(el("label", { class: "log-purge-row" }, [cb, el("span", { text: src })]));
  }

  const purgeBtn = el("button", { class: "btn btn-sm btn-danger", text: t("views.logPurgeSelected") });
  purgeBtn.disabled = true;
  list.addEventListener("change", () => { purgeBtn.disabled = !checks.some((c) => c.cb.checked); });
  purgeBtn.addEventListener("click", () => {
    const selected = checks.filter((c) => c.cb.checked).map((c) => c.src);
    if (selected.length === 0) return;
    client.purgeLogs(selected);
    overlay.remove();
  });
  const cancelBtn = el("button", { class: "btn btn-sm", text: t("common.cancel"), onclick: () => overlay.remove() });

  const dialog = el("div", { class: "dialog log-purge-dialog" }, [
    el("div", { class: "panel-header-row" }, [el("h3", { text: t("views.logPurge") }), closeBtn]),
    el("p", { class: "muted small", text: t("views.logPurgeHint") }),
    list,
    el("div", { class: "form-row" }, [cancelBtn, purgeBtn]),
  ]);
  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) overlay.remove(); });
  document.getElementById("dialog-root").appendChild(overlay);
}
