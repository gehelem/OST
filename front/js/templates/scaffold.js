// templates/scaffold.js — shared builder for a "prepared" module template:
// actions + a caller-given list of the module's own named panels
// (each via render.js's generic renderProperty()) + full image handling
// (background, quick stats, stats+histogram button — imagelayer.js) when
// the module has one + a catch-all for anything else + the quicknav list +
// the module subscribe/build/dispose lifecycle.
//
// Mirrors ostnoctua's own templates/scaffolds.js ("the default flat
// property list ... + the shared image background & stats panel") — Gilles,
// 2026-09-29: "Prepare les templates pour focus et sequencer, et ajoute
// leur ce bouton image". Each template file just declares which of its own
// properties get their own panel and where; guider.js stays its own fully
// bespoke file (real Chart.js graphs) since a scaffold has nothing to add
// there.
//
// Hasprofile-backed properties get no panel of their own UNLESS a template
// explicitly lists them in panelSpecs (only then reachable through the
// Parameters modal too, as any hasprofile property is — see
// templates/sequencer.js's own "sequence" entry, a real editable grid
// that's also hasprofile:true, for exactly that case). Anything hasprofile
// a template does NOT list stays modal-only, so a profile-backed setting
// never shows twice by default.

import { renderProperty, updateQuickNav, moduleLifecycle, renderActionsPanel } from "../render.js";
import { addImageBlock, addImageBlockFrom } from "../imagelayer.js";
import * as Panels from "../panels.js";
import { t } from "../i18n.js";

