// templates/stacker.js — scaffolded screen for the "stacker" module
// (live stacking, issue #247). Gilles, 2026-10-27: background image +
// stats in quicknav like focus, actions panel first with the general
// status (state) and stacked-frame count folded into its optional
// slot (not the preview image - that's the global background), then
// exactly one panel below grouping alignment + input (+ camera device
// selection, needed for the BLOB input mode) - no other window.
//
// Real property names confirmed against src/modules/stacker/stacker.json:
// status (state), stack (size), input (folder/blob/path), alignment
// (enabled), alignmentbackend (sep/opencv), preprocess
// (hotpixelremoval/usemasterdark/masterdarkpath), image, plus actions
// (play/pause/stop) and devices (camera), both generic to any
// IndiModule via giveMeAnActions()/giveMeADevice(). otherPanel:false
// also drops the generic per-device connect/disconnect controls every
// IndiModule gets (devicesactions/server, not in stacker.json itself)
// - same move already made in sequencer.js, for the same reason -
// which is also why preprocess is folded into the same panel instead
// of left to the (disabled) catch-all: otherPanel:false would make it
// unreachable otherwise.

import { buildScaffoldTemplate } from "./scaffold.js";

export const mount = buildScaffoldTemplate(
  [
    { id: "status", foldIntoActions: true, extra: ["stack"] },
    { id: "alignment", x: 20, y: 210, w: 300, extra: ["alignmentbackend", "input", "devices", "preprocess"] },
  ],
  undefined,
  { imageQuickPanel: false, otherPanel: false },
);

// actions and alignment stacked in the left column (same move as
// focus.js's own actions+tilt) - alignment's panelSpec x/y above is
// just the pre-reorganize fallback position.
export const PANEL_LAYOUT = {
  actions: { col: 0, order: 0, wFrac: 1 / 4 },
  alignment: { col: 0, order: 1, wFrac: 1 / 4 },
};
