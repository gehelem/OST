// templates/globaldatastore.js — bespoke, DOCKED screen for
// GlobalDatastore (infos.template "globaldatastore", see
// src/globaldatastore.cpp): general backend-wide config (optics,
// equipment, locations), not a live instrument - reads better as a
// fixed settings-style block than as floating panels someone has to
// arrange, same DOCKED escape hatch as indipanel.js. Empty for now -
// content pending.

import { updateQuickNav } from "../render.js";
import { el } from "../dom.js";

export const DOCKED = true;

export function mount(client, moduleName) {
  const root = el("div", { class: "globaldatastore-view" });

  function build(mod) {
    // Nothing yet.
  }

  const unsub = client.subscribe(client.topics.module(moduleName), build);
  return { node: root, dispose: () => { unsub(); updateQuickNav([]); } };
}
