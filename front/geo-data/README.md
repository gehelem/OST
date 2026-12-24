# geo-data/

City data for the wizard's location step (`js/citysearch.js`), used to
fill a "locations" row's lat/lon/altitude from a real place name instead
of typing coordinates by hand.

| File | Contents | Source |
|---|---|---|
| `cities.json` | ~34.3k cities/towns worldwide, population ≥ 15,000 (or a seat of administrative division) — `[name, countryCode, lat, lon, altitudeMeters, population]` per row | [GeoNames](https://www.geonames.org/) `cities15000.txt`, downloaded 2026-12-18. Licensed [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) — attribution: GeoNames. |

`countryCode` is the ISO 3166-1 alpha-2 code GeoNames itself uses;
`citysearch.js` turns it into a localized country name at render time via
`Intl.DisplayNames` rather than bundling a separate name list. Altitude is
GeoNames' own `elevation` column, falling back to `dem` (SRTM 90m digital
elevation model) when `elevation` is blank — both in meters.

Regenerating this file: download `cities15000.zip` from
[download.geonames.org/export/dump/](https://download.geonames.org/export/dump/),
keep the 2nd (name), 5th/6th (lat/lon), 9th (country code), 15th/16th
(population/elevation) and 17th (dem) tab-separated columns, round
lat/lon to 4 decimals (~11m, already far more precise than a telescope
site needs).
