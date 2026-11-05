// templates/globaldatastore.js — bespoke screen for GlobalDatastore
// (infos.template "globaldatastore", see src/globaldatastore.cpp).
// Intentionally empty for now - content pending.

import { updateQuickNav, moduleLifecycle } from "../render.js";
import * as Panels from "../panels.js";

export function mount(client, moduleName) {
  Panels.setScope(client.backendId + "::" + moduleName);
  Panels.clear();

  function build(mod) {
    Panels.clear();
    updateQuickNav([]);
  }

  return moduleLifecycle(client, moduleName, build);
}
