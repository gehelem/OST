// templates/parkmanager.js — scaffolded template for the "parkmanager"
// module (see scaffold.js's own header). Real property names confirmed
// against src/modules/parkmanager/parkmanager.json / libs/indimodule.cpp's
// giveMeAnActions()/giveMeALocation() (parkmanager.cpp never calls
// defineMeAsImager() - no "image" property here, matching Rooster's own
// parkmanager.component.html, which has no image card either):
// slaves (hasprofile:true - plannermodule, stays Parameters-modal-only,
// same as any hasprofile property this template doesn't list below),
// mountstate (home/parked - RA/DEC/tracking used to live here too, removed
// as redundant with giveMeMountControls()'s own generic mirror, issue
// #284; tracking's own replacement panel is the "mounttracking" custom
// entry below, RA/DEC wasn't given one - this module's own job is
// park/dome automation state, not position tracking, unlike navigator.js),
// domestate (parked/shutterclosed), weatherstate (global) + coming
// (sunrise/sunset, shown alongside weatherstate via panelSpecs' own
// "extra" - the same pairing guider.js uses for values+calibrationvalues),
// weatherrules/timerules (both hasprofile:true, given their own panel like
// sequencer.js's own "sequence" since Rooster surfaces them directly too,
// not modal-only) - plus the generic actions.

import { buildScaffoldTemplate } from "./scaffold.js";
import { renderProperty } from "../render.js";
import { el } from "../dom.js";

// giveMeMountControls()'s own mirrored properties are keyed by whatever
// device is currently "devices.mount" (not a fixed name the way
// panelSpecs' own `id` entries are) - a plain panelSpec can't point at
// one, so this resolves the real key itself, synchronously, each time
// scaffold.js's build() calls it (same re-run-on-every-update guarantee
// templates/navigator.js's own equivalent relies on). renderProperty()
// already renders correctly - visually empty - for a property that
// doesn't exist yet, so no separate "not connected" placeholder is needed
// here; it just starts showing data once the real one appears.
function mountTrackingPanel(client, moduleName) {
  const devices = client.get(client.topics.property(moduleName, "devices"));
  const mountDevice = devices && devices.elements.mount && devices.elements.mount.value;
  if (!mountDevice) return el("div");
  return renderProperty(client, moduleName, mountDevice + "TELESCOPE_TRACK_STATE", { framed: false });
}

export const mount = buildScaffoldTemplate([
  { id: "mountstate", x: 20, y: 330, w: 300 },
  {
    id: "mounttracking", title: "parkmanager.tracking", x: 20, y: 440, w: 300, framed: false,
    custom: mountTrackingPanel, customProps: ["devices"],
  },
  { id: "domestate", x: 350, y: 330, w: 260 },
  { id: "weatherstate", extra: ["coming"], x: 20, y: 460, w: 300 },
  { id: "timerules", x: 350, y: 460, w: 300 },
  { id: "weatherrules", x: 680, y: 460, w: 260 },
]);
