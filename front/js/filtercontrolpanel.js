// filtercontrolpanel.js — reusable "filter wheel controls" panel body,
// built on top of giveMeAFilterWheel()'s own generic mirror (FILTER_SLOT,
// indimodule.cpp) the same way focuscontrolpanel.js is built on
// giveMeAFocuser()'s own mirror.
//
// Unlike focuser/mount, there is exactly one property to show
// (FILTER_SLOT, a single LOV-constrained, directly editable int element) -
// renderProperty() already renders a lovConstrained int as a <select>
// generically, so no bespoke widget is needed here, just that one call.
//
// Reusable (buildFilterControlsPanel(client, moduleName)).

import { el } from "./dom.js";
import { renderProperty } from "./render.js";
import { t } from "./i18n.js";

// Rebuilds the whole body whenever the configured filter device changes -
// needed to show/hide the "not available" placeholder (same reasoning as
// focuscontrolpanel.js's own buildFocusControlsPanel()).
export function buildFilterControlsPanel(client, moduleName) {
  const wrap = el("div", { class: "filter-controls-panel" });
  let innerDispose = null;
  // Own sentinel object, not undefined/null - same reasoning as
  // focuscontrolpanel.js's own UNINITIALIZED.
  const UNINITIALIZED = {};
  let currentFilterDevice = UNINITIALIZED;

  function buildInner(filterDevice) {
    if (filterDevice === currentFilterDevice) return; // "devices" re-emits on any of its elements changing, not just filter
    currentFilterDevice = filterDevice;
    if (innerDispose) { innerDispose(); innerDispose = null; }
    wrap.innerHTML = "";
    if (!filterDevice) {
      wrap.appendChild(el("div", { class: "muted small", text: t("common.notAvailable") }));
      return;
    }

    const node = renderProperty(client, moduleName, "FILTER_SLOT", { framed: false });
    wrap.appendChild(node);
    innerDispose = node._dispose || null;
  }

  const unsubDevices = client.subscribe(client.topics.property(moduleName, "devices"), (prop) => {
    buildInner(prop && prop.elements.filter && prop.elements.filter.value);
  });

  wrap._dispose = () => {
    unsubDevices();
    if (innerDispose) innerDispose();
  };
  return wrap;
}
