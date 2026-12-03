// UI3/js/app.js — wires core/ (connection + datastore, unmodified) to the
// render/views/panels/templates layers. Same app-level responsibilities as
// UI2/js/app.js (which screen is active, the module bar, the connect/login
// flow) — see that file's header for why the dispatcher-per-message-type
// pattern is gone: each screen subscribes directly to the core topic(s) it
// needs instead. UI3-specific: a module renders as floating panels on a
// shared canvas instead of a single docked node — see renderContentNow().

import { createClient, deriveUrlsFromHost, cleanHost, normalizeMediaUrl } from "../core/index.js";
import { renderModuleView, buildParamsPanel, setDialogRoot, setQuickNavRoot, getDisableTemplates } from "./render.js";
import { renderModbar, renderHome, renderLogin, buildModuleLogsBody, tintHeader } from "./views.js";
import { openCreditsDialog } from "./credits.js";
import { el, icon, iconButton } from "./dom.js";
import * as Panels from "./panels.js";
import { setBgLayer } from "./imagelayer.js";
import { templates } from "./templates/index.js";
import { setLanguage, getLanguage, t } from "./i18n.js";
import * as zeroconf from "./zeroconf.js";
import { showToast } from "./toast.js";

// A pool of active backends (issue #256) instead of a single global
// client - each createClient() instance gets a few extra fields bolted
// on directly (backendId/host/ssl/mediaBaseUrl), set once below in
// addBackend(), rather than teaching core/ (which stays agnostic of
// there ever being more than one backend) about any of this.
const backends = new Map(); // backendId -> {id, client, host, ssl, loginShown, unsubscribers}
let activeBackendId = null; // which backend's modules the modbar/module view currently show - null on Home/empty pool

const modbarEl = document.getElementById("modbar");
const topRightEl = document.getElementById("top-right");
const topRightMoreEl = document.getElementById("top-right-more");
const topRightItemsEl = document.getElementById("top-right-items");
const panelLayerEl = document.getElementById("panel-layer");
const dockedViewEl = document.getElementById("docked-view");
const quicknavEl = document.getElementById("quicknav");
const quicknavNavEl = document.getElementById("quicknav-nav");
const quicknavSepEl = document.getElementById("quicknav-sep");
Panels.setLayer(panelLayerEl);
setBgLayer(document.getElementById("bg-layer"));
setQuickNavRoot(quicknavNavEl, quicknavSepEl);
// One listener, registered once (not per-render, unlike the quicknav
// buttons themselves which get rebuilt on every module change) — keeps a
// quicknav button's "active" state in sync when a panel's visibility
// changes some other way, not just when the quicknav button itself was
// clicked.
panelLayerEl.addEventListener("panelvisibility", (ev) => {
  const btn = quicknavNavEl.querySelector(`[data-panel-id="${ev.detail.id}"]`);
  if (btn) btn.classList.toggle("active", ev.detail.visible);
  updateHideAllToggle();
});
// #panel-layer used to silently swallow every pointer event aimed at empty
// canvas space (no panel there) before it could reach whatever's behind it
// (#bg-image's click-to-viewer, then the sky-dome's own wheel-zoom/drag —
// same root cause, just surfacing under a different name each time: first
// "le clic sur l'image de fond ne marche pas", Gilles 2026-09-29). Fixed
// once, generically, in panels.css instead of forwarding one event type at
// a time (click here, then wheel, then mousedown/mousemove for the sky
// drag...): #panel-layer itself is pointer-events:none, only .panel-float
// (and everything inside it) opts back into pointer-events:auto — see
// panels.css's own comment for why that doesn't cost #panel-layer's
// wheel-scroll capability (togglePanel()'s scrollIntoView() is the actual
// established way to reach an off-screen panel, not manual scrolling).
const connToggleEl = document.getElementById("conn-toggle");
const settingsBoxEl = document.getElementById("controller-settings-box");
const recentServersTitleEl = document.getElementById("recent-servers-title");
const recentServersListEl = document.getElementById("recent-servers-list");
const langButtonsEl = document.getElementById("lang-buttons");
const serverHostInput = document.getElementById("server-host");
const serverSslToggleEl = document.getElementById("server-ssl-toggle");
const serverSslLabelEl = document.getElementById("server-ssl-label");
const themeToggle = document.getElementById("theme-toggle");
const loginToggleEl = document.getElementById("login-toggle");
const paramsToggleEl = document.getElementById("params-toggle");
const hideAllToggleEl = document.getElementById("hide-all-toggle");
const reorganizeToggleEl = document.getElementById("reorganize-toggle");
const moduleLogsToggleEl = document.getElementById("module-logs-toggle");
const moduleLogsBadgeDotEl = document.getElementById("module-logs-badge-dot");
const dialogRootEl = document.getElementById("dialog-root");
const connectBtnLabelEl = document.getElementById("connect-btn-label");
const activeBackendsTitleEl = document.getElementById("active-backends-title");
const activeBackendsListEl = document.getElementById("active-backends-list");
const clearCacheBtnEl = document.getElementById("clear-cache-btn");
const clearCacheBtnLabelEl = document.getElementById("clear-cache-btn-label");
const discoverRowEl = document.getElementById("discover-row");
const discoverBtnEl = document.getElementById("discover-btn");
const discoverBtnLabelEl = document.getElementById("discover-btn-label");
const discoverResultsEl = document.getElementById("discover-results");
const creditsBtnEl = document.getElementById("credits-btn");
const creditsBtnLabelEl = document.getElementById("credits-btn-label");

// Highlights whichever flag button matches the current language.
function syncLangButtons() {
  const current = getLanguage();
  for (const btn of langButtonsEl.querySelectorAll(".lang-flag-btn")) btn.classList.toggle("active", btn.dataset.lang === current);
}

// Same localStorage pattern as theme/zoom below - i18n.js's own
// currentLang is otherwise pure in-memory, so it silently fell back to
// English on every reload (Gilles, noticed after Ctrl+Shift+R). Restored
// here, ahead of any connect() call further down, so the very first
// connection already requests the right language instead of "en".
const langStored = localStorage.getItem("ostcore-ui3.lang");
if (langStored) setLanguage(langStored);

// Static chrome (this file's own top-right icon chips + the connect bar) is
// never rebuilt from a server dump the way a module's panels are, so a
// language change needs to touch it explicitly — called once at boot and
// again every time the language actually changes (connect, or a flag
// button's own click handler below). Everything else UI3-local
// (module panels, system views, login...) is rebuilt from client-driven
// events that already run after setLanguage() has updated i18n.js's
// current language, so those pick it up for free.
function applyStaticLabels() {
  paramsToggleEl.title = t("chrome.parameters");
  updateHideAllToggle();
  reorganizeToggleEl.title = t("chrome.reorganizePanels");
  topRightMoreEl.title = t("chrome.moreMenu");
  zoomToggleEl.title = t("chrome.uiSize");
  themeToggle.title = t("chrome.toggleTheme");
  loginToggleEl.title = t("chrome.login");
  moduleLogsToggleEl.title = t("chrome.logs");
  connectBtnLabelEl.textContent = t("chrome.connect");
  clearCacheBtnLabelEl.textContent = t("chrome.clearCache");
  creditsBtnLabelEl.textContent = t("credits.title");
  discoverBtnLabelEl.textContent = t("chrome.discover");
  applyFocusedConnStatus();
  syncLangButtons();
  activeBackendsTitleEl.textContent = t("chrome.activeBackends");
  renderActiveBackends();
  recentServersTitleEl.textContent = t("chrome.recentServers");
  renderRecentServers();
}

// A button, not a checkbox (render.js's own boolean-element convention,
// Gilles 2026-09-27: "il faut mettre des boutons plutot que des puces ou
// des cases a cocher", reused here for the new SSL toggle - see
// index.html's own comment on replacing the old #ws-url/#media-url pair).
function sslOn() { return serverSslToggleEl.classList.contains("active"); }
function setSsl(on) {
  serverSslToggleEl.classList.toggle("active", on);
  serverSslToggleEl.querySelector(".material-icons").textContent = on ? "lock" : "lock_open";
}
serverSslToggleEl.addEventListener("click", () => setSsl(!sslOn()));

