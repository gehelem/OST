// devicecatalog.js - curated device list of the setup wizard (overlay
// joined with the INDI catalog by devicemodel.js).
//
// Entry fields:
//   id           stable key, never reused
//   brand        as the user knows it; use the catalog `manufacturer`
//                spelling so derived entries of the same brand group with it
//   model        product name; kind "family" = one entry for a product line
//                whose model comes from the live device name
//   aliases      extra search words (product names, series)
//   roles        wizard roles: camera, guidecamera, mount, filter, focuser,
//                guidest4, gps, accessory
//   hides        catalog labels this entry stands for without starting them
//   connections  [{ id, method, labels, binary }]
//                labels  INDI catalog labels (key into indidrivers)
//                binary  used only when no label is in the catalog
//                method  usb_sdk | usb_serial | network (informative)
//
// Labels are checked against an INDI catalog snapshot by
// front/tests/devicecatalog.test.mjs. To add a brand: copy the labels
// from /usr/share/indi/*.xml, keep entries sorted by brand.

const usb = (label, binary) => ({ id: "usb", method: "usb_sdk", labels: [label], binary });
const serial = (label, binary) => ({ id: "usb", method: "usb_serial", labels: [label], binary });
const wifi = (label, binary) => ({ id: "wifi", method: "network", labels: [label], binary });

const ONSTEP = "indi_lx200_OnStep";