/**
 * `panelSpecs`: array of `{ id, title?, x, y, w, extra?, icon?, iconOnly?,
 * framed?, custom?, customProps?, collapsed? }` — `id` is both the panel id and the
 * property name passed to renderProperty(); `extra`, if given, is a list
 * of further property names appended into the SAME panel body (see
 * guider's own values+calibrationvalues pairing); `icon`/`iconOnly`, if
 * given, are passed straight through to the quicknav entry (views.js's own
 * renderQuickNav(), same fields renderActionsPanel()'s "actions" button
 * already uses — e.g. sequencer.js's own "sequence" entry, Gilles,
 * 2026-10-03: "bouton 'sequence' => icone seulement = 'list'"); `collapsed`
 * is passed straight through to Panels.make() as its own first-ever-render
 * default (panels.js's own doc comment on it - a browser with saved state
 * for this panel ignores it from then on); `framed:
 * false`, like navigator.js's own location/mountposition calls, drops
 * renderProperty()'s own redundant inner header for a panel with only one
 * property in it (Gilles, same thread: "fenetre 'progress' : pas besoin
 * du cadre car une seule propriete" — sequencer.js's own "progress" entry).
 * A spec whose `id` isn't actually one of the module's properties is
 * silently skipped (safe to list one "just in case" across similar
 * modules).
 *
 * `custom: (client, moduleName) => Node`, if given, replaces the default
 * `renderProperty(spec.id)` body entirely — for the rare panel that needs
 * real bespoke rendering (e.g. inspector.js's own 4-map grid, see
 * imagelayer.js's buildImageGridPanel()) without promoting the whole
 * template to a hand-written one like focus.js/guider.js. `spec.id` is
 * then just a logical panel id, not a real property name, so list every
 * real property the custom renderer actually covers in `customProps`
 * (excluded from the "Other" catch-all below, same as `extra`) — the
 * panel is shown as soon as any one of them exists, since there's no
 * single `spec.id` property to gate on. `spec.title` is required in this
 * case (no `mod.properties[spec.id].label` to fall back on).
 *
 * `foldIntoActions: true` on a spec drops its own standalone panel and
 * appends its content into the Actions panel's own optional/extra slot
 * instead (render.js's own renderActionsPanel() `extra.node`) — same move
 * as navigator's Selection/Time navigator panels and focus/guider's own
 * hand-written templates folding their "Final result"/"Session values"
 * panels in. `custom`/`customProps`/`extra` all still work the same way
 * for a folded spec; only `x`/`y`/`w`/`icon`/`iconOnly` (nothing to
 * position or give its own quicknav button to) and `title` (nothing to
 * head a nested frame with) stop applying. `framed` still does (default
 * false here rather than true — Actions is already its own bordered
 * panel, so a folded spec's own inner frame is a redundant one by
 * default, same reasoning as the generic "actions" buttons already in
 * that same panel; pass `framed: true` to keep it anyway). `spec.
 * includeElements`, if given, is passed straight through to
 * renderProperty() (render.js's own doc comment on it) - lets a folded
 * spec surface just one or two fields of a bigger property instead of
 * all of it (e.g. inspector.js's own "parms.exposure").
 *
 * `onClick: (client, moduleName, title) => void`, if given, replaces the
 * panel entirely: `spec.id` must still be a real property (gates
 * visibility the same way as the panel case), but nothing is built for
 * it beyond a plain quicknav button (views.js's own onClick entry, see
 * its doc comment) that fires this callback instead of toggling a panel
 * - for an action with no window of its own, e.g. inspector.js's own
 * file-select dialog button. `title` is the same resolved string the
 * button itself uses (`spec.title`, translated, or the property's own
 * label), handed back so the callback doesn't have to re-resolve it.
 *


 * `imagePos`: optional `{x,y,w}` override for where the image/image-stats
 * panels default to (they'd otherwise land wherever a panelSpec also put
 * something, on a module with a lot of panels).
 *
 * `opts.imageQuickPanel: false` skips the small "Image" quick-stats panel/
 * button (imagelayer.js's own addImageBlock() `quickPanel` flag) while
 * keeping the background image and the deeper Stats panel — Gilles,
 * 2026-10-03, on sequencer specifically: "enleve aussi le bouton 'image'
 * et la fenetre associee" (same request already applied to focus.js/
 * guider.js's own hand-written templates). Other scaffolded templates
 * (inspector/polar/parkmanager) keep the default.
 *
 * `opts.otherPanel: false` drops the "Other" catch-all panel/button below
 * entirely (same thread, right after: "enleve aussi le bouton 'other' et
 * sa fenetre") — unlike guider.js's own removal, this can genuinely drop
 * reachability for whatever `panelSpecs` doesn't list, so only opt out of
 * it for a module actually checked to have nothing worth keeping there.
 *
 * `opts.imageFrom: (mod) => moduleName|null`, if given, shows a SLAVE
 * module's background image + Stats button instead of this module's own
 * (today's only caller, planner.js, has no "image" of its own at all) —
 * reads its live slaves.sequencemodule element, re-read on every rebuild
 * so picking a different slave instance re-subscribes to that one's image
 * instead. `opts.imageFromLabel` is an i18n.js KEY (not resolved text, same
 * reasoning as spec.title above) for the fixed panel/quicknav label to use
 * - no live property label available from a module this template was
 * never mounted on.
 *
 * Returns `mount(client, moduleName)`, ready to re-export as a template's
 * own `mount`.
 */