// Plain modal now, not a dedicated view (Gilles: the old Controller
// screen's own quicknav/floating-panel machinery served no purpose once
// all it held was this one box) - #controller-settings-box (index.html,
// connect/SSL/discover/language/clear-cache/credits, all wired below)
// reparented into a dialog exactly like openParamsDialog() does for a
// module's own Parameters box. Its own content (active backends, recent
// servers) isn't tied to any one backend, so there's no focus to pass in,
// unlike the old selectView(activeBackendId, "__controller") call this
// replaces.
// Guards against a second overlay stacking on top of the first - a real
// risk now that maybeAutoOpenSettingsDialog() below can also call this
// while the user already has it open by hand.
let settingsDialogOpen = false;
function openSettingsDialog() {
  if (settingsDialogOpen) return;
  settingsDialogOpen = true;
  const overlay = el("div", { class: "dialog-overlay" });
  const dialog = el("div", { class: "dialog" });
  const close = () => { settingsDialogOpen = false; settingsBoxEl.classList.add("hidden"); overlay.remove(); };
  dialog.appendChild(el("div", { class: "dialog-header" }, [
    el("h3", { text: t("views.connectionSettings") }),
    iconButton("close", t("common.close"), close),
  ]));
  settingsBoxEl.classList.remove("hidden");
  dialog.appendChild(settingsBoxEl);
  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  dialogRootEl.appendChild(overlay);
}
connToggleEl.addEventListener("click", openSettingsDialog);

// Pops the settings dialog open on the exact event of losing the last
// open connection - NOT on "nothing connected" as a plain state (Gilles,
// 2026-11-05, after a first pass fired on every single page load: it must
// only fire on a real >0-to-0 transition, something genuinely connected
// a moment ago and just stopped being true, never on "hasn't connected
// yet" at boot or mid-retry). `everConnected` only ever flips true once a
// backend actually reaches "connected" - until then this is a no-op by
// construction, reload or not, however many backoff attempts are still
// in flight. Re-armed each time something reconnects, so a dialog the
// user dismissed by hand doesn't keep popping back open on every
// following retry tick while still down.
let everConnected = false;
function maybeAutoOpenSettingsDialog() {
  const nowConnected = [...backends.values()].some((e) => e.client.connection.status === "connected");
  if (nowConnected) { everConnected = true; return; }
  if (!everConnected) return;
  everConnected = false;
  if (settingsDialogOpen) return; // already open by hand, nothing more to do
  // activeView stays null until the very first session dump ever sets it
  // (see the session() subscription below) - force it to Home first so
  // the NEXT renderContentNow() (e.g. the user hitting Connect from right
  // here) doesn't fall into the "nothing to show" fallback and yank
  // settingsBoxEl back out of this dialog (caught live).
  if (activeView === null) selectView(null, "__home");
  openSettingsDialog();
}
loginToggleEl.addEventListener("click", () => { const fc = focusedClient(); if (fc) renderLogin(fc); });
// Same toggle idiom as every other named Panels.make() panel's own
// quicknav button (views.js's renderQuickNav()) - togglePanel() itself
// does the show/hide and returns the new visible state.
moduleLogsToggleEl.addEventListener("click", () => {
  moduleLogsToggleEl.classList.toggle("active", Panels.togglePanel("logs"));
});

// ---- top-right collision collapse — Gilles, 2026-10-16: "sur smartphone
// en mode portrait les deux menus du haut arrivent a se superposer ...
// j'aimerais que dans ces cas de collision le menu general soit transforme
// en un seul bouton '...' et quand j'appuis sur ce bouton ca deplie le menu
// original". #modbar (left) can legitimately span nearly the full viewport
// width on a narrow screen with several modules loaded (panels.css's own
// max-width:calc(100vw-24px)+overflow-x:auto on it - a capped box, not a
// shrink-to-fit one), reaching this right-anchored group's own left edge.
function setTopRightOpen(open) {
  topRightEl.classList.toggle("open", open);
}
// Forces the normal (uncollapsed) layout, measures both boxes, then
// decides - rather than trying to measure #top-right-items while it's
// potentially already `display:none` (collapsed), which would read back a
// zero-width rect and never let a freed-up-space case (e.g. rotating back
// to landscape, or switching to a module with fewer buttons) un-collapse
// again. The two synchronous style writes around one layout read never
// paint an intermediate frame (same technique panels.js's own
// clampBottomIntoView() doc comment already relies on - nothing else runs
// between them in this task).
function updateTopRightCollapse() {
  topRightEl.classList.remove("collapsed");
  const overlap = modbarEl.getBoundingClientRect().right + 8 > topRightItemsEl.getBoundingClientRect().left;
  topRightEl.classList.toggle("collapsed", overlap);
  if (!overlap) setTopRightOpen(false);
}
topRightMoreEl.addEventListener("click", () => setTopRightOpen(!topRightEl.classList.contains("open")));
document.addEventListener("click", (ev) => {
  if (topRightEl.classList.contains("open") && !topRightEl.contains(ev.target)) setTopRightOpen(false);
});
// rAF-throttled: "resize" can fire many times per second while a window is
// actively being dragged, and each check forces a synchronous layout
// (getBoundingClientRect() above) - coalescing to one check per frame
// avoids doing that needlessly often. orientationchange covers a phone
// rotation some browsers don't also fire a plain "resize" for.
let topRightCollapseQueued = false;
function queueTopRightCollapseUpdate() {
  if (topRightCollapseQueued) return;
  topRightCollapseQueued = true;
  requestAnimationFrame(() => { topRightCollapseQueued = false; updateTopRightCollapse(); });
}
window.addEventListener("resize", queueTopRightCollapseUpdate);
window.addEventListener("orientationchange", queueTopRightCollapseUpdate);

setDialogRoot(document.getElementById("dialog-root"));

let activeView = null; // module name, or "__home", or null
let contentDispose = null; // disposes whatever subscriptions the current content view opened
// A bespoke template's own optional PANEL_LAYOUT export (templates/
// guider.js, etc. - Gilles, 2026-10-24: per-template reorganize rules,
// since one generic layout doesn't fit every module) - read once per
// renderContentNow() below, used by the reorganize button's own click
// handler further down since it has no other way to reach "whichever
// template is on screen right now".
let activeReorganizeLayout = null;
// Declared up here, not just above renderModbarNow() itself: a backend's
// client.onStatus() (addBackend(), below) fires its callback synchronously
// on registration (like subscribe()), which calls renderModbarNow()
// immediately for the initial "disconnected" status — a `let` declared
// any later would still be in its temporal dead zone at that point,
// throwing "Cannot access before initialization" and aborting the whole
// script (caught live, 2026-09-27, back when there was only ever one
// client: this silently broke the entire app — empty modbar, connect
// doing nothing — since every subsequent status change re-hit the same
// dead binding, swallowed by connection.js's own try/catch around each
// status listener). addBackend() itself is only ever called at the very
// end of this script now, well after every `let` below has run, but kept
// up here regardless since nothing forces that ordering syntactically.
let modbarDispose = null;

// ---- derive defaults per structure.en.md's "Finding the server" table ---

function loadHistory() {
  try { return JSON.parse(localStorage.getItem("ostcore-ui3.history") || "[]"); } catch (e) { return []; }
}
function saveHistory(entry) {
  const hist = loadHistory().filter((h) => h.host !== entry.host);
  hist.unshift(entry);
  try { localStorage.setItem("ostcore-ui3.history", JSON.stringify(hist.slice(0, 10))); } catch (e) { /* ignore */ }
}
// Gilles, 2026-10-06: "ajoute un bouton sur chaque ligne de la liste des
// url connues pour supprimer la ligne si besoin" - renderRecentServers()'s
// own list, below.
function removeHistory(host) {
  const hist = loadHistory().filter((h) => h.host !== host);
  try { localStorage.setItem("ostcore-ui3.history", JSON.stringify(hist)); } catch (e) { /* ignore */ }
}

