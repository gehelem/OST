// templates/globaldatastore.js — bespoke, DOCKED screen for
// GlobalDatastore (infos.template "globaldatastore", see
// src/globaldatastore.cpp): general backend-wide config (optics,
// equipment, locations), not a live instrument - reads better as a
// fixed settings-style block than as floating panels someone has to
// arrange, same DOCKED escape hatch as indipanel.js.
//
// Priority order: 1) INDI server & drivers (below), 2) modules & confs
// (incl. the setup wizard shortcut) + equipments/optics/locations
// grids still to come.

import { updateQuickNav } from "../render.js";
import { buildIndiPanel } from "../views.js";
import { el } from "../dom.js";

export const DOCKED = true;

export function mount(client, moduleName) {
  const root = el("div", { class: "globaldatastore-view" });
  const scope = client.scope();

  // ---- INDI server & drivers ----
  // Reuses views.js's own buildIndiPanel() wholesale (same one the
  // Controller view and the setup wizard's step 1 already share) -
  // strip its own .panel framing, this view provides its own.
  const indiBody = el("section", { class: "panel" });
  root.appendChild(indiBody);
  const indiNode = buildIndiPanel(client, scope);
  indiNode.classList.remove("panel");
  indiBody.appendChild(indiNode);

  function build(mod) {
    // Nothing yet beyond INDI above.
  }

  const unsub = client.subscribe(client.topics.module(moduleName), build);
  return { node: root, dispose: () => { unsub(); scope.dispose(); updateQuickNav([]); } };
}