export const DEVICE_CATALOG = {
  schemaVersion: 1,
  devices: [
    // ---- OnStep controllers (one driver, serial or network) --------------
    { id: "onstep", brand: "OnStep", model: "OnStep / OnStepX mount", aliases: ["onstepx", "lx200"], roles: ["mount", "guidest4"],
      connections: [serial("LX200 OnStep", ONSTEP)] },
    { id: "emcan-em31pro", brand: "Emcan Astro", model: "EM31Pro", aliases: ["onstep"], roles: ["mount", "guidest4"],
      connections: [serial("EM31Pro", ONSTEP)] },
    { id: "juwei-14", brand: "Juwei", model: "Juwei 14", aliases: ["onstep"], roles: ["mount", "guidest4"],
      connections: [serial("Juwei 14", ONSTEP)] },
    { id: "juwei-17", brand: "Juwei", model: "Juwei 17", aliases: ["onstep"], roles: ["mount", "guidest4"],
      connections: [serial("Juwei 17", ONSTEP)] },
    { id: "mlastro-sal33", brand: "MLAstro", model: "SAL-33", aliases: ["onstep"], roles: ["mount", "guidest4"],
      connections: [serial("SAL-33", ONSTEP)] },
    { id: "warpastron-warpdrive", brand: "WarpAstron", model: "WarpDrive", aliases: ["onstep", "wd-20", "wd20"], roles: ["mount", "guidest4"],
      connections: [serial("WARPDRIVE", ONSTEP)] },

    // ---- Player One ----------------------------------------------------------
    { id: "playerone-camera", brand: "PlayerOne", model: "Player One camera (any model)", kind: "family",
      aliases: ["player one", "poa", "apollo", "ares", "ceres", "mars", "neptune", "poseidon", "saturn", "uranus", "xena", "zeus"],
      roles: ["camera", "guidecamera"],
      hides: ["PlayerOne Camera 1", "PlayerOne Camera 2", "PlayerOne Camera 3"],
      connections: [usb("PlayerOne CCD", "indi_playerone_ccd")] },
    { id: "playerone-efw", brand: "PlayerOne", model: "Player One filter wheel", aliases: ["player one", "poa", "efw", "phoenix"], roles: ["filter"],
      connections: [usb("PlayerOne EFW", "indi_playerone_wheel")] },

    // ---- Touptek ---------------------------------------------------------------
    { id: "touptek-camera", brand: "Touptek", model: "Toupcam camera (any model)", kind: "family",
      aliases: ["toupcam", "toupsky", "atr", "gpcmos", "skyeye"], roles: ["camera", "guidecamera"],
      connections: [usb("Toupcam", "indi_toupcam_ccd")] },
    { id: "touptek-efw", brand: "Touptek", model: "Toupcam filter wheel", aliases: ["toupcam", "efw"], roles: ["filter"],
      connections: [usb("Toupcam EFW", "indi_toupcam_wheel")] },
    { id: "touptek-aaf", brand: "Touptek", model: "Toupcam focuser", aliases: ["toupcam", "aaf"], roles: ["focuser"],
      connections: [usb("Toupcam AAF", "indi_toupcam_focuser")] },
    { id: "touptek-sh20", brand: "Touptek", model: "SH20 mount", aliases: ["harmonic"], roles: ["mount"],
      connections: [serial("TOUPTEK SH20", "indi_touptek_sh20")] },

    // ---- Wanderer Astro (serial) ---------------------------------------------
    { id: "wanderer-snowflake", brand: "Wanderer Astro", model: "Snowflake filter wheel", roles: ["filter"],
      connections: [serial("Wanderer Snowflake", "indi_wanderer_snowflake_wheel")] },
    { id: "wanderer-filtercube", brand: "Wanderer Astro", model: "FilterCube", aliases: ["rasa"], roles: ["filter"],
      connections: [serial("Wanderer FilterCube", "indi_rasa_filtercube_wheel")] },
    { id: "wanderer-rotator-lite", brand: "Wanderer Astro", model: "Rotator Lite", roles: ["accessory"],
      connections: [serial("Rotator Lite", "indi_wanderer_lite_rotator")] },
    { id: "wanderer-rotator-lite-v2", brand: "Wanderer Astro", model: "Rotator Lite V2", roles: ["accessory"],
      connections: [serial("Rotator Lite V2", "indi_wanderer_rotator_lite_v2")] },
    { id: "wanderer-rotator-mini", brand: "Wanderer Astro", model: "Rotator Mini (V1, V2)", roles: ["accessory"],
      connections: [serial("Rotator Mini V1-2", "indi_wanderer_rotator_mini")] },
    { id: "wanderer-cover-v3", brand: "Wanderer Astro", model: "WandererCover V3", aliases: ["flat", "dust cap"], roles: ["accessory"],
      connections: [serial("Wanderer Cover V3", "indi_wanderer_cover")] },
    { id: "wanderer-cover-v4-ec", brand: "Wanderer Astro", model: "WandererCover V4-EC", aliases: ["flat", "dust cap"], roles: ["accessory"],
      connections: [serial("WandererCover V4-EC", "indi_wanderercover_v4_ec")] },
    { id: "wanderer-cover-v4-pro-ec", brand: "Wanderer Astro", model: "WandererCover V4 Pro-EC", aliases: ["flat", "dust cap"], roles: ["accessory"],
      connections: [serial("WandererCover V4 Pro-EC", "indi_wanderercover_v4_pro_ec")] },
    { id: "wanderer-eclipse", brand: "Wanderer Astro", model: "Eclipse", aliases: ["flat", "dust cap"], roles: ["accessory"],
      connections: [serial("Wanderer Eclipse", "indi_wanderer_eclipse")] },
    { id: "wanderer-eta-m54", brand: "Wanderer Astro", model: "ETA M54", roles: ["accessory"],
      connections: [serial("Wanderer ETA M54", "indi_wanderer_eta")] },
    { id: "wanderer-box-pro-v3", brand: "Wanderer Astro", model: "WandererBox Pro V3", aliases: ["power"], roles: ["accessory"],
      connections: [serial("WandererBox Pro V3", "indi_wandererbox_pro_v3")] },
    { id: "wanderer-box-plus-v3", brand: "Wanderer Astro", model: "WandererBox Plus V3", aliases: ["power"], roles: ["accessory"],
      connections: [serial("WandererBox Plus V3", "indi_wandererbox_plus_v3")] },
    { id: "wanderer-dew-terminator", brand: "Wanderer Astro", model: "Dew Terminator", aliases: ["dew", "power"], roles: ["accessory"],
      connections: [serial("Wanderer Dew Terminator", "indi_wanderer_dew_terminator")] },

    // ---- ZWO -------------------------------------------------------------------
    { id: "zwo-asi-camera", brand: "ZWO", model: "ASI camera (any model)", kind: "family",
      aliases: ["asi", "asi120", "asi174", "asi178", "asi183", "asi220", "asi224", "asi290", "asi294", "asi462", "asi482",
        "asi485", "asi533", "asi585", "asi662", "asi678", "asi715", "asi1600", "asi2400", "asi2600", "asi6200", "asi071"],
      roles: ["camera", "guidecamera"],
      connections: [usb("ZWO CCD", "indi_asi_ccd")] },
    { id: "zwo-efw", brand: "ZWO", model: "EFW filter wheel", aliases: ["efw"], roles: ["filter"],
      connections: [usb("ZWO EFW", "indi_asi_wheel")] },
    { id: "zwo-eaf", brand: "ZWO", model: "EAF focuser", aliases: ["eaf"], roles: ["focuser"],
      connections: [usb("ZWO EAF", "indi_asi_focuser")] },
    { id: "zwo-caa", brand: "ZWO", model: "CAA rotator", aliases: ["caa"], roles: ["accessory"],
      connections: [usb("ZWO CAA", "indi_asi_rotator")] },
    { id: "zwo-st4", brand: "ZWO", model: "USB-ST4 guide port", aliases: ["st4"], roles: ["guidest4"],
      connections: [usb("ZWO ST4", "indi_asi_st4")] },
    { id: "zwo-am3", brand: "ZWO", model: "AM3 mount", aliases: ["am3"], roles: ["mount", "guidest4"],
      connections: [serial("ZWO AM3 USB", "indi_lx200am5"), wifi("ZWO AM3 WiFi", "indi_lx200am5")] },
    { id: "zwo-am5", brand: "ZWO", model: "AM5 mount", aliases: ["am5"], roles: ["mount", "guidest4"],
      connections: [serial("ZWO AM5 USB", "indi_lx200am5"), wifi("ZWO AM5 WiFi", "indi_lx200am5")] },
    { id: "zwo-am7", brand: "ZWO", model: "AM7 mount", aliases: ["am7"], roles: ["mount", "guidest4"],
      connections: [serial("ZWO AM7 USB", "indi_lx200am5"), wifi("ZWO AM7 WiFi", "indi_lx200am5")] },
  ],
};