// Which backends should auto-reconnect on load (issue #256, Gilles,
// 2026-11-02: "je perds mon second backend [...] ce n'est pas
// remanent") - deliberately separate from the history above, which is
// just "hosts seen before" (including ones only ever found by Discover,
// never actually connected to) and caps at 10 entries; this is the
// exact, small set of backends the pool should come back with. Updated
// by addBackend()/removeBackend() themselves, read once at boot.
function loadActivePool() {
  try { return JSON.parse(localStorage.getItem("ostcore-ui3.activepool") || "[]"); } catch (e) { return []; }
}
function saveActivePool(pool) {
  try { localStorage.setItem("ostcore-ui3.activepool", JSON.stringify(pool)); } catch (e) { /* ignore */ }
}
function rememberActiveBackend(host, ssl) {
  const pool = loadActivePool().filter((e) => backendIdFor(e.host, e.ssl) !== backendIdFor(host, ssl));
  pool.push({ host, ssl });
  saveActivePool(pool);
}
function forgetActiveBackend(host, ssl) {
  saveActivePool(loadActivePool().filter((e) => backendIdFor(e.host, e.ssl) !== backendIdFor(host, ssl)));
}

// Lives inside #controller-settings-box (index.html), the settings
// dialog's own content (openSettingsDialog() below) - reachable
// regardless of connection status, same as the host/SSL fields right
// below it. Rebuilt (not just toggled) on every call - the list of
// entries, not just their labels, can change (saveHistory()/
// removeHistory()). Quick-fill chips (Gilles, 2026-11-05) instead of a
// standalone vertical list - these exist to feed the host/SSL form right
// below them, so they're grouped with it now instead of reading as their
// own destination.
function renderRecentServers() {
  recentServersListEl.innerHTML = "";
  const history = loadHistory();
  for (const h of history) {
    const content = h.ssl ? [icon("lock", { small: true }), el("span", { text: h.host })] : h.host;
    const btn = el("button", { class: "btn btn-sm" }, content);
    btn.addEventListener("click", () => { serverHostInput.value = h.host; setSsl(!!h.ssl); document.getElementById("connect-btn").click(); });
    const group = el("span", { class: "settings-chip-group" }, [btn, iconButton("close", t("chrome.removeServer"), () => { removeHistory(h.host); renderRecentServers(); }, { danger: true })]);
    recentServersListEl.appendChild(group);
  }
  if (!history.length) recentServersListEl.appendChild(el("span", { class: "muted small", text: t("chrome.noHistoryYet") }));
}

// The active view survives a reload (Gilles, 2026-09-27: "apres un f5 je ne
// reviens pas sur le module sur lequel j'etais ... il faudrait que ce soit
// remanent") — persisted on every real selectView() call, restored once the
// post-reconnect dump lands (see the session subscription below), but only
// if it still resolves to something real: a module name that's no longer
// loaded falls back to Home, same as never having a saved view at all.
function loadLastView() {
  try { return localStorage.getItem("ostcore-ui3.lastview") || null; } catch (e) { return null; }
}
function saveLastView(key) {
  try {
    if (key) localStorage.setItem("ostcore-ui3.lastview", key);
    else localStorage.removeItem("ostcore-ui3.lastview");
  } catch (e) { /* ignore */ }
}

const hist = loadHistory();
if (hist[0]) {
  serverHostInput.value = hist[0].host;
  setSsl(!!hist[0].ssl);
} else if (!zeroconf.isAvailable()) {
  // Web: auto-init from the browser's own URL (Gilles, 2026-10-06: "l'URL
  // doit etre initialise automatiquement sur la version web, avec l'URL
  // du navigateur"). The Android app has no page URL to derive anything
  // from at all, so it gets its own fixed default below instead.
  serverHostInput.value = window.location.hostname || "127.0.0.1";
  setSsl(window.location.protocol === "https:");
} else {
  // Android app, first launch (no history yet): a demo server over SSL,
  // so there's something reachable to connect to out of the box - the
  // user can still type a real host or use discover from there.
  serverHostInput.value = "demo.ostserver.fr";
  setSsl(true);
}

// ---- theme -----------------------------------------------------------
// Manual cycle through one light and five dark variants, persisted —
// client-pattern.en.md's dark-mode recommendation is honored by *always*
// having a fully dark default and a complete light alternative
// (css/theme.css), never by forcing one on the user; see also base rule
// carried over from the frontend CLAUDE.md ("CSS variables only, never
// hardcoded colors"). "red" (Gilles, 2026-10-05: "identique au sombre,
// mais avec nuances rouges plutot que vertes") started as a real
// night-vision screen for an observing session — same dark structure as
// "dark", just the accent shifted into another hue family. orange/
// yellow/blue extend the same cycle with more accent choices, same
// mechanism, see css/theme.css's own [data-theme="..."] blocks. unicorn/
// psychedelic are light variants with a rainbow gradient on top of the
// flat accent, the former limited to the primary button and toggle, the
// latter spread across more flourish spots - see theme.css's own header
// comments on each block.
const THEMES = ["light", "dark", "red", "orange", "yellow", "blue", "unicorn", "psychedelic"];
const THEME_ICON = {
  light: "wb_sunny", dark: "brightness_2", red: "nightlight",
  orange: "local_fire_department", yellow: "bolt", blue: "ac_unit",
  unicorn: "auto_awesome", psychedelic: "palette",
};
const THEME_LABEL = {
  light: "light", dark: "dark", red: "red (night-vision)",
  orange: "orange", yellow: "yellow", blue: "blue",
  unicorn: "unicorn", psychedelic: "psychedelic",
};

function applyTheme(t) {
  document.documentElement.setAttribute("data-theme", t);
  themeToggle.innerHTML = "";
  themeToggle.appendChild(icon(THEME_ICON[t] || THEME_ICON.dark));
  const next = THEMES[(THEMES.indexOf(t) + 1) % THEMES.length];
  themeToggle.title = `Switch to ${THEME_LABEL[next] || next} theme`;
}
const themeStored = localStorage.getItem("ostcore-ui3.theme") || "dark";
applyTheme(THEMES.includes(themeStored) ? themeStored : "dark");
themeToggle.addEventListener("click", () => {
  const cur = document.documentElement.getAttribute("data-theme");
  const next = THEMES[(THEMES.indexOf(cur) + 1) % THEMES.length];
  applyTheme(next);
  localStorage.setItem("ostcore-ui3.theme", next);
});

// ---- UI zoom -----------------------------------------------------------
// Font size (and, via a real browser-level `zoom` rather than a transform,
// everything else along with it — panel sizes included) is adjustable from
// a slider, persisted like the theme, tucked behind a single toggle chip
// (Gilles, 2026-09-28: "ajuster la taille de police de tous les composants
// ... la taille des fenetres doit s'ajuster en consequence"; 2026-09-29:
// "remplace les boutons +/- par un slider qui s'affiche quand on clic sur
// un bouton unique" — same collapsible pattern as #conn-widget above).
// `zoom` on <body> covers dialogs (#dialog-root, a sibling of #app) too,
// not just #app.
const ZOOM_MIN = 0.7, ZOOM_MAX = 1.6;
function applyZoom(z) {
  z = Math.round(Math.max(ZOOM_MIN, Math.min(ZOOM_MAX, z)) * 100) / 100;
  document.body.style.zoom = z;
  // One exception, the control that changes the zoom itself shouldn't grow/
  // shrink along with it (Gilles, 2026-09-29: "le slider ne devrait pas
  // changer de taille, ce serait la seule exception") — panels.css's
  // #zoom-widget counters this exact value via calc(1 / var(--ui-zoom)),
  // which only works if it's actually published as a real CSS number.
  document.documentElement.style.setProperty("--ui-zoom", z);
  return z;
}
const zoomWidgetEl = document.getElementById("zoom-widget");
const zoomToggleEl = document.getElementById("zoom-toggle");
const zoomPanelEl = document.getElementById("zoom-panel");
const zoomSliderEl = document.getElementById("zoom-slider");
// Re-parented straight onto <body> - position:fixed only escapes to the
// real viewport as long as no ancestor has a filter/backdrop-filter (a
// CSS rule, not a bug of this page). #top-right-items gets exactly that
// once it collapses into the "..." dropdown on a narrow phone screen
// (panels.css's own #top-right.collapsed.open rule, vertical layout on
// purpose), which silently traps this panel inside that small box
// instead of the real viewport - Gilles, 2026-10-30: worked fine on a
// tablet, broke once the top bar stacked vertically on a phone. Same fix
// imagelayer.js's own fullscreen viewer already uses for the same reason.
document.body.appendChild(zoomPanelEl);

let zoomLevel = applyZoom(parseFloat(localStorage.getItem("ostcore-ui3.zoom")) || 1);
zoomSliderEl.value = zoomLevel;