export function buildScaffoldTemplate(panelSpecs, imagePos, opts) {
  const ip = { x: 660, y: 92, w: 280, ...imagePos };

  return function mount(client, moduleName) {
    Panels.setScope(client.backendId + "::" + moduleName);
    Panels.clear();

    let disposers = [];
    function track(node) { disposers.push(node._dispose); return node; }
    function dispose() { while (disposers.length) disposers.pop()(); }

    function build(mod) {
      dispose();
      Panels.clear();
      const has = (name) => name in mod.properties;
      const quickNavEntries = [];

      // Profile load/save lives in the dedicated "Parameters" box (app.js's
      // gear button, buildParamsPanel in render.js) — not built here. No
      // "header" panel either any more (render.js's own renderModuleView
      // doc comment: Gilles, 2026-10-03, "la supprimer completement").

      // Folded specs (foldIntoActions: true) are built first so their node(s)
      // can be handed straight to renderActionsPanel() as `extra.node` -
      // same ordering navigator.js/focus.js/guider.js already use for their
      // own hand-built equivalents.
      const foldedNodes = [];
      for (const spec of panelSpecs) {
        if (!spec.foldIntoActions) continue;
        const exists = spec.custom ? (spec.customProps || []).some(has) : has(spec.id);
        if (!exists) continue;
        if (spec.custom) {
          foldedNodes.push(track(spec.custom(client, moduleName)));
        } else {
          foldedNodes.push(track(renderProperty(client, moduleName, spec.id, { framed: spec.framed === true, includeElements: spec.includeElements })));
          for (const extra of spec.extra || []) {
            if (has(extra)) foldedNodes.push(track(renderProperty(client, moduleName, extra, { framed: spec.framed === true })));
          }
        }
      }
      renderActionsPanel(client, moduleName, mod, track, quickNavEntries, undefined, { node: foldedNodes });

      // "actions" plus any further level1="Actions" group (issue #300) -
      // renderActionsPanel() above already surfaces every one of them, so
      // none of them should also land in the "Other" catch-all below.
      const known = new Set(["image", ...Object.keys(mod.properties).filter((n) => mod.properties[n].level1 === "Actions")]);
      for (const spec of panelSpecs) {
        known.add(spec.id);
        for (const extra of spec.extra || []) known.add(extra);
        for (const p of spec.customProps || []) known.add(p);
        if (spec.foldIntoActions) continue;
        if (spec.onClick) {
          if (!has(spec.id)) continue;
          const title = (spec.title && t(spec.title)) || mod.properties[spec.id].label || spec.id;
          quickNavEntries.push({
            id: spec.id, label: title, icon: spec.icon, iconOnly: spec.iconOnly,
            onClick: () => spec.onClick(client, moduleName, title),
          });
          continue;
        }
        const exists = spec.custom ? (spec.customProps || []).some(has) : has(spec.id);
        if (!exists) continue;
        // spec.title, when a template gives one (e.g. focus.js's "Focus
        // curve"), is an i18n.js *key*, not literal text - panelSpecs
        // arrays are built once at module-import time (see focus.js/
        // sequencer.js), long before a language is even selected, so
        // resolving it here (inside build(), which re-runs on every module
        // event, including the one a language change triggers) is what
        // keeps it reactive instead of frozen at whatever language was
        // current on import.
        const title = (spec.title && t(spec.title)) || (!spec.custom && mod.properties[spec.id].label) || spec.id;
        const b = Panels.make({ id: spec.id, title, x: spec.x, y: spec.y, w: spec.w, collapsed: spec.collapsed });
        if (spec.custom) {
          b.appendChild(track(spec.custom(client, moduleName)));
        } else {
          b.appendChild(track(renderProperty(client, moduleName, spec.id, { framed: spec.framed !== false })));
          for (const extra of spec.extra || []) {
            if (has(extra)) b.appendChild(track(renderProperty(client, moduleName, extra)));
          }
        }
        quickNavEntries.push({ id: spec.id, label: title, icon: spec.icon, iconOnly: spec.iconOnly });
      }

      addImageBlock(client, moduleName, mod, "image", "image", Panels, track, disposers, quickNavEntries, ip, { quickPanel: !opts || opts.imageQuickPanel !== false });

      if (opts && opts.imageFrom) {
        const slaveModuleName = opts.imageFrom(mod);
        if (slaveModuleName) {
          const label = (opts.imageFromLabel && t(opts.imageFromLabel)) || "Image";
          addImageBlockFrom(client, slaveModuleName, label, Panels, track, disposers, quickNavEntries, ip, { quickPanel: !opts || opts.imageQuickPanel !== false });
        }
      }

      // Anything this template doesn't know about explicitly (a future
      // property this module gains) still needs to be reachable — fold it
      // into one catch-all panel rather than silently dropping it.
      const hasprofileNames = Object.keys(mod.properties).filter((n) => mod.properties[n].hasprofile === true);
      for (const n of hasprofileNames) known.add(n);
      const rest = Object.keys(mod.properties).filter((n) => !known.has(n));
      if (rest.length && (!opts || opts.otherPanel !== false)) {
        const b = Panels.make({ id: "other", title: t("common.other"), x: 20, y: 620, w: 300 });
        for (const name of rest) b.appendChild(track(renderProperty(client, moduleName, name)));
        quickNavEntries.push({ id: "other", label: t("common.other") });
      }
      updateQuickNav(quickNavEntries);
    }

    return moduleLifecycle(client, moduleName, build, dispose);
  };
}
