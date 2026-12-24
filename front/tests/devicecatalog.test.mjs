// Checks front/js/devicecatalog.js against an INDI catalog snapshot
// (fixtures/indi-catalog-2.2.5.json, built from INDI 2.2.5's share/indi
// XML files: label, binary, family, manufacturer).
// Run: node --test front/tests/

import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { DEVICE_CATALOG } from "../js/devicecatalog.js";
import { buildDeviceCatalog, searchDevices } from "../js/devicemodel.js";

const INDI = JSON.parse(readFileSync(new URL("./fixtures/indi-catalog-2.2.5.json", import.meta.url), "utf8"));
const BY_LABEL = new Map(INDI.map((e) => [e.label, e]));
const ROLES = ["camera", "guidecamera", "mount", "filter", "focuser", "guidest4", "gps", "accessory"];

test("device ids are unique", () => {
  const ids = DEVICE_CATALOG.devices.map((d) => d.id);
  assert.deepEqual(ids.filter((id, i) => ids.indexOf(id) !== i), []);
});

test("every entry has a brand, a model, known roles and a connection", () => {
  for (const d of DEVICE_CATALOG.devices) {
    assert.ok(d.brand && d.model, d.id);
    assert.ok(d.roles.length && d.roles.every((r) => ROLES.includes(r)), d.id);
    assert.ok(d.connections.length, d.id);
  }
});

test("every label exists in the INDI catalog, with the fallback binary", () => {
  for (const d of DEVICE_CATALOG.devices) {
    for (const c of d.connections) {
      for (const label of c.labels) {
        const e = BY_LABEL.get(label);
        assert.ok(e, `${d.id}: label "${label}" not in INDI`);
        assert.equal(c.binary, e.binary, `${d.id}: binary of "${label}"`);
      }
    }
    for (const label of d.hides || []) assert.ok(BY_LABEL.has(label), `${d.id}: hidden label "${label}" not in INDI`);
  }
});

test("brands use the INDI manufacturer spelling where the catalog has one", () => {
  for (const d of DEVICE_CATALOG.devices) {
    const makers = new Set(d.connections.flatMap((c) => c.labels.map((l) => BY_LABEL.get(l).manufacturer)));
    assert.ok(makers.has(d.brand), `${d.id}: brand "${d.brand}" vs ${[...makers].join(", ")}`);
  }
});

test("joined with INDI, every curated device is installed and no brand is split", () => {
  const devices = buildDeviceCatalog(DEVICE_CATALOG, INDI);
  for (const d of devices.filter((x) => x.source === "overlay")) assert.ok(d.installed, d.id);
  const playerOne = searchDevices(devices, { query: "playerone" }).groups.flatMap((g) => g.devices.map((d) => d.model));
  assert.deepEqual(playerOne.sort(), ["Player One camera (any model)", "Player One filter wheel"]);
});