function setZoomPanelOpen(open) {
  if (open) {
    // #zoom-panel is position:fixed (see panels.css) — no longer flowing
    // relative to the toggle button, so its position is computed here,
    // once per open, from the button's own real (already-zoomed) screen
    // rect, in real viewport px. Recomputed every time rather than cached:
    // cheap, and correct even if the window was resized meanwhile.
    const r = zoomToggleEl.getBoundingClientRect();
    zoomPanelEl.style.top = r.bottom + 6 + "px";
    zoomPanelEl.style.left = r.left + r.width / 2 + "px";
    zoomPanelEl.style.transform = "translateX(-50%)";
  }
  zoomPanelEl.classList.toggle("hidden", !open);
  zoomToggleEl.classList.toggle("active", open);
  if (open) zoomSliderEl.focus();
}
zoomToggleEl.addEventListener("click", () => setZoomPanelOpen(zoomPanelEl.classList.contains("hidden")));
document.addEventListener("click", (ev) => {
  // zoomPanelEl no longer lives inside zoomWidgetEl (see the reparenting
  // comment above), so it needs its own explicit check here too, or a
  // click on the slider itself would now count as "outside" and instantly
  // close the panel it's trying to interact with.
  if (!zoomPanelEl.classList.contains("hidden") && !zoomWidgetEl.contains(ev.target) && !zoomPanelEl.contains(ev.target)) setZoomPanelOpen(false);
});
zoomSliderEl.addEventListener("input", () => {
  zoomLevel = applyZoom(parseFloat(zoomSliderEl.value));
  try { localStorage.setItem("ostcore-ui3.zoom", zoomLevel); } catch (e) { /* ignore */ }
});

// ---- backend-switch flyout (issue #256) --------------------------------
// Same construction as #zoom-panel right above: reparented onto <body>
// once at boot, positioned from the clicked button's own
// getBoundingClientRect(), closed on an outside click - see that block's
// own comment for why (escaping #modbar's own backdrop-filter containing
// block). The button itself lives in #modbar (views.js's renderModbar()),
// rebuilt on every renderModbarNow() call - only this flyout and its
// wiring are set up once here.
const backendSwitchPanelEl = document.getElementById("backend-switch-panel");
const backendSwitchListEl = document.getElementById("backend-switch-list");
document.body.appendChild(backendSwitchPanelEl);

function setBackendSwitchOpen(open, anchorEl) {
  if (open && anchorEl) {
    renderBackendSwitchList();
    const r = anchorEl.getBoundingClientRect();
    backendSwitchPanelEl.style.top = r.bottom + 6 + "px";
    backendSwitchPanelEl.style.left = r.left + "px";
  }
  backendSwitchPanelEl.classList.toggle("hidden", !open);
}
// Passed to views.js's renderModbar() as onToggleSwitch - the button
// itself is rebuilt on every render, so there is no stable element to
// wire a single persistent click listener to; this is called fresh with
// whichever button instance was actually clicked.
function onToggleBackendSwitch(anchorEl) {
  setBackendSwitchOpen(backendSwitchPanelEl.classList.contains("hidden"), anchorEl);
}
document.addEventListener("click", (ev) => {
  // #backend-switch-toggle (views.js's renderModbar()) is rebuilt on
  // every render, not a static wrapper like #zoom-widget - matched by id
  // here instead, same exclusion purpose as that block's own
  // zoomWidgetEl.contains() check (a click that just opened the panel
  // must not also close it right back on the same bubble).
  if (!backendSwitchPanelEl.classList.contains("hidden") && !backendSwitchPanelEl.contains(ev.target) && !ev.target.closest("#backend-switch-toggle")) {
    setBackendSwitchOpen(false);
  }
});

function renderBackendSwitchList() {
  backendSwitchListEl.innerHTML = "";
  // Connected only (Gilles, 2026-11-05) - same reasoning as the toggle
  // button's own visibility (views.js's renderModbar()): a backend stuck
  // retrying isn't a real switch target, listing it just invites a dead
  // click (switchToBackend() already no-ops on one with zero modules).
  for (const entry of backends.values()) {
    if (entry.client.connection.status !== "connected") continue;
    const btn = el("button", { class: "btn" + (entry.id === activeBackendId ? " active" : "") }, [
      colorSwatch(entry.client.color),
      el("span", { text: entry.host }),
    ]);
    btn.addEventListener("click", () => { switchToBackend(entry.id); setBackendSwitchOpen(false); });
    backendSwitchListEl.appendChild(el("li", null, [btn]));
  }
}

// Opens whichever module was last open on the clicked backend
// (entry.lastModule, set by selectView() above) if it's still loaded,
// else its first module - a backend with zero modules loaded is a
// silent no-op (edge case, not expected in practice - every backend
// carries at least GlobalDatastore).
function switchToBackend(id) {
  const entry = backends.get(id);
  if (!entry) return;
  const names = entry.client.get(entry.client.topics.modules()) || [];
  if (!names.length) return;
  selectView(id, entry.lastModule && names.includes(entry.lastModule) ? entry.lastModule : names[0]);
}

// ---- parameters modal --------------------------------------------------
// The profile-centric "Parameters" box (render.js's buildParamsPanel) is
// not one of the module's floating panels — it opens on demand as a
// focused modal instead, per Gilles, 2026-09-26: "cette boite ... ne doit
// pas etre affichee par defaut ... quand on affiche la boite, elle doit
// venir au dessus du reste, elle prend le focus ... et prendre autant de
// place que necessaire". .dialog-overlay (components.css) already sits
// above every floating panel/chip (z-index:50 vs. their 20-30) and closes
// on a backdrop click, same as the grid create/edit dialogs render.js
// already uses — reused here rather than inventing a second modal pattern.

function isModuleView() {
  // "__controller" can never be saved as lastview again (its only
  // selectView() call site is gone, replaced by openSettingsDialog()) -
  // kept here only so a value saved before this change doesn't get
  // treated as a real module name for the one render before the modules()
  // bounce-to-home below self-heals it.
  return activeView && activeView !== "__home" && activeView !== "__controller";
}

// Swaps the single quicknav button between "hide all" and "reorganize"
// Swaps the hide/show quicknav button's icon between "hide all" and
// "show all" (Gilles, 2026-10-24) depending on whether every panel of the
// active scope is currently hidden - recomputed on every panel visibility
// change (the "panelvisibility" listener above) and every view switch
// (renderContentNow() below), not just right after this button's own
// click. Reorganize is a separate, always-the-same-icon action button -
// see its own click handler below.
function updateHideAllToggle() {
  const allHidden = Panels.allPanelsHidden();
  hideAllToggleEl.querySelector(".material-icons").textContent = allHidden ? "visibility" : "visibility_off";
  hideAllToggleEl.title = t(allHidden ? "chrome.showAllPanels" : "chrome.hideAllPanels");
}

function updateParamsToggle() {
  const fc = focusedClient();
  const mod = isModuleView() && fc && fc.get(fc.topics.module(activeView));
  // Gilles, 2026-10-03: the Parameters box's own new "Info" tab (mod.infos
  // - render.js's buildParamsPanel()) means there's now something to show
  // even for a module with zero hasprofile properties (infos always has
  // at least a label) - the gear button needs to unlock for that case too,
  // or that tab would be unreachable on exactly the modules most likely
  // to have nothing else in the box.
  const hasParams = !!(mod && (Object.values(mod.properties).some((p) => p.hasprofile === true) || (mod.infos && Object.keys(mod.infos).length > 0)));
  paramsToggleEl.disabled = !hasParams;
  paramsToggleEl.title = hasParams ? "Parameters" : "Parameters (this module has none)";
  // Small red dot when the active profile has unsaved changes (module.f.changed
  // on the wire) — Gilles, 2026-09-26, so it's visible without opening the
  // modal. Recomputed on every topics.module(name) emission, which already
  // fires on profile.changed flips (see render.js's module doc comment).
  paramsToggleEl.classList.toggle("has-changes", !!(mod && mod.profile && mod.profile.changed));
}

