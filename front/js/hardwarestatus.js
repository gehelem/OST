// hardwarestatus.js - compact, shared "is my hardware up?" pill: INDI
// server state + the connectivity of the started equipment's devices, one
// implementation wherever that summary is needed (today: the setup
// wizard's header) instead of each screen re-deriving it from indiserver/
// indiactivedrivers/indidriverstatus/activeequipment on its own. Logic in
// equipmentmodel.js's hardwareStatusView(), unit-tested there; this file
// is only the DOM wrapper, same split as equipmentrigs.js/equipmentmodel.js.

import { el, levelDot } from "./dom.js";
import { t } from "./i18n.js";
import { hardwareStatusView } from "./equipmentmodel.js";

const MODULE = "GlobalDatastore";

export function buildHardwareStatus(client, scope) {
  const dotSlot = el("span");
  const textSlot = el("span");
  const pill = el("span", { class: "indi-pill hw-status" }, [dotSlot, textSlot]);

  function render() {
    const equipProp = client.get(client.topics.property(MODULE, "equipments"));
    const v = hardwareStatusView(
      client.controllerData("indiserver"),
      (equipProp && equipProp.rows) || [],
      client.controllerData("indiactivedrivers"),
      client.controllerData("indidriverstatus"),
      client.controllerData("activeequipment"),
    );

    let text;
    if (v.state === "serverdown") text = t("hwstatus.serverDown");
    else if (v.state === "noequipment") text = t("hwstatus.noEquipment");
    else text = v.equipmentName + " · " + t("equipment.state." + v.state, { connected: String(v.connected), total: String(v.total) });

    let title = text;
    if (v.rig && v.rig.unresolved.length) title += " — " + t("equipment.unresolvedHint", { devices: v.rig.unresolved.join(", ") });
    if (v.rig && v.rig.failedDrivers.length) title += " — " + t("equipment.failedHint", { drivers: v.rig.failedDrivers.join(", ") });

    dotSlot.replaceChildren(levelDot(v.level, ""));
    textSlot.textContent = text;
    pill.title = title;
  }

  scope.subscribe(client.topics.controllerData("indiserver"), render);
  scope.subscribe(client.topics.controllerData("indiactivedrivers"), render);
  scope.subscribe(client.topics.controllerData("indidriverstatus"), render);
  scope.subscribe(client.topics.controllerData("activeequipment"), render);
  scope.subscribe(client.topics.property(MODULE, "equipments"), render);
  return pill;
}
