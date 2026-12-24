// js/citysearch.js — "Search a city" modal for the location step
// (wizard.js's renderLocationStep): picks a real place by country then
// name from a small bundled world-cities dataset (front/geo-data/,
// see its own README.md for the source) instead of typing
// latitude/longitude/altitude by hand. Purely client-side, no backend
// round trip (Gilles, 2026-12-18: "directement sur le front").
//
// Dataset rows are [name, countryCode, lat, lon, altitudeMeters,
// population] - countryCode (ISO 3166-1 alpha-2) is turned into a
// localized country name at render time via Intl.DisplayNames rather
// than bundling a separate name list.

import { el, iconButton } from "./dom.js";
import { t, getLanguage } from "./i18n.js";

const MAX_RESULTS = 50;

let citiesPromise = null;
function loadCities() {
  if (!citiesPromise) {
    citiesPromise = fetch("geo-data/cities.json")
      .then((res) => {
        if (!res.ok) throw new Error(`citysearch: cities.json failed to load (${res.status})`);
        return res.json();
      });
  }
  return citiesPromise;
}

function safeCountryName(countryNames, code) {
  try { return countryNames.of(code) || code; } catch (e) { return code; }
}

/**
 * onPick({ name, country, lat, lon, alt }) is called once a result row
 * is clicked, right before the modal closes.
 */
export function openCitySearchDialog(onPick) {
  const overlay = el("div", { class: "dialog-overlay" });
  function close() { overlay.remove(); }

  const countrySelect = el("select", { class: "field-input" });
  countrySelect.appendChild(el("option", { value: "" }, t("citysearch.allCountries")));
  const search = el("input", { type: "search", class: "field-input", placeholder: t("citysearch.searchPlaceholder") });
  const list = el("div", { class: "device-picker-list citysearch-list" });
  const statusEl = el("div", { class: "muted small" });

  const dialog = el("div", { class: "dialog citysearch-dialog" }, [
    el("div", { class: "panel-header-row" }, [el("h3", { text: t("citysearch.title") }), iconButton("close", t("common.close"), close)]),
    el("div", { class: "form-row" }, [countrySelect, search]),
    statusEl,
    list,
  ]);
  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  document.body.appendChild(overlay);

  statusEl.textContent = t("citysearch.loading");
  loadCities().then((cities) => {
    const countryNames = new Intl.DisplayNames([getLanguage()], { type: "region" });
    const countries = [...new Set(cities.map((c) => c[1]))]
      .map((code) => ({ code, label: safeCountryName(countryNames, code) }))
      .sort((a, b) => a.label.localeCompare(b.label));
    for (const c of countries) countrySelect.appendChild(el("option", { value: c.code }, c.label));

    function refresh() {
      const country = countrySelect.value;
      const query = search.value.trim().toLowerCase();
      list.innerHTML = "";
      if (!country && !query) { statusEl.textContent = t("citysearch.pickCountryHint"); return; }

      let results = cities;
      if (country) results = results.filter((c) => c[1] === country);
      if (query) results = results.filter((c) => c[0].toLowerCase().includes(query));
      results = results.slice().sort((a, b) => b[5] - a[5]);
      const total = results.length;

      for (const [name, code, lat, lon, alt] of results.slice(0, MAX_RESULTS)) {
        list.appendChild(el("button", {
          type: "button", class: "device-row",
          onclick: () => { onPick({ name, country: code, lat, lon, alt }); close(); },
        }, [
          el("span", { class: "device-row-title", text: `${name} — ${safeCountryName(countryNames, code)}` }),
          el("span", { class: "muted small", text: `${lat}, ${lon}` }),
        ]));
      }
      if (total === 0) statusEl.textContent = t("citysearch.noResults");
      else if (total > MAX_RESULTS) statusEl.textContent = t("citysearch.moreResults", { count: String(total) });
      else statusEl.textContent = "";
    }
    countrySelect.addEventListener("change", refresh);
    search.addEventListener("input", refresh);
    refresh();
  }).catch(() => { statusEl.textContent = t("citysearch.loadError"); });
}