function openParamsDialog() {
  const moduleName = activeView;
  const client = focusedClient();
  const mod = isModuleView() && client && client.get(client.topics.module(moduleName));
  if (!mod) return;

  let disposers = [];
  const track = (node) => { disposers.push(node._dispose); return node; };

  const overlay = el("div", { class: "dialog-overlay" });
  const dialog = el("div", { class: "dialog params-dialog" });
  const close = () => { while (disposers.length) disposers.pop()(); overlay.remove(); };
  dialog.appendChild(el("div", { class: "dialog-header" }, [
    el("h3", { text: t("chrome.parametersPrefix") + (mod.infos.modulelabel || mod.infos.label || moduleName) }),
    iconButton("close", t("common.close"), close),
  ]));
  const body = el("div");
  dialog.appendChild(body);
  buildParamsPanel(client, moduleName, mod, track, body, renderContentNow);

  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  dialogRootEl.appendChild(overlay);
}

paramsToggleEl.addEventListener("click", () => { if (!paramsToggleEl.disabled) openParamsDialog(); });
hideAllToggleEl.addEventListener("click", () => {
  if (Panels.allPanelsHidden()) Panels.showAllPanels();
  else Panels.hideAllPanels();
  updateHideAllToggle();
});
reorganizeToggleEl.addEventListener("click", () => {
  Panels.reorganizePanels(activeReorganizeLayout);
  updateHideAllToggle();
});

// ---- connection controls --------------------------------------------------

// Adds to the pool (issue #256) rather than replacing a single
// connection - addBackend() itself is a no-op if this exact host+ssl
// pair is already in the pool. Disconnecting a specific backend is now
// a per-row action in the "active backends" list (renderActiveBackends(),
// below) instead of one global button.
document.getElementById("connect-btn").addEventListener("click", () => {
  const host = cleanHost(serverHostInput.value);
  serverHostInput.value = host;
  addBackend(host, sslOn());
});
// "Self-service recovery" button (see index.html's own comment on why) - a
// stale localStorage value can break rendering in ways a hard reload
// (Ctrl+Shift+R, which only bypasses the HTTP cache, never touches
// localStorage) can't fix. Clears every storage mechanism this app could
// plausibly have written to, then reloads - best-effort on Cache Storage
// (no service worker registered today, but harmless/forward-compatible if
// one ever is).
clearCacheBtnEl.addEventListener("click", async () => {
  if (!confirm(t("chrome.clearCacheConfirm"))) return;
  try { localStorage.clear(); } catch (e) { /* ignore */ }
  try { sessionStorage.clear(); } catch (e) { /* ignore */ }
  try { if (window.caches) { for (const key of await caches.keys()) await caches.delete(key); } } catch (e) { /* ignore */ }
  location.reload();
});

// ---- OST server discovery (Android app only, js/zeroconf.js) ----------
if (zeroconf.isAvailable()) {
  discoverRowEl.classList.remove("hidden");
  discoverBtnEl.addEventListener("click", async () => {
    discoverBtnEl.disabled = true;
    discoverResultsEl.innerHTML = "";
    discoverResultsEl.appendChild(el("div", { class: "muted small", text: t("chrome.discovering") }));
    const servers = await zeroconf.discover();
    discoverBtnEl.disabled = false;
    discoverResultsEl.innerHTML = "";
    if (!servers.length) {
      discoverResultsEl.appendChild(el("div", { class: "muted small", text: t("chrome.discoverNone") }));
      return;
    }
    // Remember every server this scan found, not just the one the user
    // ends up picking - so "recent servers" already lists them next time,
    // even for the ones never actually connected to. Same "no SSL" rule as
    // picking one below (local-network-only discovery, zeroconf.js's own
    // header comment).
    for (const s of servers) saveHistory({ host: s.host, ssl: false });
    renderRecentServers();
    for (const s of servers) {
      const btn = el("button", { class: "btn btn-sm spacer", text: s.name });
      btn.addEventListener("click", () => {
        serverHostInput.value = s.host;
        // Discovery only ever makes sense unencrypted on a local network
        // (zeroconf.js's own header comment: "cette fonction discover n'a
        // d'usage que si on est en reseau local, donc sans SSL") - always off.
        setSsl(false);
        discoverResultsEl.innerHTML = "";
        // Same as picking a history entry below (serverHostInput.value = ...
        // document.getElementById("connect-btn").click()) - selecting a
        // discovered server used to only fill the host field, the panel
        // then looked like nothing happened until Connect was pressed by
        // hand (Gilles, 2026-10-10: had to reopen the settings panel to
        // find the click still needed).
        document.getElementById("connect-btn").click();
      });
      discoverResultsEl.appendChild(btn);
    }
  });
}
for (const btn of langButtonsEl.querySelectorAll(".lang-flag-btn")) {
  btn.addEventListener("click", () => {
    const lang = btn.dataset.lang;
    setLanguage(lang);
    localStorage.setItem("ostcore-ui3.lang", lang);
    applyStaticLabels();
    // Everything server-sourced (property/element labels) follows this same
    // language once the server's own reply comes back, re-triggering each
    // module's own client.subscribe() callback and rebuilding its panels —
    // that rebuild is also what picks up this file's own local i18n.t()
    // calls for free. Views NOT driven by a module subscription (system
    // views, login, the settings dialog) don't get that free ride, so
    // force them explicitly here too. Every connected backend in the
    // pool, not just the focused one - the language is a per-connection
    // server setting
    // (DU's own payload), not something to leave out of sync in the
    // background.
    for (const entry of backends.values()) if (entry.client.connection.status === "connected") entry.client.setLanguage(lang);
    renderModbarNow();
    renderContentNow();
  });
}

// Per-backend connection status handling (classList on connToggleEl, the
// bounce away from a module view that just dropped) now lives in
// addBackend() below, one onStatus() per pool entry - see its own doc
// comment for why a single global listener no longer fits.
applyStaticLabels();

// Credits - also the front/backend build info now (gitdata.json/
// controllerdata.git), credits.js's own openCreditsDialog() - shows one
// specific backend's build info, never several at once.
creditsBtnEl.addEventListener("click", () => {
  const e = focusedEntry() || firstPoolEntry();
  if (e) openCreditsDialog(e.client);
});

// ---- rendering -------------------------------------------------------

function renderModbarNow() {
  if (modbarDispose) { modbarDispose(); modbarDispose = null; }
  modbarEl.innerHTML = "";
  const modbar = renderModbar([...backends.values()], focusedClient(), activeView, selectView, onToggleBackendSwitch);
  modbarEl.appendChild(modbar.node);
  modbarDispose = modbar.dispose;
  // #modbar's own width can change with the module list/active selection
  // (see updateTopRightCollapse()'s own doc comment) - queued, not called
  // directly, so it measures AFTER this new content has actually laid out.
  queueTopRightCollapseUpdate();
}

// Two mutually-exclusive content modes: a module renders as a set of
// floating panels directly on #panel-layer (see render.js/panels.js — no
// single node comes back for those); Home (and the bare connection box
// before any backend's first session dump) are conventional "docked"
// full-width views appended to #docked-view. Only one of the two
// containers is shown at a time.
function renderContentNow() {
  if (contentDispose) { contentDispose(); contentDispose = null; }
  Panels.clear();
  dockedViewEl.innerHTML = "";

  const isModule = isModuleView();

  // A bespoke template (templates/index.js) wins over the generic,
  // level1-grouped renderer when infos.template names one we have — see
  // templates/index.js's header for the fallback-safety note.
  // getDisableTemplates(backendId, activeView) (the Parameters box's own
  // per-(backend, module) dev-mode checkbox, render.js) forces the generic
  // one for THIS module on THIS backend regardless, Gilles: "je suis
  // certain de pouvoir toucher toutes les proprietes lorsque le template
  // n'est pas encore bien determine" - scoped by backend too since
  // 2026-11-05 ("etancheite totale"), two backends can each load a module
  // of the same name.
  // The FOCUSED backend's client, or null outside a module view (Home
  // resolves its own client separately below) - a module view only ever
  // shows one backend's own modules (issue #256's "affichage d'un module
  // inchangé" direction), never a mix.
  const fc = isModule ? focusedClient() : null;
  const mod = isModule && fc && fc.get(fc.topics.module(activeView));
  const bespoke = isModule && fc && !getDisableTemplates(fc.backendId, activeView) && mod && templates[mod.infos.template];
  // A bespoke template can opt out of the floating #panel-layer entirely
  // (its own `DOCKED` export - indipanel.js is the one case so far, see
  // its own header) in favor of #docked-view instead, same container
  // Home already uses - needed here, ahead of the dockedViewEl toggle
  // just below, which decides between the two containers.
  const docked = !!(bespoke && bespoke.DOCKED);
  // A bespoke template can also opt out of #quicknav entirely (its own
  // `NO_QUICKNAV` export - globaldatastore.js is the one case so far) when
  // it has no nav entries of its own AND no use for the Parameters/gear
  // button either (its own single always-"default" profile has its own
  // plain Save action built into the screen instead) - otherwise that
  // button would be the only thing left in an otherwise-empty bar.
  const noQuicknav = !!(bespoke && bespoke.NO_QUICKNAV);

  // #panel-layer stays visible regardless of isModule now - a DOCKED
  // template (indipanel) can still have its own Panels.make() panels
  // (e.g. its own per-module logs panel below), which need to show OVER
  // #docked-view rather than get hidden along with their whole ANCESTOR
  // container just because the current view happens to be docked.
  // #panel-layer itself is pointer-events:none (panels.css), so it
  // doesn't block anything over empty space, and Panels.clear() (above)
  // already wipes every panel on every call to this function regardless.
  dockedViewEl.classList.toggle("hidden", isModule && !docked);
  // #quicknav's own visibility follows the module view directly, not
  // whether it has nav entries to show — the actions zone (params) is
  // still relevant for a module with zero level1 groups, except when
  // the template itself says it has no use for either (noQuicknav
  // above). Settings is a plain modal now, not a view of its own, so
  // there's no other case left that needs the bar.
  quicknavEl.classList.toggle("hidden", !isModule || noQuicknav);
  // Hide/show-all and reorganize only mean anything against the floating
  // #panel-layer - a docked template has no panels for either to act on.
  hideAllToggleEl.classList.toggle("hidden", docked);
  reorganizeToggleEl.classList.toggle("hidden", docked);
  updateParamsToggle();
  updateModuleLogsBadge();

  if (isModule) {
    activeReorganizeLayout = (bespoke && bespoke.PANEL_LAYOUT) || null;
    // Checked before mount()/build() ever runs - a fresh panel's own
    // make() only sets its hardcoded default x/y/w, it doesn't persist
    // anything until the user actually drags/resizes/toggles it, so this
    // still reads as "nothing saved yet" afterwards too, but asking first
    // reads clearly as "this module's own first-ever open" rather than
    // relying on that incidental timing.
    const isFreshScope = !docked && !Panels.hasSavedLayout(fc.backendId + "::" + activeView);
    // renderContentNow passed through as a third arg - same role as
    // buildParamsPanel's own onTemplateToggle below, for a bespoke
    // template that embeds the disable-templates checkbox itself
    // (globaldatastore.js, which has no Parameters box to put it in).
    const result = bespoke ? bespoke.mount(fc, activeView, renderContentNow) : renderModuleView(fc, activeView);
    if (docked) dockedViewEl.appendChild(result.node);
    // A cleared cache or a module opened for the very first time starts
    // already organized instead of at each panel's own hardcoded default
    // position - same reorganizePanels() the button itself calls.
    if (isFreshScope) Panels.reorganizePanels(activeReorganizeLayout);
    // Keeps the gear button's "unsaved changes" dot live while this same
    // module stays active (updateParamsToggle() already ran once above,
    // this covers every subsequent profile.changed flip without switching
    // views) — client.subscribe() fires immediately too, harmless overlap.
    const unsubParamsWatch = fc.subscribe(fc.topics.module(activeView), updateParamsToggle);
    // Same idea for the logs badge - new entries for this module while it
    // stays open.
    const unsubLogsBadge = fc.subscribe(fc.topics.logs(), updateModuleLogsBadge);
    // Per-module logs panel (moduleLogsToggleEl above), built the same way
    // every bespoke template builds its own Values/Tilt/... panels -
    // Panels.make() under this module's own (backendId, moduleName) scope,
    // so its position and collapsed/visible state are remembered per
    // module like any other panel, instead of one shared slot for all of
    // them. Rebuilt on the exact same event those panels themselves rebuild
    // on (topics.module(), not just once at mount), so it survives a
    // profile reload the same way they do rather than silently vanishing -
    // skipped entirely for a screen with no quicknav at all (GlobalDatastore
    // has its own backend-wide Logs section instead).
    let unsubLogsBody = null;
    const unsubLogsPanel = noQuicknav ? null : fc.subscribe(fc.topics.module(activeView), (m) => {
      if (unsubLogsBody) { unsubLogsBody(); unsubLogsBody = null; }
      if (!m) return;
      Panels.setScope(fc.backendId + "::" + activeView);
      const logsBody = Panels.make({
        id: "logs", title: t("views.logs"), collapsed: true,
        x: Math.max(20, window.innerWidth - 460), y: Math.max(80, window.innerHeight - 340), w: 420,
      });
      unsubLogsBody = buildModuleLogsBody(logsBody, fc, activeView);
      // Same "active" sync renderQuickNav()'s own buttons do at render
      // time (isPanelVisible(id)) - this one's static HTML needs it done
      // by hand instead.
      moduleLogsToggleEl.classList.toggle("active", Panels.isPanelVisible("logs"));
    });
    contentDispose = () => {
      result.dispose(); unsubParamsWatch(); unsubLogsBadge();
      if (unsubLogsPanel) unsubLogsPanel();
      if (unsubLogsBody) unsubLogsBody();
    };
    updateHideAllToggle();
    return;
  }

  activeReorganizeLayout = null;
  let result;
  if (activeView === "__home") {
    result = renderHome([...backends.values()], selectView);
  } else {
    // Neither Home nor a module - realistically only the very first
    // render of all, before any backend's session dump has set a real
    // view yet (activeView still null), or a stale "__controller"
    // lastview from before settings became a modal (isModuleView()
    // guards that one out above) - same bare connection/settings box
    // either way, nothing else to show yet.
    settingsBoxEl.classList.remove("hidden");
    result = { node: settingsBoxEl, dispose: null };
  }
  dockedViewEl.appendChild(result.node);
  contentDispose = result.dispose || null;
  updateHideAllToggle();
}

// `backendId` is null for "__home" (never tied to one backend) and for
// any other non-module destination where the caller has nothing more
// specific to say.
function selectView(backendId, key) {
  activeBackendId = backendId;
  activeView = key;
  saveLastView(key);
  // Per-backend memory (Gilles, 2026-11-05: switching to another backend
  // and back landed on its first module again, not whatever was open
  // before switching away) - only real module names, not "__home"/
  // "__controller", so going to Home doesn't erase what was open on this
  // backend; switchToBackend() below reads this back.
  if (backendId && key && key !== "__home" && key !== "__controller") {
    const entry = backends.get(backendId);
    if (entry) entry.lastModule = key;
  }
  // Pulls the newly-focused backend's already-known session state
  // immediately, rather than waiting for its next session push (which
  // may not come for a while - a focus change is a local event, not a
  // server one). Hidden/cleared when leaving module focus entirely
  // (backendId null), so a previously-focused backend's grant state
  // never lingers once "which backend" becomes ambiguous (e.g. Home).
  applyFocusedConnStatus();
  applyFocusedGrantUI();
  renderModbarNow();
  renderContentNow();
}

// ---- the backend pool (issue #256) --------------------------------------
// Everything below used to be a handful of top-level subscriptions on the
// single global `client` ("the module bar needs the module list", "the
// login flow needs session/grant", "the active module just disappeared").
// Each of those is now per-backend instead - wired once in addBackend(),
// torn down in removeBackend() - but only ever ACTS on the chrome (modbar,
// grant pill, document title, redirect-to-Home) when it's talking about
// the currently FOCUSED backend; a backend running quietly in the
// background just updates its own entry in the active-backends list.
// Logs are the one exception, aggregated across the whole pool on
// purpose (Gilles, 2026-11-02) - a critical alert on a backend you're not
// currently looking at must not go unnoticed during an unattended
// multi-setup session, the entire point of this chantier.

function backendIdFor(host, ssl) { return (ssl ? "ssl" : "ws") + "://" + host; }
function focusedEntry() { return activeBackendId ? backends.get(activeBackendId) : null; }
function focusedClient() { const e = focusedEntry(); return e ? e.client : null; }
function firstPoolEntry() { return backends.values().next().value || null; }

// Re-applies the FOCUSED backend's current connection status to
// connToggleEl (classList + title) - same reasoning as
// applyFocusedGrantUI() right below: a focus change is a local event,
// not a status change, so nothing would otherwise refresh this until
// that backend's own status happens to flip again on its own (bug found
// live while testing issue #256's reconnection work, 2026-11-02 - the
// status pill kept showing whatever the previously-focused backend's
// last status was after switching focus, not the newly-focused one's
// actual current status). No backend focused (Home) falls back to
// "disconnected" styling - same default `applyStaticLabels()` already
// used before any backend was ever focused.
function applyFocusedConnStatus() {
  const fc = focusedClient();
  const s = fc ? fc.connection.status : "disconnected";
  connToggleEl.classList.remove("status-connected", "status-connecting", "status-disconnected");
  connToggleEl.classList.add("status-" + s);
  connToggleEl.title = t("status." + s);
}

// Re-applies the FOCUSED backend's already-known grant/login state to the
// shared chrome (loginToggleEl) - called on every focus change
// (selectView()) since switching focus is a local event the backend's own
// session topic won't re-push on its own, and whenever that backend's
// session actually changes while it stays focused (see addBackend()). The
// grant text itself now lives per-card in the settings dialog's own
// Active backends grid (buildBackendCard() below) instead of here - each
// backend has its own, showing just the focused one made no sense once
// there could be several.
function applyFocusedGrantUI() {
  const fc = focusedClient();
  const session = fc && fc.get(fc.topics.session());
  if (!session || session.grantClient === null) {
    loginToggleEl.classList.add("hidden");
    return;
  }
  // Gilles, 2026-10-03: "ajoute un bouton ... si grantserver != 0" - "0"
  // means the server grants full access to everyone (OST/src/
  // wshandler.cpp's own WShandler ctor: mServerGrant "0"/"1"/"2"), no
  // login ever does anything useful there. "1" (read-only by default) and
  // "2" (denied by default) both make a login meaningful - either way,
  // logging in can grant more than the server's own default.
  loginToggleEl.classList.toggle("hidden", session.grantServer === "0");
  // Gilles, 2026-10-03: "change la couleur interne du bouton de login en
  // fonction de grant-client (rouge -1 jaune 0 vert 1)" - same --error/
  // --busy/--ok palette the connection dot already uses (panels.css), not
  // new colours of their own.
  loginToggleEl.classList.remove("grant-denied", "grant-readonly", "grant-full");
  loginToggleEl.classList.add(session.grantClient === "-1" ? "grant-denied" : session.grantClient === "1" ? "grant-full" : "grant-readonly");
}

// Same pastille look as a module's own .mod-btn-dot (jaune=warning
// orange=error rouge=critical, rien sinon), but driven by the worst level
// among THIS module's own log entries only (entry.c === activeView) - a
// quick glance next to the button that opens them (moduleLogsToggleEl),
// not the pool-wide aggregate the old #top-right badge tracked (that
// signal had no equivalent home to move to and is simply gone now).
function updateModuleLogsBadge() {
  const fc = focusedClient();
  let worst = 0;
  if (isModuleView() && fc) {
    for (const e of fc.get(fc.topics.logs()) || []) if (e.c === activeView && (e.l | 0) > worst) worst = e.l | 0;
  }
  moduleLogsBadgeDotEl.classList.remove("level-warning", "level-error", "level-critical");
  moduleLogsBadgeDotEl.classList.toggle("hidden", worst < 2);
  if (worst === 2) moduleLogsBadgeDotEl.classList.add("level-warning");
  else if (worst === 3) moduleLogsBadgeDotEl.classList.add("level-error");
  else if (worst >= 4) moduleLogsBadgeDotEl.classList.add("level-critical");
}

// Per-backend color (issue #256, Gilles: "les titres des widgets ont
// l'arriere-plan selon la couleur choisie pour le backend
// correspondant"). A curated palette rather than a free color picker -
// 8 hand-picked colors that all read fine with the existing light card-
// title text, no per-color contrast logic needed. client.color is
// resolved once in addBackend() (persisted choice if any, else the next
// unused palette slot by insertion order) and only ever changed
// afterward through setBackendColor() below.
const BACKEND_COLOR_PALETTE = ["#3b82f6", "#8b5cf6", "#ec4899", "#f97316", "#10b981", "#06b6d4", "#f43f5e", "#64748b"];
function loadBackendColor(backendId) {
  try { return localStorage.getItem("ostcore-ui3:backendColor:" + backendId); } catch (e) { return null; }
}
function saveBackendColor(backendId, color) {
  try { localStorage.setItem("ostcore-ui3:backendColor:" + backendId, color); } catch (e) { /* ignore */ }
}
function setBackendColor(id, color) {
  const entry = backends.get(id);
  if (!entry) return;
  entry.client.color = color;
  saveBackendColor(id, color);
  renderActiveBackends();
  if (activeView === "__home") renderContentNow();
}
function colorSwatch(color) {
  return el("span", { class: "color-swatch", style: `background:${color}` });
}

// Which active-backend row currently has its color picker expanded
// (app.js-local UI state, one at a time - same pattern as every other
// single-open-at-a-time popover in this file).
let openPaletteFor = null;
function buildPaletteRow(id) {
  const row = el("div", { class: "color-palette-row" });
  for (const color of BACKEND_COLOR_PALETTE) {
    const dot = el("button", { class: "color-swatch-btn", style: `background:${color}`, title: color, type: "button" });
    dot.addEventListener("click", () => { setBackendColor(id, color); openPaletteFor = null; renderActiveBackends(); });
    row.appendChild(dot);
  }
  return row;
}

// Mirrors renderRecentServers() (the chip row above) but for the pool
// itself - one card per ACTIVE backend, same .home-card look as the Home
// dashboard's own cards (tintHeader() reused directly), not just a known
// host to reconnect to. Each backend's own grant/session state (Gilles,
// 2026-11-05: "le grant devrait etre associe au host") shows right on
// its own card now, instead of a single global line that could only
// ever reflect whichever backend happened to be focused.
function buildBackendCard(entry) {
  const status = entry.client.connection.status;
  const swatchBtn = el("button", { class: "color-swatch-btn", style: `background:${entry.client.color}`, title: t("chrome.backendColor"), type: "button" });
  swatchBtn.addEventListener("click", (ev) => { ev.stopPropagation(); openPaletteFor = openPaletteFor === entry.id ? null : entry.id; renderActiveBackends(); });
  const hostContent = entry.ssl ? [icon("lock", { small: true }), el("span", { text: entry.host })] : [el("span", { text: entry.host })];
  const header = el("div", { class: "home-card-header" }, [
    swatchBtn,
    el("span", { class: "home-card-title spacer" }, hostContent),
    iconButton("close", t("chrome.removeServer"), () => removeBackend(entry.id), { danger: true }),
  ]);
  tintHeader(header, entry.client.color);
  const body = el("div", { class: "home-card-body" });
  // Reuses the top-right status pill's own colour rule (panels.css's
  // .conn-toggle.status-*) rather than inventing a parallel one here.
  body.appendChild(el("span", { class: "settings-backend-status conn-toggle status-" + status, text: t("status." + status) }));
  const session = entry.client.get(entry.client.topics.session());
  if (session && session.grantClient !== null) {
    body.appendChild(el("div", { class: "grant-pill", text: `grant: client=${session.grantClient} server=${session.grantServer}` }));
  }
  const card = el("div", { class: "home-card" }, [header, body]);
  if (openPaletteFor === entry.id) card.appendChild(buildPaletteRow(entry.id));
  return card;
}
function renderActiveBackends() {
  activeBackendsListEl.innerHTML = "";
  for (const entry of backends.values()) activeBackendsListEl.appendChild(buildBackendCard(entry));
  if (!backends.size) activeBackendsListEl.appendChild(el("div", { class: "muted small", text: t("chrome.noActiveBackends") }));
}

// Adds `host`/`ssl` to the pool (a no-op if that exact pair is already in
// it) and connects it - the Connect button and the boot-time auto-connect
// below both just call this.
function addBackend(host, ssl) {
  host = cleanHost(host);
  const id = backendIdFor(host, ssl);
  if (!host || backends.has(id)) return;

  const urls = deriveUrlsFromHost(host, ssl);
  const client = createClient();
  // Bolted directly onto this one client's own handle rather than taught
  // to core/ (which stays agnostic of there ever being more than one
  // backend) - see Panels.setScope()'s own callers (render.js/
  // templates/*.js) and render.js/imagelayer.js/navigator.js for the
  // other consumers of backendId/mediaBaseUrl.
  client.backendId = id;
  client.host = host;
  client.ssl = ssl;
  client.mediaBaseUrl = normalizeMediaUrl(urls.mediaUrl);
  // backends.size read BEFORE this entry is added, so the very first
  // backend gets palette[0], the second palette[1], etc. - a host seen
  // before keeps whatever color was explicitly picked for it last time.
  client.color = loadBackendColor(id) || BACKEND_COLOR_PALETTE[backends.size % BACKEND_COLOR_PALETTE.length];

  const entry = { id, client, host, ssl, loginShown: false, lastModule: null, unsubscribers: [] };
  backends.set(id, entry);
  saveHistory({ host, ssl });
  rememberActiveBackend(host, ssl);

  let seenLogsCount = -1;
  entry.unsubscribers.push(
    client.onStatus((s) => {
      renderActiveBackends();
      renderModbarNow(); // Home/switch button visibility can flip on ANY backend's status, not just the focused one
      maybeAutoOpenSettingsDialog();
      if (id !== activeBackendId) return;
      applyFocusedConnStatus();
      // Nothing else to do here on a drop - connection.js now clears this
      // backend's whole datastore on every close (2026-11-05), so the
      // modules() subscription right below sees an empty list and its own
      // bounce-to-Home guard handles the rest.
    }),
    // A command issued during the reconnect backoff window (up to 30s)
    // used to be silently swallowed - connection.js's own send() now
    // notifies this instead of staying fire-and-forget.
    client.onSendFailed(() => {
      if (id === activeBackendId) showToast(t("status.actionNotSent"), 3);
    }),
    client.subscribe(client.topics.modules(), (names) => {
      if (id !== activeBackendId) return;
      renderModbarNow();
      // Gilles, 2026-10-10, after seeing a crashed module (issue #234)
      // leave render.js's own "Module not found" fallback panel on
      // screen until picked around by hand: "Auto vers Home, c'est plus
      // propre". Keeps this backend focused (id, not null) rather than
      // dropping it - issue #256, 2026-11-02: Home should still show the
      // active backend's own navbar, this one is still very much alive,
      // just missing the one module that just vanished.
      if (isModuleView() && !names.includes(activeView)) selectView(id, "__home");
    }),
    // Gilles, 2026-10-03: "la quand je navigue l'onglet chrome indique
    // 'OST-UI3' - est-ce qu'il est possible de mettre controllerdata.banner
    // issu du backend ?" - only the focused backend's banner, same
    // single-title chrome as before the pool existed.
    client.subscribe(client.topics.controllerData(), (cd) => {
      if (id === activeBackendId) document.title = (cd && cd.banner) || DEFAULT_TITLE;
    }),
    // Toast (js/toast.js) for any genuinely new error/critical-level entry
    // - Gilles, 2026-10-10. `logs` is the WHOLE buffer every time (up to
    // 1000 entries, see datastore.js), so only the tail past what was
    // already seen last call is actually new; prefixed with the
    // originating host since this fires regardless of focus. isDumpPending()
    // tells a real reconnect dump apart from a genuine incremental push
    // (bug fixed 2026-10-13, back when there was only one backend: a page
    // refresh replayed every toast in the whole history otherwise).
    client.subscribe(client.topics.logs(), (logs) => {
      const count = (logs || []).length;
      if (seenLogsCount >= 0 && !client.isDumpPending()) {
        for (const e of (logs || []).slice(seenLogsCount)) {
          if ((e.l | 0) >= 3) showToast(`[${host}] ${e.t}`, e.l | 0);
        }
      }
      seenLogsCount = count;
    }),
    client.subscribe(client.topics.session(), (session) => {
      // Keeps this backend's own card (grant line included) live for
      // every session change, not just the focused backend's - same
      // "any backend, not just the focused one" reasoning as onStatus()
      // above calling it unconditionally too.
      renderActiveBackends();
      // Pristine/just-reset datastore (before connect, or straight after
      // ds.reset() on a drop) - matches connection.js's own default,
      // nothing meaningful to react to yet. Without this early return,
      // this callback's OWN first synchronous fire (client.subscribe()
      // firing immediately, same as onStatus() above) would run with
      // activeView still null at boot and wrongly trigger the "restore
      // last view" branch below before the real post-connect dump ever
      // lands - same guard the single-client version of this code had.
      // Also resets loginShown, so a backend that drops and reconnects
      // while still denied pops the login dialog again instead of
      // staying silent forever after the first time. Still needs to
      // reset the focused backend's own login icon here too (Gilles,
      // 2026-11-05: everything tied to a dropped backend should
      // disappear) - every OTHER branch below updates it, this early
      // return was the one path left showing a stale grant/colour.
      if (session.grantClient === null) {
        entry.loginShown = false;
        if (id === activeBackendId) applyFocusedGrantUI();
        return;
      }
      if (session.grantClient === "-1" && !entry.loginShown) {
        if (id === activeBackendId) applyFocusedGrantUI();
        entry.loginShown = true;
        renderLogin(client);
      } else if (activeView === null) {
        // First dump of the very first backend added, nothing selected
        // yet: restore whatever was on screen before the last reload,
        // same lastview mechanism as before the pool existed - always
        // focusing this backend (never null) regardless of which view
        // comes back, module or not. Without this, a first-ever connect
        // or a cleared cache (no lastview to restore) left activeBackendId
        // null on Home, so the modbar had no focused backend's own module
        // list to show until the user picked one by hand from Home
        // (Gilles: "je suis oblige d'aller sur la home et cliquer sur une
        // des vignettes").
        const last = loadLastView();
        // A stale "__controller" (saved before settings became a modal)
        // falls through to the "__home" default below, same as any other
        // no-longer-valid value.
        const stillThere = last === "__home" || client.get(client.topics.modules()).includes(last);
        selectView(id, stillThere ? last : "__home");
      } else if (id === activeBackendId) {
        applyFocusedGrantUI();
      }
    }),
  );

  client.connect(urls.wsUrl, { language: getLanguage() });
  // Home resolves its client list fresh on every render (renderContentNow())
  // rather than caching anything about the pool, so a newly added backend
  // just needs that render to happen once more.
  refreshContentForPoolChange();
}

function removeBackend(id) {
  const entry = backends.get(id);
  if (!entry) return;
  entry.unsubscribers.forEach((u) => u());
  entry.client.disconnect();
  backends.delete(id);
  forgetActiveBackend(entry.host, entry.ssl);
  renderActiveBackends();
  if (activeBackendId === id && isModuleView()) {
    selectView(null, "__home"); // already re-renders modbar + content
    return;
  }
  renderModbarNow();
  refreshContentForPoolChange();
}

// Shared by addBackend()/removeBackend() - only Home needs to react to
// the pool itself changing (it resolves its client list fresh on every
// render, see renderContentNow()). The Connect button and each backend
// row's own remove icon used to live INSIDE a Panels-managed floating
// panel (the old Controller screen) - a synchronous render from here
// while that same click was still bubbling raced its "click raises this
// panel" listener and left an orphaned panel behind. Settings is a plain
// modal now (its own dialog-root, untouched by this function), so that
// race no longer applies and this can stay synchronous unconditionally.
function refreshContentForPoolChange() {
  if (activeView === "__home" || activeView === null) renderContentNow();
}

const DEFAULT_TITLE = document.title;

renderModbarNow();
renderContentNow();

// Auto-connect on load/reload — Gilles, 2026-09-25: "apres un f5 ou au
// premier chargement de la page on devrait tenter de se connecter",
// extended 2026-11-02 (issue #256) to the whole pool, not just one
// backend: "j'en ajoute un [...] je ré-ouvre [...] j'ai perdu mon
// second backend, ce n'est pas remanent". The active pool
// (rememberActiveBackend()/forgetActiveBackend(), updated by
// addBackend()/removeBackend() themselves) is what actually comes back;
// an empty one (first-ever visit, or a cleared cache) falls back to the
// single pre-filled host/ssl field, exactly like before this existed.
const activePool = loadActivePool();
if (activePool.length) {
  for (const entry of activePool) addBackend(entry.host, entry.ssl);
} else {
  addBackend(serverHostInput.value, sslOn());
}
// No separate boot-time check needed here (there used to be one) -
// maybeAutoOpenSettingsDialog() only ever acts once something has
// genuinely connected and then stopped being true, which by definition
// can't have happened yet at this exact point, pool empty or not.
