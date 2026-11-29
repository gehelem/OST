// sky-engine.js — the sky-dome view: canvas render + wheel-zoom + trackball
// drag/pan. New, clean implementation (not ported from skymap) — see
// sky-projection.js's own header for why, and
// notes/NOTES-frontend-ostcore-planetarium.md for the full chantier
// context. Stars/constellations/Messier/Sun/Moon/planets, all computed
// live via astronomy-engine for whatever instant `getTime()` returns
// (never hardcoded to "now" — see the note's "barre de visibilite"
// requirement: this engine already supports an arbitrary displayed time,
// the UI to scrub it is a separate follow-up).
//
// Panning: a unit quaternion (js/quaternion.js) rotates each point's fixed-
// frame vector before projecting, instead of accumulating az/alt deltas
// directly — the latter is exactly what made skymap's old drag "blow up
// near the zenith" (see the note). The drag algorithm itself ("the
// grabbed point tracks the cursor exactly") is the standard arcball/
// trackball technique; verified against its own precise contract
// (dragged point lands exactly under the new cursor, for a range of
// drags including ones crossing the zenith) with a standalone script
// before this file used it at all.
//
// Selection: a tap/click (not a drag — distinguished by total pointer
// movement, see CLICK_THRESHOLD_PX) hit-tests the catalog in screen space
// and calls onSelect(). Deliberately not a right-click/long-press context
// menu (Gilles, 2026-09-29: "point epineux : la selection d'un objet, on
// fait comment ? ... attention = future app android pour qui ca va poser
// probleme") — works identically for mouse and (single-)touch, no
// platform-specific gesture at all; the caller (templates/navigator.js)
// shows the selection as a regular panel with action buttons, same as
// everything else in this app, not a menu at the tap position.

import { Body, Horizon, Equator, Illumination } from "../lib/astronomy-engine.js";
import { makeObserver, equatorialToHorizontal, equatorialOfDateToHorizontal, equatorialHorizontalRotation, horizontalToEquatorial, horizontalOfDateToEquatorial, horizontalToVector, vectorToHorizontal, vectorToScreen, screenToVector, magnitudeToRadius, starMagnitudeLimit, sensorFovCorners, sensorMosaicTileCorners, eclipticToEquatorial } from "./sky-projection.js";
import { identity, multiply, conjugate, rotateVector, fromTwoVectors } from "./quaternion.js";
import { loadCatalog } from "./sky-catalog.js";
import { clipPolygonToHemisphere, polygonContainsLonLat } from "../lib/sphere-clip.js";

// Below this many CSS px of total movement between pointerdown and
// pointerup, a gesture counts as a tap/click (selection) rather than a
// drag (pan) — Gilles, 2026-09-29: "clic droit... attention = future app
// android pour qui ca va poser probleme". Works identically for mouse and
// touch, no platform-specific gesture (no right-click, no long-press).
const CLICK_THRESHOLD_PX = 6;
// How close (CSS px) a tap needs to land to a catalog object to select it,
// rather than just recording the raw RA/Dec of the tap itself.
const HIT_RADIUS_PX = 12;

// Distance (CSS px) between two Touch points - the only thing pinch-to-zoom
// (_onTouchStart/_onTouchMove) needs from a TouchList's own two entries.
function touchDistance(touches) {
  return Math.hypot(touches[0].clientX - touches[1].clientX, touches[0].clientY - touches[1].clientY);
}

// ZOOM_MAX raised three times now (6 -> 20 -> 100 -> 200, Gilles,
// 2026-10-03: "le zoom max n'est pas assez fin, augmente la limite", then
// twice more the same day) - purely a magnification ceiling by this point
// (starMagnitudeLimit() below already reaches every star any catalog here
// contains well before ZOOM_MIN*5=2.5), useful for precisely judging
// position against nearby grid lines/objects (e.g. polar alignment
// against the meridian) rather than revealing more stars.
export const ZOOM_MIN = 0.5, ZOOM_MAX = 200;
// How many points to sample around the true horizon circle when
// showTrueHorizon is on — see render()'s own comment on why it's not just
// the dome edge once panned.
const HORIZON_SAMPLES = 72;

// Equatorial/azimuthal grid graduations (Gilles, 2026-09-30: "regles
// graduees dynamiquement en fonction du niveau de zoom", then 2026-10-01,
// correcting an earlier single-line-per-system pass: "ce que je veux
// c'est un cadrillage ! ... avec des epaisseurs differentes dynamiques (5°
// gras et 1° fin par exemple, mais qui s'ajuste en fonction de
// l'echelle)") — pickGradStepDeg() picks the finest of these "usual"
// intervals that keeps the line count under a zoom-scaled budget, so the
// grid gets denser as you zoom in instead of a fixed spacing that's either
// sparse zoomed out or an unreadable smear zoomed in.
const GRAD_STEPS_DEG = [60, 30, 15, 10, 5, 2, 1, 0.5];
function pickGradStepDeg(rangeDeg, zoom) {
  const maxLines = 12 * Math.max(1, zoom);
  let step = GRAD_STEPS_DEG[0];
  for (const s of GRAD_STEPS_DEG) {
    if (rangeDeg / s <= maxLines) step = s; else break;
  }
  return step;
}
// Major lines (thicker, full opacity - every line gets its own coordinate
// label regardless, see drawCornerLabel()) sit at 5x the minor spacing
// (Gilles's own "5°/1°" example) - but capped at 10°, never coarser
// (Gilles, 2026-10-02: "la determination du 'pas majeur' est curieuse
// lorsqu'on est completement dezoome, on va se limiter a 10° max, pas
// plus" - fully zoomed out, minorStep can be 60° and 5x that (300°) is
// nonsensical against a 360° range, leaving only 1-2 major lines total).
// If the minor step alone already exceeds 10° there's no room for a
// distinct major tier below the cap, so every drawn line just becomes
// major instead (nothing coarser to fall back to, and there are few
// enough lines at that zoom for that to look reasonable anyway).
const GRAD_MAJOR_RATIO = 5;
const GRAD_MAJOR_CAP_DEG = 10;
function pickMajorStepDeg(minorStep) {
  const ratioStep = minorStep * GRAD_MAJOR_RATIO;
  if (ratioStep <= GRAD_MAJOR_CAP_DEG) return ratioStep;
  const capped = Math.floor(GRAD_MAJOR_CAP_DEG / minorStep) * minorStep;
  return capped > 0 ? capped : minorStep;
}
function isMajorLine(value, majorStep) {
  const m = ((value % majorStep) + majorStep) % majorStep;
  return m < 1e-6 || majorStep - m < 1e-6;
}
// Picks a grid line's label anchor among its (already-projected)
// {x,y,visible} sample points: prefers the bottom-most one that's
// actually within the canvas rectangle, INSET by `margin` on every side
// (Gilles, 2026-10-02: "le tour de l'ecran, idealement en bas") -
// hemisphere-"visible" alone isn't enough, an anchor picked from
// hemisphere-visible-but-off-canvas points (e.g. once zoomed in past
// domeRadius > canvas size - see this file's own header) left labels
// nowhere on screen at any real zoom ("toujours KO"). `margin` needs to
// cover both drawCornerLabel()'s own offset (the text is drawn a bit
// *above* the anchor) and roughly half a label's own width/height, or a
// clamped anchor right at the canvas edge would still place the actual
// text outside it (caught the same way: re-verifying by actually checking
// the drawn fillText() coordinates, not just "is there an anchor at all").
// If none of the (necessarily finite) sample points land exactly inside
// the inset rectangle - common once zoomed in, where the on-canvas slice
// of a line can be a sliver much narrower than the sampling step - falls
// back to whichever sample is closest to it, clamped just inside. Only
// needs a modest, fixed sample count either way: "closest point" doesn't
// require actually hitting a narrow window the way "did we sample a point
// strictly inside it" would.
function pickLabelAnchor(points, w, h, margin) {
  let onCanvas = null;
  let near = null, nearDistSq = Infinity;
  const lo = margin, hiX = w - margin, hiY = h - margin;
  for (const p of points) {
    if (!p.visible) continue;
    if (p.x >= lo && p.x <= hiX && p.y >= lo && p.y <= hiY) {
      if (!onCanvas || p.y > onCanvas.y) onCanvas = p;
    } else {
      const dx = p.x < lo ? lo - p.x : (p.x > hiX ? p.x - hiX : 0);
      const dy = p.y < lo ? lo - p.y : (p.y > hiY ? p.y - hiY : 0);
      const d = dx * dx + dy * dy;
      if (d < nearDistSq) { nearDistSq = d; near = p; }
    }
  }
  if (onCanvas) return onCanvas;
  if (!near) return null;
  return { x: Math.min(Math.max(near.x, lo), hiX), y: Math.min(Math.max(near.y, lo), hiY) };
}
// A "bottom-most on-canvas" anchor (pickLabelAnchor() above) breaks down
// for a family of lines that all converge on one shared point at ONE end
// (e.g. every azimuth line meets every other one at the zenith): dropping
// just that exact shared sample (as every azimuth-line call site here
// does) isn't enough, since the very next sample in from it is still
// close enough that several different lines' "bottom-most" pick still
// lands in essentially the same spot on screen, near that shared point,
// rather than spread out (Gilles, 2026-10-02: "regroupent en haut,
// horizontal" - trimming only the exact duplicate wasn't the real fix).
// This instead walks `points` in the order given and returns the first
// one that's actually on-canvas - so passing them ordered away from the
// shared end (e.g. an azimuth line's own horizon-to-zenith sweep, in that
// order) anchors the label at each line's own distinguishing end instead.
// Falls back to pickLabelAnchor()'s nearest-point rule if nothing in
// `points` was on-canvas at all.
function pickOrderedLabelAnchor(points, w, h, margin) {
  const lo = margin, hiX = w - margin, hiY = h - margin;
  for (const p of points) {
    if (p.visible && p.x >= lo && p.x <= hiX && p.y >= lo && p.y <= hiY) return p;
  }
  return pickLabelAnchor(points, w, h, margin);
}
// Grid lines converge toward a pole/zenith, so once panned/zoomed near one
// (Gilles, 2026-10-02: "lorsque je m'approche du pole les graduations se
// resserrent autour du pole - normal / les libelles font pareil, et du
// coup ... tous les libelles se retrouvent presque au meme endroit") each
// individual line's own anchor is still correctly ON that line, but
// several different lines' anchors can end up only a few pixels apart -
// not the earlier "several lines picked the exact same shared point" bug
// (pickOrderedLabelAnchor() above), a distinct one where every anchor is
// genuinely distinct but too close together to read once the actual text
// is drawn. Labels are queued as {anchor, text, major} candidates instead
// of drawn immediately, major ones placed first (skipping fewer of them
// under crowding matters more - there are always far fewer to begin
// with), each checked with a real measureText()-based bounding box against
// every box already placed (any two grid labels can be different lengths,
// e.g. "0h" vs "12h40", so a fixed pixel radius would either false-negative
// on long labels or over-cull short ones) - overlapping candidates are
// simply skipped rather than drawn on top of each other. `placedBoxes` is
// shared across every label family in a single render() (RA/Dec/Az/Alt/
// meridian all queue into the same array) so none of them overlap each
// other either, not just within their own family.
function placeDeclutteredLabels(ctx, candidates, placedBoxes, fontPx, offsetPx) {
  const sorted = candidates.slice().sort((a, b) => (b.major ? 1 : 0) - (a.major ? 1 : 0));
  const padX = 3, padY = 2;
  for (const c of sorted) {
    const textWidth = ctx.measureText(c.text).width;
    const cx = c.anchor.x, cy = c.anchor.y - offsetPx;
    const box = { left: cx - textWidth / 2 - padX, right: cx + textWidth / 2 + padX, top: cy - fontPx / 2 - padY, bottom: cy + fontPx / 2 + padY };
    const overlaps = placedBoxes.some((b) => box.left < b.right && box.right > b.left && box.top < b.bottom && box.bottom > b.top);
    if (overlaps) continue;
    placedBoxes.push(box);
    ctx.globalAlpha = c.major ? 1 : 0.55;
    drawCornerLabel(ctx, c.anchor, c.text, offsetPx);
  }
  ctx.globalAlpha = 1;
}
// Strokes a polyline given as an array of already-projected {x,y,visible}
// points, breaking across any gap where the line leaves the currently
// visible (front) hemisphere and picking back up wherever it re-enters -
// and returns its label anchor (see pickLabelAnchor() above).
function strokePolyline(ctx, points, w, h, margin) {
  let started = false;
  ctx.beginPath();
  for (const p of points) {
    if (!p.visible) { started = false; continue; }
    if (!started) { ctx.moveTo(p.x, p.y); started = true; } else { ctx.lineTo(p.x, p.y); }
  }
  ctx.stroke();
  return pickLabelAnchor(points, w, h, margin);
}
// Nonzero-rule point-in-polygon test against clipPolygonToHemisphere()'s
// own output rings ({x,y,z} view-space vectors, tested here by their own
// x/y - topologically equivalent to testing after vectorToScreen, which is
// just a radial rescale). Used by the Milky Way render's self-correction
// check (see its own doc comment) to ask "does this clipped result think
// the view centre is inside" without needing a full screen projection.
function pointInViewRings(rings, x, y) {
  let parity = 0;
  for (const ring of rings) {
    let inside = false;
    for (let i = 0, j = ring.length - 1; i < ring.length; j = i++) {
      const xi = ring[i].x, yi = ring[i].y, xj = ring[j].x, yj = ring[j].y;
      if ((yi > y) !== (yj > y) && x < ((xj - xi) * (y - yi)) / (yj - yi) + xi) inside = !inside;
    }
    if (inside) parity ^= 1;
  }
  return !!parity;
}
// A grid line's coordinate value, anchored at strokePolyline()'s own
// bottom-most-on-canvas point - Gilles, 2026-10-01: "tu n'as pas ajoute
// les graduations, coordonnees equatoriales et azimutales comme je te
// l'avais demande": the lines alone aren't the "graduations", the
// coordinate numbers are. Called for EVERY visible-on-canvas line, major
// or minor (Gilles, 2026-10-02, after an earlier major-only pass:
// "chaque graduation doit porter un libelle de valeur"). `offsetPx` is in
// device pixels (render() scales it by the current devicePixelRatio, same
// as the font size itself - see render()'s own `uiFont`/`dpr` - a fixed
// CSS-pixel-sized offset would otherwise shrink to almost nothing on a
// high-DPI screen).
function drawCornerLabel(ctx, p, text, offsetPx) {
  ctx.fillText(text, p.x, p.y - offsetPx);
}
// RA graduation label, in hours - the "usual" unit for equatorial
// coordinates (as opposed to plain degrees) in every telescope-control
// context this app already uses (see templates/navigator.js's own
// fmtHours() for target RA). Compact ("2h"/"2h30", not "2h00m00s") since
// this is a quick on-sky reference, not a precision readout.
function fmtRaHoursLabel(raDeg) {
  const h = ((raDeg / 15) % 24 + 24) % 24;
  const hh = Math.floor(h + 1e-9);
  const mm = Math.round((h - hh) * 60);
  return mm === 0 ? `${hh}h` : `${hh}h${String(mm).padStart(2, "0")}`;
}
// Azimuth graduation label - wraps to [0,360), the correct convention for
// azimuth (and the only place this file used to wrap-to-positive Dec/Alt
// values too, which broke them - see fmtSignedDegLabel() below).
function fmtDegLabel(deg) {
  return `${Math.round(((deg % 360) + 360) % 360)}°`;
}
// Declination/altitude graduation label - both are signed, -90° to +90°,
// never wrapping (Gilles, 2026-10-02: "probleme sur l'affichage des
// declinaisons (en equatorial) et des altitude (en altaz) ... rien a voir
// avec les axes qu'ils sont censes graduer" - fmtDegLabel()'s own [0,360)
// wrap wasn't just visually off for these, it silently turned e.g. dec=-30
// into "330°", not a smaller mislabelling but a different, wrong value).
function fmtSignedDegLabel(deg) {
  return `${Math.round(deg)}°`;
}
// Multiples of `step` within [min, max], aligned through zero rather than
// from `min` itself - e.g. rangeSteps(-90, 90, 60) is [-60, 0, 60], not
// [-90, -30, 30, 90], so 0 (the equator/horizon itself) is always one of
// the lines regardless of step.
function rangeSteps(min, max, step) {
  const start = Math.ceil(min / step - 1e-9) * step;
  const out = [];
  for (let v = start; v <= max + 1e-9; v += step) out.push(Math.round(v * 1e6) / 1e6);
  return out;
}

// Ground mask (Gilles, 2026-10-01: "si horizon : la partie inferieure doit
// etre masquee ! (on ne voit quasiment pas le trait)"): when showTrueHorizon
// is on and the view has been panned enough to look toward/below the real
// horizon, the below-horizon portion of the current view gets filled with a
// distinct "ground" colour and everything normally drawn there (stars,
// lines...) gets clipped away, instead of relying on the thin horizon line
// alone to convey it.
//
// The real (fixed-frame) altitude at a given screen offset from the dome's
// centre - screenToVector() already clamps to the visible (front) hemisphere,
// so this is only meaningful for offsets within the dome disk.
function altitudeAtOffset(offX, offY, domeRadius, rotation, projection) {
  const viewVec = screenToVector(offX, offY, domeRadius, projection);
  const fixedVec = rotateVector(conjugate(rotation), viewVec);
  return vectorToHorizontal(fixedVec).altitude;
}

const GROUND_MASK_RAYS = 120;
const GROUND_MASK_BISECT_STEPS = 10;

// Small enough to give a clean, near-orthogonal local North/East screen
// direction regardless of a Messier object's own (possibly much larger)
// angular size - see the position-angle rendering block's own doc comment.
const MESSIER_DIR_EPS_DEG = 0.01;

/**
 * Returns the boundary between sky and ground on the currently visible
 * dome, as `{ points, isGroundPoly }` (points: {x,y} offsets from the dome
 * centre) - or `null` if the whole visible dome is real sky (nothing to
 * mask, the common case at the default zenith-centred view), or the string
 * "none" if the whole visible dome is below the real horizon (fully
 * masked).
 *
 * The true horizon is a great circle (alt=0 is always 90° from the
 * zenith), so under an arbitrary rotation + orthographic projection it
 * divides the visible hemisphere into two regions separated by a single
 * curve. Rather than tracing that curve analytically (messy once it also
 * has to be closed off along the dome's own edge), this walks a ray from
 * the dome's centre to its edge at each of GROUND_MASK_RAYS angles and
 * binary-searches each ray for the altitude=0 crossing.
 *
 * This only produces a simple polygon when traced from a centre that's
 * actually ON the side being traced - every ray from such a point crosses
 * the horizon at most once, so "collapse to the centre" (no sky/ground
 * this far out) or "extend fully to the edge" (this whole ray agrees)
 * both stay well-defined. `isGroundPoly` says which side `points`
 * actually describes: sky when the dome's own centre is itself sky (the
 * common case), ground when it's below the horizon instead - tracing the
 * *sky* boundary from a ground-side centre would have half the rays
 * (the ones that never reach any sky at all) collapse onto that centre,
 * producing a degenerate sliver instead of the real shape rather than the
 * true region. The caller clips to the complement when it's ground.
 */
function computeSkyPolygon(domeRadius, rotation, projection) {
  const centerAlt = altitudeAtOffset(0, 0, domeRadius, rotation, projection);
  const centerIsSky = centerAlt >= 0;
  let anyGround = !centerIsSky, anySky = centerIsSky;
  const points = [];
  for (let i = 0; i < GROUND_MASK_RAYS; i++) {
    const phi = (2 * Math.PI * i) / GROUND_MASK_RAYS;
    const dx = Math.cos(phi), dy = Math.sin(phi);
    const edgeAlt = altitudeAtOffset(dx * domeRadius, dy * domeRadius, domeRadius, rotation, projection);
    const edgeIsSky = edgeAlt >= 0;
    if (!edgeIsSky) anyGround = true; else anySky = true;
    let r;
    if (edgeIsSky === centerIsSky) {
      r = domeRadius; // whole ray agrees with the centre's own side - no crossing to find
    } else {
      let lo = 0, hi = domeRadius;
      for (let k = 0; k < GROUND_MASK_BISECT_STEPS; k++) {
        const mid = (lo + hi) / 2;
        const midIsSky = altitudeAtOffset(dx * mid, dy * mid, domeRadius, rotation, projection) >= 0;
        if (midIsSky === centerIsSky) lo = mid; else hi = mid;
      }
      r = (lo + hi) / 2;
    }
    points.push({ x: dx * r, y: dy * r });
  }
  if (!anyGround) return null;
  if (!anySky) return "none";
  return { points, isGroundPoly: !centerIsSky };
}

// No more per-body fixed `radius` (Gilles, 2026-10-01: "adapte la taille
// des planetes") - see the render() loop below for how each one is now
// sized live instead: Sun/Moon by their own real angular diameter (they
// have an actual visible disk), the five naked-eye planets by their
// current real apparent magnitude (Illumination(), same magnitudeToRadius()
// scale as stars) - a small, faint Mercury and a blazing Venus no longer
// draw as the same fixed dot regardless of how bright either actually is
// right now.
const PLANETS = [
  { body: Body.Sun, color: "#ffd54f", label: "Sun" },
  { body: Body.Moon, color: "#e0e0e0", label: "Moon" },
  { body: Body.Mercury, color: "#b0bec5", label: "Mercury" },
  { body: Body.Venus, color: "#fff59d", label: "Venus" },
  { body: Body.Mars, color: "#ef5350", label: "Mars" },
  { body: Body.Jupiter, color: "#ffcc80", label: "Jupiter" },
  { body: Body.Saturn, color: "#fff9c4", label: "Saturn" },
];
// Physical radii (km) for the two bodies large enough to have a real
// visible disk at this app's scale - every other body here is small
// enough (even Venus, at most ~1 arcminute) that only its brightness
// (magnitude), not its disk, is worth drawing.
const SUN_RADIUS_KM = 696000;
const MOON_RADIUS_KM = 1737.4;
const AU_KM = 149597870.7;

export class SkyEngine {
  /**
   * @param {HTMLCanvasElement} canvas
   * @param {object} opts
   * @param {number} opts.lat / opts.lon / opts.elev - observer site (degrees, degrees, metres)
   * @param {() => Date} [opts.getTime] - the instant to render; defaults to "now". The
   *        caller can swap this out later (e.g. a time-scrub control) without touching the engine.
   */
  constructor(canvas, opts) {
    this.canvas = canvas;
    this.ctx = canvas.getContext("2d");
    this.observer = makeObserver(opts.lat || 0, opts.lon || 0, opts.elev || 0);
    this.getTime = opts.getTime || (() => new Date());
    // Default zoom level - Gilles, 2026-10-16: "le niveau de zoom doit
    // etre a 10% par defaut", tried 1 then 20 first, settled on 5 after
    // trying several values live. Still the first-ever-render default
    // only - templates/navigator.js's own loadDisplaySettings() wins from
    // then on for a returning browser.
    this.zoom = 5;
    this.rotation = identity(); // view pan state - see this file's own header

    // Display settings (templates/navigator.js's "Settings" panel, Gilles,
    // 2026-09-30: "personnaliser l'affichage (reperes, horizon, niveau de
    // zoom, jour/nuit)") - plain public fields, the caller just sets them
    // and calls render() again, same as `zoom`/`rotation` already work.
    this.showConstellations = true;
    this.showCardinals = true;
    this.showMessier = true;
    // Gilles, 2026-10-06: "je n'ai pas de coche pour afficher/masquer les
    // planetes" - genuinely missing until now (the render loop drew
    // Sun/Moon/planets unconditionally, no show* gate at all, unlike every
    // other overlay). Default on (core celestial content, same as
    // showConstellations/showMessier above, not an optional reference
    // overlay like the grids).
    this.showPlanets = true;
    // Gilles, 2026-10-16, after trying several display-settings
    // combinations live: "on coche tout par defaut, sauf hips, day mode,
    // milky way, azimutal" - milky way was turned back on later the same
    // day ("coche par defaut milky way"), and showSensorImage further
    // below added as an exception instead. showAzimuthalGrid right below
    // stays off, along with dayMode/showHips further down.
    this.showTrueHorizon = true;
    this.showEquatorialGrid = true;
    this.showAzimuthalGrid = false;
    // Independent of showAzimuthalGrid - Gilles, 2026-10-03: "je ne vois
    // toujours pas le meridien, d'ailleurs son affichage n'est pas
    // conditionne par un toggle dans les settings" - it used to only ever
    // draw as part of the full azimuthal grid's own az=0 special case,
    // with no way to show just it on its own.
    this.showMeridian = true;
    // Gilles, 2026-10-01: "ajoute son affichage en optionnel dans les
    // settings du module" - one of the four named exceptions, 2026-10-16:
    // "sauf hips, day mode, milky way, azimutal", then explicitly turned
    // back on the same day ("coche par defaut milky way").
    this.showMilkyWay = true;
    // Gilles, 2026-10-01: "ajoute le trait de l'ecliptique en option".
    this.showEcliptic = true;
    // Gilles, 2026-10-03: "ajoute le noms des objets connus (etoiles,
    // messier)" - one toggle for both (star proper names + Messier
    // designations). Defaulted off at first (would otherwise clutter the
    // view at a deep star-count depth) but turned on by Gilles, 2026-10-16,
    // along with every other overlay here except the four named
    // exceptions above.
    this.showNames = true;
    // Gilles, 2026-10-03: "affiche la position du telescope (repere
    // orange) et le champ du capteur (cadre rouge)". Both default to
    // shown, unlike the reference overlays above (grids/horizon) - this
    // is the module's own core telescope-control info, not an optional
    // extra. mountRaDeg/mountDecDeg are OF DATE (navigator.cpp's own
    // mountposition, fed straight from the mount's INDI
    // EQUATORIAL_EOD_COORD - see equatorialOfDateToHorizontal()'s own
    // doc comment for why that's a different conversion than every
    // catalog object here uses), RA already converted from the wire's
    // own hours to degrees by the caller (templates/navigator.js) -
    // this file otherwise treats every RA as degrees throughout, this is
    // no exception. sensorFovWidthDeg/HeightDeg come from the "image"
    // element's own sampling (arcsec/px) x width/height (px) - the
    // camera-FOV-not-eyepiece decision from this chantier's own
    // requirements (Gilles, 2026-09-29: "on peut determiner le champ
    // avec ces donnees") - null until the caller has enough data to
    // compute them (camera+optic not configured yet, or no mountposition
    // update received at all).
    this.showMountPosition = true;
    this.showSensorFov = true;
    this.mountRaDeg = null;
    this.mountDecDeg = null;
    this.sensorFovWidthDeg = null;
    this.sensorFovHeightDeg = null;
    // StellarSolver's own Solution::orientation ("angle of the image from
    // North", degrees) from the last successful plate solve
    // (image.solverorientation, only meaningful when image.issolved) -
    // Gilles, 2026-10-0X: "on ne tient pas compte de l'orientation
    // (pourtant je te l'ai demande)" - the backend work exposing it was
    // already done earlier in this chantier, just never actually read
    // here. 0 (unrotated, North-up) until a solve has happened - see
    // sensorFovCorners()'s own doc comment for the rotation convention
    // and its one unverified assumption (the sign).
    this.sensorOrientationDeg = 0;
    // Issue #296 - StellarSolver's Parity (image.solverflipped), whether
    // the actual pixel content is mirrored relative to the sky -
    // independent of sensorOrientationDeg above (a pure rotation can't
    // tell a flip apart on its own). Only the captured-image warp below
    // reads this - the frame outline/up-marker are symmetric, a mirror
    // wouldn't change how they look anyway.
    this.sensorFlipped = false;
    // Mosaic definition (Gilles, 2026-10-21: "un ensemble de rectangles
    // (lignes x colonnes) se recouvrant selon le % defini") - persisted by
    // templates/navigator.js's own Mosaic definition dialog
    // (MOSAIC_SETTINGS_KEY), applied here as plain public fields the same
    // way every other display setting works. The framing-preview block
    // below draws cols x rows tiles instead of a single frame whenever
    // either is >1, still centred as a WHOLE on the current view.
    this.mosaicRows = 1;
    this.mosaicCols = 1;
    this.mosaicOverlapPercent = 20;
    // Gilles, 2026-10-01: "dans le cadre du capteur de la camera essaie de
    // m'afficher l'image prise ... toujours en optionnel" - a heavier,
    // speculative extra unlike showMountPosition/showSensorFov above.
    // Briefly turned on 2026-10-16 along with every other overlay in this
    // block, then explicitly turned back off the same day ("decoche par
    // defaut 'captured image in frame'") - stays off, unlike its siblings.
    // Backing state (_sensorImageUrl/_sensorImageEl) lives behind
    // setSensorImage() below, not plain fields - loading a JPEG is
    // asynchronous.
    this.showSensorImage = false;
    this._sensorImageUrl = null;
    this._sensorImageEl = null;
    // HiPS sky-survey background (js/hips-background.js, Gilles,
    // 2026-10-13: "ajouter les images de fond 'hips'") - default OFF, same
    // reasoning as showSensorImage above (heavier/speculative, and this
    // one also needs live internet access to show anything at all). Only
    // decides whether render() paints its own background opaque (false)
    // or leaves it transparent so templates/navigator.js's own Aladin
    // layer underneath shows through (true) - the actual Aladin
    // view/visibility is owned by hips-background.js, not this field.
    this.showHips = false;
    this.dayMode = false;
    // "orthographic" (default) or "stereographic" - see sky-projection.js's
    // own vectorToScreen()/screenToVector() doc comment for the actual
    // math and what each trades off (Gilles, 2026-10-02: "dans les
    // settings d'affichage prevois un toggle pour afficher en
    // stereographique/orthographique"). Passed through to every
    // vectorToScreen/screenToVector call in this file (rendering, drag,
    // tap-to-select, the ground mask's own ray-casting) - inconsistent
    // between them would mean "what's under the cursor" and "what's drawn
    // there" disagree.
    // Default "stereographic" - Gilles, 2026-10-16, after settling on the
    // other display-settings defaults: "coche aussi stereographic par
    // defaut" (opts.projection stays the override hook for a caller that
    // wants orthographic explicitly - templates/navigator.js doesn't pass
    // one, so this default is what actually takes effect there).
    this.projection = opts.projection === "orthographic" ? "orthographic" : "stereographic";
    // Whether the *app's own* light/dark theme is currently light — set
    // and kept in sync by the caller (templates/navigator.js watches
    // <html data-theme>). Independent of dayMode (that's the astronomical
    // simulation, this is just "does the light/dark palette below need to
    // flip so it's still visible against whatever background ends up on
    // screen") but both end up driving the exact same palette choice below
    // (Gilles, 2026-09-30, having switched the app to light theme: "en
    // mode clair le fond reste noir ... il faut aussi inverser les
    // couleurs (etoiles noires par exemple)").
    this.lightUI = !!opts.lightUI;
    // The app's own global "UI size" scale (Gilles, 2026-10-02: "il
    // faudrait que les libelles ... tiennent compte du niveau d'affichage
    // Tt" - "Tt" being that "UI size" slider, app.js's own applyZoom(),
    // 0.7x-1.6x). Independent of `zoom` above (this engine's own sky-dome
    // zoom): body.style.zoom already makes the whole canvas element (and
    // so domeRadius, and everything drawn relative to it) bigger/smaller
    // for free via resize()'s own getBoundingClientRect() call, but a
    // label's own font size/offsets are absolute device-pixel constants
    // that don't automatically follow that - see uiFont()/labelOffsetPx
    // below, the same way `dpr` already has to be applied explicitly.
    // Kept in sync by the caller the same way lightUI is (watches
    // <html>'s own style attribute for app.js's --ui-zoom custom property
    // changing, alongside its existing data-theme watch).
    this.uiZoom = opts.uiZoom || 1;
    this.onNeedsRender = opts.onNeedsRender || null; // called after wheel-zoom/drag changes, so the caller can re-render immediately instead of waiting for its own timer
    this.onSelect = opts.onSelect || null; // called on a tap/click that isn't a drag - see _handlePointerUp()
    this.onZoomChange = opts.onZoomChange || null; // called after wheel-zoom specifically (not pan/drag) - e.g. to persist it, see templates/navigator.js
    this.onRotationChange = opts.onRotationChange || null; // called once a pan/drag gesture ends and actually moved something - e.g. to persist it, see templates/navigator.js
    // Called at the end of EVERY render() (not just on a gesture end, unlike
    // onZoomChange/onRotationChange above) with {ra, dec, fovDeg, rotationDeg}
    // (degrees, J2000) describing the current view's center/extent/screen
    // orientation - js/hips-background.js's own sync() consumes this to
    // keep the Aladin layer lined up with whatever this engine is actually
    // showing, including the periodic 30s time-refresh (templates/
    // navigator.js) which moves the sky without any gesture at all.
    this.onViewChange = opts.onViewChange || null;
    this.catalog = { stars: [], constellationLines: [], messier: [], milkyWay: [] };
    this._domeRadius = 1; // recomputed every render(), read by the drag/tap handlers to convert screen<->vector
    this._drag = null; // { grabVector (fixed-frame), rotationAtDragStart, startOffset, moved } while a gesture is in progress (mouse or touch)
    this._pinch = null; // { startDist (px), startZoom } while a two-finger pinch-to-zoom is in progress - see _onTouchStart()

    this._onMouseDown = this._onMouseDown.bind(this);
    this._onMouseMove = this._onMouseMove.bind(this);
    this._onMouseUp = this._onMouseUp.bind(this);
    this._onTouchStart = this._onTouchStart.bind(this);
    this._onTouchMove = this._onTouchMove.bind(this);
    this._onTouchEnd = this._onTouchEnd.bind(this);
    this._onWheel = this._onWheel.bind(this);
    canvas.addEventListener("wheel", this._onWheel, { passive: false });
    canvas.addEventListener("mousedown", this._onMouseDown);
    window.addEventListener("mousemove", this._onMouseMove);
    window.addEventListener("mouseup", this._onMouseUp);
    // Single-touch drags/pans, a tap (like a click) selects, two fingers
    // pinch-zoom (Gilles, 2026-10-03: "le zoom ... ne marche pas sur
    // tablette/smartphone (zoom/pinch)" - wheel-zoom was desktop-only) -
    // { passive: false } since we preventDefault to stop the page itself
    // from scrolling/zooming while panning/pinching the dome.
    canvas.addEventListener("touchstart", this._onTouchStart, { passive: false });
    canvas.addEventListener("touchmove", this._onTouchMove, { passive: false });
    canvas.addEventListener("touchend", this._onTouchEnd);
    canvas.addEventListener("touchcancel", this._onTouchEnd);
  }

  setSite(lat, lon, elev) {
    this.observer = makeObserver(lat, lon, elev || 0);
  }

  async loadCatalog(depth) {
    this.catalog = await loadCatalog(depth);
    // Bookkeeping only (sky-catalog.js's own loadCatalog() already
    // defaults an unrecognised depth to "light" internally) - lets a
    // caller (templates/navigator.js's settings panel) read back which
    // depth is actually loaded, e.g. to persist it, without keeping its
    // own separate copy of the same state.
    this.catalogDepth = depth;
  }

  /**
   * The last successfully solved image, to draw inside the sensor FOV
   * frame (Gilles, 2026-10-01: "essaie de m'afficher l'image prise",
   * "toujours en optionnel" - see showSensorImage's own doc comment).
   * A method (not a plain field like mountRaDeg etc.) because loading is
   * asynchronous - templates/navigator.js can call this on every "image"
   * property tick without care; a no-op if the URL hasn't actually
   * changed (avoids re-decoding the same JPEG every tick), and the
   * onload guard drops a stale load that resolves after a newer one was
   * already requested.
   */
  setSensorImage(url) {
    if (this._sensorImageUrl === url) return;
    this._sensorImageUrl = url;
    if (!url) { this._sensorImageEl = null; return; }
    const img = new Image();
    img.onload = () => {
      if (this._sensorImageUrl !== url) return; // superseded while loading
      this._sensorImageEl = img;
      if (this.onNeedsRender) this.onNeedsRender();
    };
    img.src = url;
  }

  /**
   * Re-centers the view on an arbitrary RA/Dec (Gilles, 2026-10-06, first
   * for "centrer la vue sur la position du telescope", generalized the
   * same day for the search panel's "click a result -> center on it").
   * Returns false (no-op) for a null/undefined RA or Dec - callers use
   * this to know whether centering actually happened.
   *
   * `opts.ofDate`: true for a position already expressed OF DATE
   * (mountRaDeg/mountDecDeg, or a planet's live Equator() position -
   * see searchLocal() below) - equatorialOfDateToHorizontal(), same
   * conversion as the mount marker's own drawing code. false (the
   * default) for a J2000 catalog position (this.catalog's own
   * stars/messier, or a backend search result - see this file's header
   * on why backend search results are also J2000: the DB is a static
   * catalog table, not a live-computed position) -
   * equatorialToHorizontal(), same as the hit-testing in _select().
   *
   * The screen center is always the view-space vector (0,0,1)
   * (toScreen()'s own x=-r*v.x/y=-r*v.y: both are zero exactly when
   * v.x=v.y=0, i.e. v.z=1 for a unit vector) - the minimal rotation
   * taking the target's fixed-frame vector there is exactly
   * fromTwoVectors(targetVector, {0,0,1}), same primitive the trackball
   * drag already uses for the opposite problem (point-under-cursor ->
   * cursor).
   */
  centerOn(raDeg, decDeg, opts) {
    if (raDeg === null || raDeg === undefined || decDeg === null || decDeg === undefined) return false;
    const date = this.getTime();
    const { azimuth, altitude } = (opts && opts.ofDate)
      ? equatorialOfDateToHorizontal(raDeg, decDeg, this.observer, date)
      : equatorialToHorizontal(raDeg, decDeg, this.observer, date);
    const targetVector = horizontalToVector(azimuth, altitude);
    this.rotation = fromTwoVectors(targetVector, { x: 0, y: 0, z: 1 });
    this.render();
    // Same "once per gesture" persistence path as a trackball drag ending
    // (see _handlePointerUp() above) - F5 should still show this centered
    // view afterwards, not silently revert to whatever was panned before.
    if (this.onRotationChange) this.onRotationChange();
    return true;
  }

  /** Thin wrapper kept for callers that only ever center on the mount
   * (templates/navigator.js's "center on mount" quicknav button) -
   * mountRaDeg/mountDecDeg are always OF DATE, see this file's own
   * constructor comment on them. */
  centerOnMount() {
    return this.centerOn(this.mountRaDeg, this.mountDecDeg, { ofDate: true });
  }

  /**
   * Client-side catalog search (Gilles, 2026-10-06: "fonction de
   * recherche multicriteres ... catalogues stockes localement dans
   * l'application (messier, planetes, IC, stars, ...)" - IC deferred,
   * see notes/NOTES-frontend-ostcore-planetarium.md). Plain substring
   * match, case-insensitive - same spirit as the backend's own
   * `LIKE '%term%'`, not fuzzy and not anchored to the start of the
   * name. `catalogs` is a Set of "stars"/"messier"/"planets" (whichever
   * the search panel's catalog-selection modal has checked).
   *
   * Only scans whatever `this.catalog` currently holds - i.e. the
   * catalog depth the user has selected in Settings (light/deep/full),
   * not necessarily "full" - this searches what's actually loaded on
   * the dome right now, not a separate heavier fetch just for search.
   *
   * Returns a flat array of {kind, name, ra (degrees, see this file's
   * RA convention), dec, mag, ofDate, catalog} - `ofDate` tells the
   * caller which conversion centerOn() needs: false for stars/messier
   * (static J2000 catalog data), true for planets (Equator() already
   * returns a live, of-date position, same category as mountRaDeg).
   */
  searchLocal(term, catalogs) {
    const needle = term.trim().toLowerCase();
    if (!needle) return [];
    const results = [];
    if (catalogs.has("stars") && this.catalog.stars) {
      for (const s of this.catalog.stars) {
        if (s.name && s.name.toLowerCase().includes(needle)) {
          results.push({ kind: "star", name: s.name, ra: s.ra, dec: s.dec, mag: s.mag, ofDate: false, catalog: "stars" });
        }
      }
    }
    if (catalogs.has("messier") && this.catalog.messier) {
      for (const m of this.catalog.messier) {
        const haystack = `${m.name} ${m.alt} ${m.desig}`.toLowerCase();
        if (haystack.includes(needle)) {
          results.push({ kind: "messier", name: m.alt ? `${m.name} (${m.alt})` : m.name, ra: m.ra, dec: m.dec, mag: m.mag, ofDate: false, catalog: "messier" });
        }
      }
    }
    if (catalogs.has("planets")) {
      const date = this.getTime();
      for (const p of PLANETS) {
        if (p.label.toLowerCase().includes(needle)) {
          const equ = Equator(p.body, date, this.observer, true, true);
          results.push({ kind: "planet", name: p.label, ra: equ.ra * 15, dec: equ.dec, mag: Illumination(p.body, date).mag, ofDate: true, catalog: "planets" });
        }
      }
    }
    return results;
  }

  _onWheel(ev) {
    ev.preventDefault();
    const f = ev.deltaY < 0 ? 1.1 : 1 / 1.1;
    this.zoom = Math.max(ZOOM_MIN, Math.min(ZOOM_MAX, this.zoom * f));
    if (this.onNeedsRender) this.onNeedsRender();
    if (this.onZoomChange) this.onZoomChange();
  }

  _screenCenter() {
    const r = this.canvas.getBoundingClientRect();
    return { cx: r.width / 2, cy: r.height / 2, rect: r };
  }

  /** CSS-pixel offset from the canvas's own center, for a {clientX,clientY}
   * point (a MouseEvent or one Touch both have these) — screenToVector/
   * vectorToScreen both work in that same offset space (see
   * sky-projection.js), not raw client/page coordinates. */
  _pointOffset(clientX, clientY) {
    const { cx, cy, rect } = this._screenCenter();
    return { x: clientX - rect.left - cx, y: clientY - rect.top - cy };
  }

  _handlePointerDown(clientX, clientY) {
    const off = this._pointOffset(clientX, clientY);
    const grabView = screenToVector(off.x, off.y, this._domeRadius, this.projection);
    // The point currently under the cursor, expressed in the FIXED
    // (unrotated) frame: view = rotation * fixed, so fixed = rotation^-1 *
    // view = conjugate(rotation) * view (unit quaternions: inverse = conjugate).
    const grabVector = rotateVector(conjugate(this.rotation), grabView);
    this._drag = { grabVector, rotationAtDragStart: this.rotation, startOffset: off, moved: false };
    this.canvas.classList.add("dragging");
  }

  _handlePointerMove(clientX, clientY) {
    if (!this._drag) return;
    const off = this._pointOffset(clientX, clientY);
    if (!this._drag.moved) {
      const d = Math.hypot(off.x - this._drag.startOffset.x, off.y - this._drag.startOffset.y);
      if (d > CLICK_THRESHOLD_PX) this._drag.moved = true;
    }
    const cView = screenToVector(off.x, off.y, this._domeRadius, this.projection);
    // The single minimal rotation taking the originally-grabbed view-space
    // point to the current cursor, composed onto the rotation that was
    // active at dragstart — see this file's header + quaternion.js's own
    // fromTwoVectors() doc for why this exact composition (verified with a
    // standalone script before this code existed at all).
    const grabView = rotateVector(this._drag.rotationAtDragStart, this._drag.grabVector);
    const delta = fromTwoVectors(grabView, cView);
    this.rotation = multiply(delta, this._drag.rotationAtDragStart);
    if (this.onNeedsRender) this.onNeedsRender();
  }

  _handlePointerUp() {
    if (!this._drag) return;
    const { startOffset, moved } = this._drag;
    this._drag = null;
    this.canvas.classList.remove("dragging");
    if (!moved && this.onSelect) this._select(startOffset.x, startOffset.y);
    // Once per gesture (not per mousemove, unlike onZoomChange which fires
    // per wheel tick - a drag can fire hundreds of move events) - Gilles,
    // 2026-10-01: "quand je fais F5 la position du planetarium n'est pas
    // preservee" (this.rotation, the pan/trackball state - zoom itself was
    // already fixed separately, see onZoomChange's own doc comment).
    if (moved && this.onRotationChange) this.onRotationChange();
  }

  _onMouseDown(ev) { if (ev.button === 0) { this._handlePointerDown(ev.clientX, ev.clientY); ev.preventDefault(); } }
  _onMouseMove(ev) { this._handlePointerMove(ev.clientX, ev.clientY); }
  _onMouseUp() { this._handlePointerUp(); }

  _onTouchStart(ev) {
    if (ev.touches.length === 1) {
      this._pinch = null;
      this._handlePointerDown(ev.touches[0].clientX, ev.touches[0].clientY);
      ev.preventDefault();
    } else if (ev.touches.length === 2) {
      // Pinch-to-zoom (Gilles, 2026-10-03: "le zoom (molette souris) ne
      // marche pas sur tablette/smartphone (zoom/pinch)") - mirrors
      // _onWheel()'s own zoom clamp + onNeedsRender/onZoomChange calls,
      // just driven by the ratio of the current two-finger distance to
      // the distance when the pinch started instead of a discrete wheel
      // tick. A second finger landing mid-drag cancels that drag first -
      // the gesture just became a pinch, not a pan.
      this._drag = null;
      this.canvas.classList.remove("dragging");
      this._pinch = { startDist: touchDistance(ev.touches), startZoom: this.zoom };
      ev.preventDefault();
    }
  }
  _onTouchMove(ev) {
    if (this._pinch) {
      if (ev.touches.length !== 2) return; // a third finger, or one lifted without a touchend yet - ignore until back to exactly two
      const scale = touchDistance(ev.touches) / this._pinch.startDist;
      this.zoom = Math.max(ZOOM_MIN, Math.min(ZOOM_MAX, this._pinch.startZoom * scale));
      if (this.onNeedsRender) this.onNeedsRender();
      if (this.onZoomChange) this.onZoomChange();
      ev.preventDefault();
      return;
    }
    if (!this._drag || ev.touches.length !== 1) return;
    this._handlePointerMove(ev.touches[0].clientX, ev.touches[0].clientY);
    ev.preventDefault();
  }
  _onTouchEnd(ev) {
    if (this._pinch) {
      // ev.touches lists whatever's still down after this touch ended -
      // below two fingers, the pinch is over; don't fall through to
      // _handlePointerUp()'s own tap-to-select, a pinch is never a tap.
      if (ev.touches.length < 2) this._pinch = null;
      return;
    }
    this._handlePointerUp();
  }

  /** Finds the catalog object nearest a tap/click, within HIT_RADIUS_PX —
   * re-projects the catalog fresh (cheap: only runs once per tap, not per
   * frame) rather than caching render()'s own per-frame positions, so it
   * can never drift out of sync with what's actually on screen. Falls back
   * to the raw RA/Dec under the tap when nothing catalogued is close
   * enough (e.g. centering an arbitrary point, not tied to any object).
   * Calls onSelect({kind, name, ra, dec, mag}) — kind is "star"/"messier"/
   * null (null = the raw-point fallback, no name/mag). */
  _select(offX, offY) {
    const date = this.getTime();
    const domeRadius = this._domeRadius;
    const toOffset = (v) => {
      const rv = rotateVector(this.rotation, v);
      return vectorToScreen(rv, domeRadius, this.projection);
    };
    let best = null, bestDist = HIT_RADIUS_PX;
    const consider = (kind, obj) => {
      const { azimuth, altitude } = equatorialToHorizontal(obj.ra, obj.dec, this.observer, date);
      const p = toOffset(horizontalToVector(azimuth, altitude));
      if (!p.visible) return;
      const d = Math.hypot(p.x - offX, p.y - offY);
      if (d < bestDist) { bestDist = d; best = { kind, ...obj }; }
    };
    for (const s of this.catalog.stars) consider("star", s);
    for (const m of this.catalog.messier) consider("messier", m);

    if (best) { this.onSelect(best); return; }

    // Nothing catalogued close enough - report the raw point instead.
    const view = screenToVector(offX, offY, domeRadius, this.projection);
    const fixed = rotateVector(conjugate(this.rotation), view);
    const { azimuth, altitude } = vectorToHorizontal(fixed);
    if (altitude < 0) return; // tapped past the dome edge - not a real sky point
    const { ra, dec } = horizontalToEquatorial(azimuth, altitude, this.observer, date);
    this.onSelect({ kind: null, ra, dec });
  }

  /** Matches the canvas's drawing-buffer size to its CSS size (device-pixel
   * aware) - the caller wires this to a ResizeObserver, since sizing is a
   * DOM/layout concern, not this engine's own. */
  resize(cssWidth, cssHeight) {
    const dpr = window.devicePixelRatio || 1;
    this.canvas.width = Math.max(1, Math.round(cssWidth * dpr));
    this.canvas.height = Math.max(1, Math.round(cssHeight * dpr));
  }

  destroy() {
    this.canvas.removeEventListener("wheel", this._onWheel);
    this.canvas.removeEventListener("mousedown", this._onMouseDown);
    window.removeEventListener("mousemove", this._onMouseMove);
    window.removeEventListener("mouseup", this._onMouseUp);
    this.canvas.removeEventListener("touchstart", this._onTouchStart);
    this.canvas.removeEventListener("touchmove", this._onTouchMove);
    this.canvas.removeEventListener("touchend", this._onTouchEnd);
    this.canvas.removeEventListener("touchcancel", this._onTouchEnd);
  }

  render() {
    const { ctx, canvas } = this;
    const w = canvas.width, h = canvas.height;
    ctx.clearRect(0, 0, w, h);

    // Background + foreground palette. Two independent things can make the
    // background light — dayMode (simulating an actual daytime sky) and
    // lightUI (the app's own theme happens to be light) — either one needs
    // every foreground colour (stars first and foremost) to invert too, or
    // they're invisible against it (Gilles, 2026-09-30, having switched the
    // app to light theme: "en mode clair le fond reste noir ... il faut
    // aussi inverser les couleurs (etoiles noires par exemple)"). Drawn
    // explicitly here (ctx.fillRect) rather than left to #bg-layer's own
    // CSS background showing through the transparent canvas, so this stays
    // the one, authoritative place that decides the sky's own colours,
    // independent of any CSS/canvas timing.
    const isLightBg = this.dayMode || this.lightUI;
    const bgColor = this.dayMode ? "#8ec8e8" : (this.lightUI ? "#e4e9ee" : "#05070c");
    // showHips: leave the canvas transparent instead (clearRect above
    // already did that) so templates/navigator.js's own Aladin layer,
    // sitting right underneath in #bg-layer, shows through - see
    // js/hips-background.js's own header comment. The ground mask below
    // still paints its own opaque fg.ground regardless (Aladin has no
    // concept of "below the local horizon", it would just show whatever
    // sky is in that direction - exactly what the mask exists to hide).
    if (!this.showHips) {
      ctx.fillStyle = bgColor;
      ctx.fillRect(0, 0, w, h);
    }
    const fg = isLightBg
      ? { dome: "rgba(0,0,0,0.28)", cardinal: "rgba(0,0,0,0.6)", constellation: "rgba(40,80,140,0.45)", star: "#15181c", messier: "rgba(27,94,32,0.85)", horizon: "rgba(180,110,0,0.65)", equator: "rgba(0,121,107,0.6)", equatorLine: "rgba(198,40,40,0.9)", azimuthal: "rgba(123,31,162,0.6)", meridian: "rgba(13,71,161,0.95)", milkyway: "rgba(60,80,110,0.35)", milkywayFill: "rgba(70,75,85,0.10)", ecliptic: "rgba(230,140,20,0.75)", grad: "rgba(0,0,0,0.55)", ground: "#cdbb95" }
      : { dome: "rgba(255,255,255,0.25)", cardinal: "rgba(255,255,255,0.55)", constellation: "rgba(100,160,220,0.35)", star: "#fff", messier: "rgba(129,199,132,0.85)", horizon: "rgba(255,193,7,0.55)", equator: "rgba(77,208,225,0.6)", equatorLine: "rgba(255,82,82,0.9)", azimuthal: "rgba(206,147,216,0.6)", meridian: "rgba(41,121,255,0.95)", milkyway: "rgba(200,215,235,0.18)", milkywayFill: "rgba(200,205,215,0.08)", ecliptic: "rgba(255,183,77,0.85)", grad: "rgba(255,255,255,0.75)", ground: "#241b12" };

    const cx = w / 2, cy = h / 2;
    const domeRadius = Math.min(w, h) / 2 * 0.96 * this.zoom;
    // Drag math (_onPointerDown/_onPointerMove) reads this via CSS pixels
    // (getBoundingClientRect), render() draws in device pixels (canvas.width/
    // height, dpr-scaled) - keep the radius used by both in sync by storing
    // it in CSS pixels here (matching _screenCenter()'s own units) and
    // dividing out the device-pixel ratio.
    const dpr = window.devicePixelRatio || 1;
    this._domeRadius = domeRadius / dpr;
    const date = this.getTime();
    // All drawing below happens in DEVICE pixels (canvas.width/height are
    // already dpr-scaled - see resize()). A literal "10px" font would then
    // render at 10 *device* pixels, i.e. as little as 3-5 CSS pixels tall
    // on a common 2x/3x-DPI screen - technically drawn, but small enough
    // to be effectively invisible (Gilles, 2026-10-02, after the previous
    // fix still left him seeing "strictement rien, absolument nulle part":
    // turned out to be exactly this - not a missing-label bug but an
    // illegible-label one). uiFont() keeps every label's actual on-screen
    // (CSS-pixel) size constant regardless of DPI, the same way
    // `_domeRadius` above already does for geometry. Also folds in
    // `uiZoom` (the app's own global "UI size", see this.uiZoom's own doc
    // comment) - every other piece of on-screen text in this app (panels,
    // buttons...) already grows/shrinks with it via body.style.zoom;
    // canvas text needs the same factor applied explicitly since it isn't
    // real DOM/CSS text.
    const labelScale = dpr * this.uiZoom;
    const uiFont = (px) => `${px * labelScale}px sans-serif`;
    const labelOffsetPx = 6 * labelScale;
    // Keeps a clamped label anchor (pickLabelAnchor()'s fallback path) far
    // enough from the canvas edge that the actual text - drawn offset
    // *above* the anchor, and centred, so it extends further still to
    // either side - never gets clipped off despite the anchor itself being
    // technically inside the rectangle.
    const labelMargin = labelOffsetPx + 24 * labelScale;

    const toScreen = (v) => {
      const rv = rotateVector(this.rotation, v);
      const p = vectorToScreen(rv, domeRadius, this.projection);
      return { x: cx + p.x, y: cy + p.y, visible: p.visible };
    };
    // Computed once per frame, not per catalog object - see
    // equatorialHorizontalRotation()'s own doc comment on why that matters
    // once the star count gets into the tens of thousands (Gilles,
    // 2026-10-03: "le grand saut ... on passe la taille au dessus sur les
    // catalogues" - the ~118k-star "full" depth this made possible).
    const eqjHorRotation = equatorialHorizontalRotation(date, this.observer);
    const project = (raDeg, decDeg) => {
      const { azimuth, altitude } = equatorialToHorizontal(raDeg, decDeg, this.observer, date, eqjHorRotation);
      return toScreen(horizontalToVector(azimuth, altitude));
    };

    // Dome edge. Once panned, this is just the current view's own field-of-
    // view boundary, not the true horizon (which would generally no longer
    // be a circle on screen at all) - see sky-projection.js's
    // horizontalToScreen doc, and showTrueHorizon below for the actual
    // horizon reference.
    ctx.strokeStyle = fg.dome;
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.arc(cx, cy, domeRadius, 0, 2 * Math.PI);
    ctx.stroke();

    // True horizon (alt=0 in the FIXED frame, sampled and projected through
    // the current rotation like everything else) - distinct from the dome
    // edge above once panned. Off by default: mostly redundant with the
    // dome edge at the default (unpanned, zenith-centered) view, only
    // earns its own line once you've actually looked away from straight up.
    if (this.showTrueHorizon) {
      ctx.strokeStyle = fg.horizon;
      ctx.setLineDash([4, 4]);
      ctx.beginPath();
      let started = false;
      for (let i = 0; i <= HORIZON_SAMPLES; i++) {
        const az = (360 * i) / HORIZON_SAMPLES;
        const p = toScreen(horizontalToVector(az, 0));
        if (!p.visible) { started = false; continue; }
        if (!started) { ctx.moveTo(p.x, p.y); started = true; } else { ctx.lineTo(p.x, p.y); }
      }
      ctx.stroke();
      ctx.setLineDash([]);
    }

    // Ground mask: fills the below-horizon portion of the current view
    // with a distinct colour and clips everything drawn from here on
    // (equator/meridian/cardinals/constellations/stars/messier/planets) to
    // the real-sky region only - Gilles, 2026-10-01: "si horizon : la
    // partie inferieure doit etre masquee ! (on ne voit quasiment pas le
    // trait)": the thin dashed line above was easy to miss against a
    // starfield with nothing distinguishing "above" from "below" it.
    // groundClipActive tracks whether render() needs its own matching
    // ctx.restore() at the very end.
    let groundClipActive = false;
    let groundPolyToPaint = null; // ground-branch only, see below - painted AFTER everything else instead of clipped during it
    if (this.showTrueHorizon) {
      const skyPoly = computeSkyPolygon(domeRadius, this.rotation, this.projection);
      if (skyPoly === "none") {
        ctx.fillStyle = fg.ground;
        ctx.beginPath();
        ctx.arc(cx, cy, domeRadius, 0, 2 * Math.PI);
        ctx.fill();
        ctx.save();
        ctx.beginPath(); // empty path -> clip to nothing, hides everything after
        ctx.clip();
        groundClipActive = true;
      } else if (skyPoly && skyPoly.isGroundPoly) {
        // The dome's own centre is itself below the horizon - computeSkyPolygon()
        // traced the GROUND region instead (the only side that's actually
        // star-shaped from that centre, see its own doc comment). Rather
        // than clip() the rest of this render() call to the complement of
        // this polygon (circle minus ground, needing a compound two-subpath
        // evenodd clip - the only place this file ever did that), leave
        // everything below free to draw normally everywhere, including
        // where ground will end up, and just paint this polygon ground-
        // coloured ON TOP at the very end (see groundPolyToPaint below) -
        // same final pixels, since the ground fill is fully opaque, but no
        // complex clip region for every single star/grid-line/label draw
        // call in between to be tested against. A reported startup latency
        // regression (worst right after a reload, when the saved view
        // often starts out looking below the horizon) turned out to trace
        // back to verbose console logging during the investigation itself
        // rather than this clip, but the simpler no-clip version here is
        // still the better default regardless.
        groundPolyToPaint = skyPoly.points;
      } else if (skyPoly) {
        ctx.fillStyle = fg.ground;
        ctx.beginPath();
        ctx.arc(cx, cy, domeRadius, 0, 2 * Math.PI);
        ctx.fill();
        ctx.save();
        ctx.beginPath();
        skyPoly.points.forEach((p, i) => {
          if (i === 0) ctx.moveTo(cx + p.x, cy + p.y); else ctx.lineTo(cx + p.x, cy + p.y);
        });
        ctx.closePath();
        ctx.clip();
        // Restore the normal sky background within the clipped (sky-only)
        // region - the ground fill above covered the whole disk, this
        // undoes it back over just the sky portion. showHips: Gilles,
        // 2026-10-14, "lorsque je selectionne true horizon ca masque tout
        // le hips" - a real bug in the first pass, not just "leave it
        // opaque": SKIPPING this step (what the first pass did) left the
        // ground fill's own opaque paint sitting over the sky region too,
        // since that fill happens BEFORE this clip even exists - merely
        // not re-painting it never undid it. clearRect (not fillRect) is
        // what's actually needed to punch it back to transparent within
        // this clip, same as the main background's own clearRect at the
        // very top of render() does for the whole canvas.
        if (this.showHips) {
          ctx.clearRect(0, 0, w, h);
        } else {
          ctx.fillStyle = bgColor;
          ctx.fillRect(0, 0, w, h);
        }
        groundClipActive = true;
      }
      // skyPoly === null: whole visible dome is real sky, nothing to mask.
    }

    // Collects {anchor, text, major} across BOTH grids below instead of
    // drawing each label immediately - see placeDeclutteredLabels()'s own
    // doc comment for why (labels from lines that converge near a pole/
    // zenith need to be checked against each other, and against every
    // other label already on screen, not just drawn independently).
    const labelCandidates = [];

    // Equatorial grid: lines of constant RA (pole to pole, like meridians
    // of longitude) and constant Dec (parallels, dec=0 being the celestial
    // equator itself) - Gilles, 2026-10-01, correcting an earlier
    // single-line-per-system pass: "ce que je veux c'est un cadrillage !
    // (pas uniquement les valeurs sur le meridien et l'horizon) - avec des
    // epaisseurs differentes dynamiques (5° gras et 1° fin par exemple,
    // mais qui s'ajuste en fonction de l'echelle)". Sampled/projected in
    // equatorial coordinates (unlike the azimuthal grid below, native to
    // the observer's own horizontal frame) since RA/Dec are fixed on the
    // sky regardless of where the observer is or what time it is -
    // project() (RA/Dec -> screen) already does the equatorial ->
    // horizontal -> screen chain for every other catalog object. Every
    // line carries its own coordinate label (RA in hours, Dec in degrees).
    if (this.showEquatorialGrid) {
      const raMinor = pickGradStepDeg(360, this.zoom), raMajor = pickMajorStepDeg(raMinor);
      const decMinor = pickGradStepDeg(180, this.zoom), decMajor = pickMajorStepDeg(decMinor);
      ctx.fillStyle = fg.grad;
      ctx.font = uiFont(11);
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      const LINE_SAMPLES = 64;

      for (let ra = 0; ra < 360; ra += raMinor) {
        const major = isMajorLine(ra, raMajor);
        ctx.strokeStyle = fg.equator;
        ctx.lineWidth = major ? 1.3 : 0.5;
        ctx.globalAlpha = major ? 1 : 0.55;
        const pts = [];
        for (let i = 0; i <= LINE_SAMPLES; i++) pts.push(project(ra, -90 + (180 * i) / LINE_SAMPLES));
        strokePolyline(ctx, pts, w, h, labelMargin);
        // Anchor picked from pts[1..-1] specifically, not strokePolyline()'s
        // own full-array anchor - pts[0]/pts[-1] are the celestial poles
        // (dec=-90/+90), a single point shared by every RA line. Left in,
        // "bottom-most on-canvas" could pick that same shared point for
        // several different RA lines whenever it happens to be their own
        // extremal one, bunching their labels together there instead of
        // along each line's own path (Gilles, 2026-10-02: "regroupent en
        // haut" - the analogous azimuth/zenith case below, but the same
        // failure mode applies here too). Queued, not drawn immediately -
        // see placeDeclutteredLabels()'s own doc comment for why (lines
        // converging near a pole/zenith still each get their own correct,
        // but nearly-coincident, anchor).
        const anchor = pickLabelAnchor(pts.slice(1, -1), w, h, labelMargin);
        if (anchor) labelCandidates.push({ anchor, text: fmtRaHoursLabel(ra), major });
      }
      for (const dec of rangeSteps(-90, 90, decMinor)) {
        const major = isMajorLine(dec, decMajor);
        // Gilles, 2026-10-01: "dessine l'equateur en plus epais (DE=0)",
        // then "ca n'est pas assez marque, mais je ne voudrais pas que ce
        // soit plus epais : tente une autre couleur" - same thickness as
        // any other major line, but its own distinct colour instead.
        const isEquator = Math.abs(dec) < 1e-6;
        ctx.strokeStyle = isEquator ? fg.equatorLine : fg.equator;
        ctx.lineWidth = major ? 1.3 : 0.5;
        ctx.globalAlpha = isEquator ? 1 : major ? 1 : 0.55;
        const pts = [];
        for (let i = 0; i <= LINE_SAMPLES; i++) pts.push(project((360 * i) / LINE_SAMPLES, dec));
        const anchor = strokePolyline(ctx, pts, w, h, labelMargin);
        if (anchor) labelCandidates.push({ anchor, text: fmtSignedDegLabel(dec), major });
      }
      ctx.globalAlpha = 1;
    }

    // Local meridian: its OWN toggle (Gilles, 2026-10-03, after it was
    // only ever drawn as part of showAzimuthalGrid's own az=0 special
    // case: "je ne vois toujours pas le meridien, d'ailleurs son
    // affichage n'est pas conditionne par un toggle dans les settings" -
    // there was no way to show just the meridian without the whole
    // azimuthal grid). Always passes through the celestial pole (at
    // altitude = observer latitude, any hemisphere - see
    // equatorialToHorizontal's own precession-correct math, used here
    // instead of the textbook alt=latitude shortcut). Bold, dedicated blue
    // (Gilles, 2026-10-02: "affiche le en bleu gras"), not the plain
    // azimuthal-grid colour/major-minor thickness, and split in two
    // styles right at the pole (Gilles, 2026-09-30: "pointille du nord a
    // la polaire, et continu de la polaire au sud") - dashed below the
    // pole, solid from the pole through the zenith to the South point.
    const ARC_SAMPLES = 48;
    if (this.showMeridian) {
      ctx.strokeStyle = fg.meridian;
      ctx.lineWidth = 2.2;
      ctx.globalAlpha = 1;
      ctx.fillStyle = fg.grad;
      ctx.font = uiFont(11);
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      const ncpAlt = equatorialToHorizontal(0, 90, this.observer, date, eqjHorRotation).altitude;
      const splitAlt = Math.max(0, Math.min(90, ncpAlt));
      const drawMeridianArc = (azz, altFrom, altTo, dashed) => {
        if (altFrom === altTo) return;
        ctx.setLineDash(dashed ? [4, 4] : []);
        const pts = [];
        for (let i = 0; i <= ARC_SAMPLES; i++) pts.push(toScreen(horizontalToVector(azz, altFrom + (altTo - altFrom) * (i / ARC_SAMPLES))));
        strokePolyline(ctx, pts, w, h, labelMargin);
      };
      drawMeridianArc(0, 0, splitAlt, true);    // North point -> pole, dashed
      drawMeridianArc(0, splitAlt, 90, false);  // pole -> zenith, solid
      drawMeridianArc(180, 90, 0, false);       // zenith -> South point, solid
      ctx.setLineDash([]);
      // Every graduation gets its own value label (Gilles, 2026-10-02:
      // "chaque graduation doit porter un libellé de valeur"), the
      // meridian included - re-walk just its North-point-to-zenith half
      // (cheap, ARC_SAMPLES points) purely to find its own anchor. Drops
      // the last sample (alt=90, the zenith) the same way the regular
      // az-line branch below does - see its own comment on why.
      const northPts = [];
      for (let i = 0; i <= ARC_SAMPLES; i++) northPts.push(toScreen(horizontalToVector(0, (90 * i) / ARC_SAMPLES)));
      const northAnchor = pickOrderedLabelAnchor(northPts.slice(0, -1), w, h, labelMargin);
      if (northAnchor) labelCandidates.push({ anchor: northAnchor, text: fmtDegLabel(0), major: true });
    }

    // Ecliptic: the Sun's own apparent yearly path, a single fixed great
    // circle (eclipticToEquatorial()'s own doc comment - date-independent,
    // fed through the regular J2000 project() pipeline like any other
    // static reference line) - Gilles, 2026-10-01: "ajoute le trait de
    // l'ecliptique en option". Dashed, same visual weight as
    // showTrueHorizon's own line above, not the grids' major/minor
    // thickness convention (this is one single reference circle, not a
    // graduated grid - no per-line labels either, for the same reason).
    if (this.showEcliptic) {
      ctx.strokeStyle = fg.ecliptic;
      ctx.lineWidth = 1.3;
      ctx.setLineDash([6, 4]);
      ctx.beginPath();
      let started = false;
      for (let i = 0; i <= ARC_SAMPLES; i++) {
        const { ra, dec } = eclipticToEquatorial((360 * i) / ARC_SAMPLES);
        const p = project(ra, dec);
        if (!p.visible) { started = false; continue; }
        if (!started) { ctx.moveTo(p.x, p.y); started = true; } else { ctx.lineTo(p.x, p.y); }
      }
      ctx.stroke();
      ctx.setLineDash([]);
    }

    // Azimuthal grid: vertical circles through the zenith (constant
    // azimuth) and circles parallel to the horizon (constant altitude),
    // native to the observer's own horizontal frame. Each azimuth value
    // and its antipode (az/az+180) together trace one full great circle
    // through the zenith - same as two opposite lines of longitude through
    // both poles - so only half the compass (0-180) needs enumerating.
    // az=0 is the local meridian itself, handled above by its own toggle
    // regardless of whether the rest of this grid is even on - skipped
    // here so it's never drawn twice when both are. Every other azimuth/
    // altitude line is a plain arc, styled only by major/minor. Altitude
    // lines skip 0 (that's showTrueHorizon's own line, with its own
    // ground-mask semantics, not duplicated here), and neither system
    // draws below the horizon (alt<0) - a "look at the sky" grid, not a
    // full free-floating sphere one.
    if (this.showAzimuthalGrid) {
      const azMinor = pickGradStepDeg(360, this.zoom), azMajor = pickMajorStepDeg(azMinor);
      const altMinor = pickGradStepDeg(90, this.zoom), altMajor = pickMajorStepDeg(altMinor);
      ctx.fillStyle = fg.grad;
      ctx.font = uiFont(11);
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";

      for (let az = 0; az < 180; az += azMinor) {
        if (az === 0) continue; // the meridian - see its own toggle/block above
        const major = isMajorLine(az, azMajor);
        ctx.strokeStyle = fg.azimuthal;
        ctx.lineWidth = major ? 1.3 : 0.5;
        ctx.globalAlpha = major ? 1 : 0.55;
        for (const azz of [az, az + 180]) {
          const pts = [];
          for (let i = 0; i <= ARC_SAMPLES; i++) pts.push(toScreen(horizontalToVector(azz, (90 * i) / ARC_SAMPLES)));
          strokePolyline(ctx, pts, w, h, labelMargin);
          // Anchor picked from pts[0..-2], not strokePolyline()'s own
          // full-array anchor - pts's last sample is alt=90, the zenith,
          // a single point shared by every azimuth line (every vertical
          // circle passes through it). Left in, "bottom-most on-canvas"
          // could pick that shared point for several different azimuths
          // at once whenever it happens to be their own extremal one
          // (typically the "northern" ones, where the zenith's y is
          // larger than the arc's own near-horizon end) - caught by
          // dumping the actual drawn label positions, which showed many
          // different azimuths' labels landing on the exact same point
          // (Gilles, 2026-10-02: "regroupent en haut, horizontal").
          const anchor = pickOrderedLabelAnchor(pts.slice(0, -1), w, h, labelMargin);
          if (anchor) labelCandidates.push({ anchor, text: fmtDegLabel(azz), major });
        }
      }
      for (let alt = altMinor; alt < 90; alt += altMinor) {
        const major = isMajorLine(alt, altMajor);
        ctx.strokeStyle = fg.azimuthal;
        ctx.lineWidth = major ? 1.3 : 0.5;
        ctx.globalAlpha = major ? 1 : 0.55;
        const pts = [];
        const CIRCLE_SAMPLES = 96;
        for (let i = 0; i <= CIRCLE_SAMPLES; i++) pts.push(toScreen(horizontalToVector((360 * i) / CIRCLE_SAMPLES, alt)));
        const anchor = strokePolyline(ctx, pts, w, h, labelMargin);
        if (anchor) labelCandidates.push({ anchor, text: fmtSignedDegLabel(alt), major });
      }
      ctx.globalAlpha = 1;
    }

    if (labelCandidates.length) {
      ctx.fillStyle = fg.grad;
      ctx.font = uiFont(11);
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      placeDeclutteredLabels(ctx, labelCandidates, [], 11 * labelScale, labelOffsetPx);
    }

    // Cardinal points. Projected through the same rotation as everything
    // else, so they move/disappear with the pan like any other sky feature.
    if (this.showCardinals) {
      ctx.fillStyle = fg.cardinal;
      ctx.font = uiFont(12);
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      for (const [az, label] of [[0, "N"], [90, "E"], [180, "S"], [270, "O"]]) {
        const p = toScreen(horizontalToVector(az, 0));
        if (p.visible) ctx.fillText(label, p.x, p.y);
      }
    }

    // Milky Way outline (Gilles, 2026-10-01: "ajoute son affichage en
    // optionnel dans les settings du module", then "tu peux griser
    // legerement l'interieur de ces contours") - contour stroked plus a
    // light fill, one path per polygon covering every one of its rings
    // (sky-catalog.js's own milkyWayFromGeoJson doc comment - ring[0] is
    // the outer boundary, the rest are holes e.g. the Coalsack). Drawn
    // before constellations/stars, as the diffuse background band it
    // represents.
    //
    // Several earlier approaches here all drew phantom straight lines
    // somewhere (Gilles, with real screenshots, circled them in red
    // twice): each one closed a dome-edge-clipped "visible run" of points
    // onto itself with a straight line, which is only geometrically valid
    // for a small, compact run (a hole like the Coalsack) - the band's own
    // big outer boundary, once cut by the dome edge, can leave a run
    // spanning a huge arc, and a straight line across that is exactly the
    // fake edge in the screenshots. A chord-length threshold (skip filling
    // runs with a long closing chord) fixed the phantom lines but then
    // left real gaps along the band's own outermost layer - the actual
    // fix is a real clip, not a guess about which runs are "safe" to
    // close: lib/sphere-clip.js (ported from d3-geo's own clipping
    // pipeline, see its own header for why a port rather than another
    // hand-rolled attempt) clips each polygon to the visible hemisphere
    // properly, returning already-closed rings (dome-edge arcs included as
    // real points) with the source GeoJSON's own winding preserved - no
    // closing-chord guesswork, no evenodd workaround, holes just read as
    // holes via the canvas's own default ("nonzero") fill rule.
    if (this.showMilkyWay) {
      ctx.strokeStyle = fg.milkyway;
      ctx.fillStyle = fg.milkywayFill;
      ctx.lineWidth = 1;
      // Each point's own view-frame unit vector (post-rotation, pre-
      // projection) - sphere-clip.js's own input convention, matching
      // vectorToScreen's "visible iff v.z>=0" exactly (see its doc
      // comment), computed the same way project() does internally.
      const toViewVector = (raDeg, decDeg) => {
        const { azimuth, altitude } = equatorialToHorizontal(raDeg, decDeg, this.observer, date, eqjHorRotation);
        return rotateVector(this.rotation, horizontalToVector(azimuth, altitude));
      };
      // A polygon with a ring that wraps all the way around in RA (e.g.
      // the outermost Milky Way feature's own outer boundary) can come
      // back from clipPolygonToHemisphere() fully INVERTED - the whole
      // dome filled instead of just the real band, or vice versa -
      // depending on the current view rotation. Confirmed numerically
      // (isolated single rings always clip correctly regardless of
      // rotation; this specific multi-wraparound-ring combination flips
      // cleanly between "exactly right" and "exactly the complement",
      // never something in between, for roughly half of all view
      // rotations). Rather than chase the exact cause inside the ported
      // d3-geo code, self-correct per polygon per frame: check whether
      // the view's own centre (always trivially visible, screen offset
      // (0,0)) is really inside this polygon via an INDEPENDENT check
      // worked directly in ra/dec (polygonContainsLonLat, no view-rotation
      // embedding involved, so it can't share the same flip), and re-clip
      // with every ring reversed if the two disagree. Verified against
      // this same independent reference across many view rotations: 100%
      // agreement, 0% over/under-fill, both with and without the flip
      // triggering.
      const fixedCenter = rotateVector(conjugate(this.rotation), { x: 0, y: 0, z: 1 });
      const { azimuth: centerAz, altitude: centerAlt } = vectorToHorizontal(fixedCenter);
      const { ra: centerRaDeg, dec: centerDecDeg } = horizontalToEquatorial(((centerAz % 360) + 360) % 360, centerAlt, this.observer, date);
      for (const polygon of this.catalog.milkyWay) {
        const rings = polygon.map((ring) => ring.map((pt) => toViewVector(pt.ra, pt.dec)));
        let clipped = clipPolygonToHemisphere(rings);
        const renderedCenterInside = pointInViewRings(clipped, 0, 0);
        const trueCenterInside = polygonContainsLonLat(polygon, centerRaDeg, centerDecDeg);
        if (renderedCenterInside !== trueCenterInside) {
          const reversedRings = polygon.map((ring) => [...ring].reverse().map((pt) => toViewVector(pt.ra, pt.dec)));
          clipped = clipPolygonToHemisphere(reversedRings);
        }
        if (clipped.length === 0) continue;

        ctx.beginPath();
        for (const ring of clipped) {
          const p0 = vectorToScreen(ring[0], domeRadius, this.projection);
          ctx.moveTo(cx + p0.x, cy + p0.y);
          for (let i = 1; i < ring.length; i++) {
            const p = vectorToScreen(ring[i], domeRadius, this.projection);
            ctx.lineTo(cx + p.x, cy + p.y);
          }
          ctx.closePath();
        }
        ctx.fill();
        ctx.stroke();
      }
    }

    // Constellation lines.
    if (this.showConstellations) {
      ctx.strokeStyle = fg.constellation;
      ctx.lineWidth = 1;
      for (const [a, b] of this.catalog.constellationLines) {
        const pa = project(a.ra, a.dec), pb = project(b.ra, b.dec);
        if (!pa.visible && !pb.visible) continue;
        ctx.beginPath();
        ctx.moveTo(pa.x, pa.y);
        ctx.lineTo(pb.x, pb.y);
        ctx.stroke();
      }
    }

    // Collected across stars/messier/planets below instead of drawn
    // immediately, then sorted brightest-first and decluttered in one
    // shared pass once every marker is placed (right after the planets
    // loop) - same reasoning as placeDeclutteredLabels() above for the
    // grid's own labels: drawing each layer's labels independently is
    // exactly what produces overlapping, illegible text at high object
    // density. The brighter object keeps its label; a fainter one whose
    // label would overlap an already-placed one just goes label-less -
    // its marker (dot/ellipse) is still drawn either way.
    const objectLabelCandidates = [];

    // Stars. Day mode keeps its own fixed, stricter cutoff (only the
    // handful bright enough to plausibly still show up against a lit sky -
    // rough, not a real extinction model, see the dayMode comment above
    // render()'s own fillRect); otherwise the limit tracks zoom (Gilles,
    // 2026-10-03: "a niveau de zoom faible c'est tout a fait inutile
    // d'afficher toutes les etoiles, ca fait un gros nuage de points
    // illisible et ca ralentit l'affichage" - see starMagnitudeLimit()'s
    // own doc comment). Checked BEFORE project() (the expensive part, one
    // equatorial->horizontal rotation per star), not just before drawing -
    // the whole point is to also skip the work, not only the pixels, once
    // the "full" ~118k-star depth is loaded at a wide-open, dezoomed view.
    const starMagLimit = this.dayMode ? 0 : starMagnitudeLimit(this.zoom, ZOOM_MIN);
    ctx.fillStyle = fg.star;
    // Gilles, 2026-10-03: "ajoute le noms des objets connus (etoiles,
    // messier)" - only stars with a known proper name (sky-catalog.js's
    // own starsFromGeoJson() doc comment: most have none, `name` stays
    // undefined for those) get a label - not a magnitude cutoff of their
    // own, just whatever's already passing starMagLimit above.
    for (const s of this.catalog.stars) {
      if (s.mag > starMagLimit) continue;
      const p = project(s.ra, s.dec);
      if (!p.visible) continue;
      // Fixed screen-space size, magnitude only - no zoom scaling. Stars
      // are unresolved point sources: zooming in spreads them apart, it
      // doesn't make a real star's disk bigger. The old `* Math.sqrt(zoom)`
      // factor was tuned back when ZOOM_MAX was 6 (sqrt(6)=~2.4, radius up
      // to ~7.8px) and never revisited through the later 6->20->100->200
      // bumps, so it quietly grew to ~45px at max zoom - Gilles, 2026-10-0X:
      // "a fort zoom les ronds des etoiles sont beaucoup trop gros ...
      // (ou) leur laisser une taille fixe, relative a leur magnitude".
      const r = magnitudeToRadius(s.mag);
      ctx.beginPath();
      ctx.arc(p.x, p.y, r, 0, 2 * Math.PI);
      ctx.fill();
      if (this.showNames && s.name) objectLabelCandidates.push({ x: p.x + r + 3 * labelScale, y: p.y, text: s.name, mag: s.mag, fontPx: 11, color: fg.star });
    }

    // Messier objects: real angular size when the catalog has it (Gilles,
    // 2026-10-01: "est-ce que tu as une taille et une orientation ? si oui
    // essaie d'en tenir compte, la on a que des petits cercles tous de la
    // meme taille") - sizeWDeg/sizeHDeg from sky-catalog.js's own
    // parseMessierDim(), real position angle (paDeg, the 40/110 objects
    // that have one - mostly galaxies, see celestial-data/README.md) from
    // celestial-data/messier-orientation.json, fetched separately after
    // Gilles, seeing M31 rendered axis-aligned: "elle n'a pas du tout
    // cette orientation" (messier.json itself has no orientation field at
    // all - see sky-catalog.js's own messierFromGeoJson() doc comment).
    // Both size AND rotation are measured/derived directly on screen -
    // project() a small RA/Dec offset the same way as the object itself,
    // rather than a fixed px-per-degree constant - so they stay correct at
    // any zoom/projection/pan. Fine as a simple RA-offset/cos(dec)
    // approximation (not full gnomonic) for objects this small - the
    // largest, M31, is still only ~3 degrees. Falls back to a plain circle
    // for the couple of entries with no `dim` data, and to the previous
    // RA/Dec-axis-aligned ellipse for the (majority of) objects with a
    // size but no known paDeg.
    if (this.showMessier) {
      ctx.strokeStyle = fg.messier;
      ctx.fillStyle = fg.messier;
      ctx.lineWidth = 1;
      // Gilles, 2026-10-03: "ajoute le noms des objets connus (etoiles,
      // messier)" - the catalog designation (sky-catalog.js's own
      // messierFromGeoJson(): f.properties.name, e.g. "M31"), always
      // present (unlike stars' proper names), not the longer `alt` common
      // name - shorter, and consistent with how every other chart labels
      // these.
      for (const m of this.catalog.messier) {
        const p = project(m.ra, m.dec);
        if (!p.visible) continue;
        let rx = 3.5, ry = 3.5, rotation = 0;
        if (m.sizeWDeg > 0 && m.sizeHDeg > 0) {
          const cosDec = Math.cos((m.dec * Math.PI) / 180) || 1;
          const east = project(m.ra + (m.sizeWDeg / 2) / cosDec, m.dec);
          const north = project(m.ra, m.dec + m.sizeHDeg / 2);
          const eastLen = Math.hypot(east.x - p.x, east.y - p.y);
          const northLen = Math.hypot(north.x - p.x, north.y - p.y);
          if (east.visible && north.visible && m.paDeg != null && eastLen > 0 && northLen > 0) {
            // Real major-axis position angle (OpenNGC's own "Major axis
            // position angle, North Eastwards" - the standard IAU
            // convention): the major axis (sizeWDeg) points paDeg degrees
            // from this object's own on-screen North, turning toward its
            // own on-screen East - not assumed to be any particular screen
            // direction, so this comes out correct regardless of pan or
            // which way this dome view happens to mirror East. The North/
            // East DIRECTIONS themselves come from a separate, small fixed
            // offset (MESSIER_DIR_EPS_DEG), not east/north above - using
            // the real (possibly large, e.g. M31 is over 3 degrees across)
            // sizing offsets directly as a direction basis would add their
            // own extra error on top of the one below for no benefit; a
            // small, fixed offset keeps that part clean regardless of the
            // object's own size (same reasoning as sensorFovCorners()'s own
            // numerically-derived tangent vectors).
            //
            // Known remaining limitation, inherent to this 2D screen-space
            // approach (not something MESSIER_DIR_EPS_DEG fixes): this
            // dome's default orthographic projection is only locally
            // angle-preserving AT the zenith, increasingly less so toward
            // the horizon - checked directly, the effective North/East
            // basis is measurably non-orthogonal there (~20 degrees off at
            // 9 degrees altitude, ~3 degrees off at 69 degrees). Negligible
            // for objects reasonably high in the sky (where anyone would
            // actually be observing them - extinction alone rules out real
            // work near 9 degrees altitude), same "good enough at realistic
            // conditions" tradeoff as sensorFovCorners()'s own wide-FOV
            // distortion note. A fully correct fix would build the ellipse
            // boundary in a real 3D tangent-plane basis and project each
            // point individually (sensorFovCorners()'s own approach) rather
            // than one 2D rotation - not done here for what is, unlike the
            // sensor FOV frame, a decorative catalog overlay.
            const eastDir = project(m.ra + MESSIER_DIR_EPS_DEG / cosDec, m.dec);
            const northDir = project(m.ra, m.dec + MESSIER_DIR_EPS_DEG);
            const eastDirLen = Math.hypot(eastDir.x - p.x, eastDir.y - p.y) || 1;
            const northDirLen = Math.hypot(northDir.x - p.x, northDir.y - p.y) || 1;
            const nUnit = { x: (northDir.x - p.x) / northDirLen, y: (northDir.y - p.y) / northDirLen };
            const eUnit = { x: (eastDir.x - p.x) / eastDirLen, y: (eastDir.y - p.y) / eastDirLen };
            const theta = (m.paDeg * Math.PI) / 180;
            const majorDirX = Math.cos(theta) * nUnit.x + Math.sin(theta) * eUnit.x;
            const majorDirY = Math.cos(theta) * nUnit.y + Math.sin(theta) * eUnit.y;
            rotation = Math.atan2(majorDirY, majorDirX);
            // Local px-per-degree scale, averaged from the (large, real-
            // size) east/north offsets - separate concern from direction
            // above, and much less sensitive to the same curvature effect
            // (a magnitude, not an angle-between-two-vectors).
            const scale = (eastLen / (m.sizeWDeg / 2) + northLen / (m.sizeHDeg / 2)) / 2;
            rx = Math.max(3, (m.sizeWDeg / 2) * scale);
            ry = Math.max(3, (m.sizeHDeg / 2) * scale);
          } else if (east.visible && north.visible) {
            rx = Math.max(3, eastLen);
            ry = Math.max(3, northLen);
            rotation = Math.atan2(east.y - p.y, east.x - p.x);
          }
        }
        ctx.beginPath();
        ctx.ellipse(p.x, p.y, rx, ry, rotation, 0, 2 * Math.PI);
        ctx.stroke();
        if (this.showNames && m.name) objectLabelCandidates.push({ x: p.x + rx + 3 * labelScale, y: p.y, text: m.name, mag: m.mag ?? 99, fontPx: 11, color: fg.messier });
      }
    }

    // Telescope position (orange) + sensor field of view (red frame) -
    // Gilles, 2026-10-03: "affiche la position du telescope (repere
    // orange) et le champ du capteur (cadre rouge)". Own of-date
    // conversion (mountRaDeg/mountDecDeg aren't J2000 - see
    // equatorialOfDateToHorizontal()'s own doc comment), not project()
    // (which is exactly the catalog's own equatorialToHorizontal
    // pipeline, J2000-only). Colours are fixed regardless of dayMode/
    // lightUI, same reasoning as the PLANETS palette above: both already
    // saturated/high-contrast enough to read on either background.
    if ((this.showMountPosition || this.showSensorFov) && this.mountRaDeg !== null && this.mountDecDeg !== null) {
      const mountProject = (raDeg, decDeg) => {
        const { azimuth, altitude } = equatorialOfDateToHorizontal(raDeg, decDeg, this.observer, date);
        return toScreen(horizontalToVector(azimuth, altitude));
      };
      const center = mountProject(this.mountRaDeg, this.mountDecDeg);
      if (center.visible) {
        if (this.showSensorFov && this.sensorFovWidthDeg > 0 && this.sensorFovHeightDeg > 0) {
          // Genuine gnomonic (tangent-plane/rectilinear) rectangle, plus
          // the last plate solve's own orientation - see
          // sensorFovCorners()'s own doc comment for why (Gilles,
          // 2026-10-0X, after an earlier RA/Dec-coordinate-offset version
          // both ignored orientation and visibly turned into a
          // parallelogram near a pole: "1- on ne tient pas compte de
          // l'orientation ... 2- proche des poles elle suit les axes et
          // se transforme peu a peu en parallelogramme").
          const corners = sensorFovCorners(
            this.mountRaDeg, this.mountDecDeg,
            this.sensorFovWidthDeg, this.sensorFovHeightDeg,
            this.sensorOrientationDeg, this.observer, date,
          ).map((h) => toScreen(horizontalToVector(h.azimuth, h.altitude)));
          if (corners.every((c) => c.visible)) {
            // The actual captured image, warped into the frame (Gilles,
            // 2026-10-01: "dans le cadre du capteur de la camera essaie
            // de m'afficher l'image prise", "toujours en optionnel") -
            // drawn first, so the frame outline/up-marker below stay
            // legible on top of it. A single affine transform (3-point
            // correspondence: image top-left/top-right/bottom-left ->
            // corners[0]/[1]/[3]) rather than a true 4-point perspective
            // warp - exact for a parallelogram, and this quad is one to
            // within the same negligible wide-FOV gnomonic distortion
            // already established as irrelevant at realistic deep-sky FOV
            // sizes (sensorFovCorners()'s own doc comment). Clipped to
            // the TRUE 4 corners (not just the parallelogram implied by 3
            // of them) so any tiny divergence at the unused 4th corner
            // never bleeds outside the frame.
            //
            // The exact corner pairing below has moved twice against real
            // solves, both Gilles, 2026-10-03: first "l'image est en
            // miroir comparee a Kstars" (left/right swapped from an
            // earlier, unverified version), then "fais faire 180 degres a
            // l'image (pas au marquage)" (every index +2 from the
            // mirror-only version - the frame/up-marker below, which
            // don't depend on this mapping, were deliberately left
            // alone).
            if (this.showSensorImage && this._sensorImageEl) {
              const img = this._sensorImageEl;
              const iw = img.naturalWidth || img.width, ih = img.naturalHeight || img.height;
              if (iw > 0 && ih > 0) {
                ctx.save();
                ctx.beginPath();
                ctx.moveTo(corners[0].x, corners[0].y);
                for (let i = 1; i < corners.length; i++) ctx.lineTo(corners[i].x, corners[i].y);
                ctx.closePath();
                ctx.clip();
                // +2 on every corner index from the mirror-only mapping
                // above (0<->2, 1<->3) - a clean 180deg rotation of the
                // IMAGE CONTENT within the frame, leaving the frame/up-
                // marker untouched - Gilles, 2026-10-03: "fais faire 180
                // degres a l'image (pas au marquage)".
                //
                // Issue #296 - that tuning assumed one fixed parity (this
                // camera's own, at the time). sensorFlipped (StellarSolver's
                // actual measured parity for THIS image) can now disagree -
                // a different OTA/camera, a meridian flip, or any file
                // loaded via fileselect (#297) - so base/horizontal-basis
                // swap to corners[1] (mirrors the image content only,
                // frame/up-marker again untouched) whenever it does.
                const base = this.sensorFlipped ? corners[1] : corners[0];
                const right = this.sensorFlipped ? corners[0] : corners[1];
                const below = this.sensorFlipped ? corners[2] : corners[3];
                const a = (right.x - base.x) / iw, b = (right.y - base.y) / iw;
                const c = (below.x - base.x) / ih, d = (below.y - base.y) / ih;
                ctx.transform(a, b, c, d, base.x, base.y);
                ctx.drawImage(img, 0, 0, iw, ih);
                ctx.restore();
              }
            }

            ctx.strokeStyle = "#e53935";
            ctx.lineWidth = 1.5;
            ctx.beginPath();
            ctx.moveTo(corners[0].x, corners[0].y);
            for (let i = 1; i < corners.length; i++) ctx.lineTo(corners[i].x, corners[i].y);
            ctx.closePath();
            ctx.stroke();

            // Small filled triangle at the middle of the top edge - a
            // visible "this way up" marker for the solved image
            // orientation, so its effect is readable at a glance instead
            // of only inferable from the rectangle's own rotation.
            // corners[0]/[1] (sensorFovCorners()'s own sy=-1 side), NOT
            // [2]/[3] (sy=+1) - Gilles, 2026-10-03, after seeing it on the
            // wrong edge: "la fleche ... est du mauvais cote, mets-la sur
            // l'autre cote".
            const topMidX = (corners[0].x + corners[1].x) / 2;
            const topMidY = (corners[0].y + corners[1].y) / 2;
            let dx = topMidX - center.x, dy = topMidY - center.y;
            const dlen = Math.hypot(dx, dy) || 1;
            dx /= dlen; dy /= dlen;
            const perpX = -dy, perpY = dx;
            const TIP_LEN = 12, BASE_HALF = 6;
            const tipX = topMidX + dx * TIP_LEN, tipY = topMidY + dy * TIP_LEN;
            ctx.fillStyle = "#e53935";
            ctx.beginPath();
            ctx.moveTo(tipX, tipY);
            ctx.lineTo(topMidX + perpX * BASE_HALF, topMidY + perpY * BASE_HALF);
            ctx.lineTo(topMidX - perpX * BASE_HALF, topMidY - perpY * BASE_HALF);
            ctx.closePath();
            ctx.fill();
          }
        }
        if (this.showMountPosition) {
          // A simple reticle (circle + full crosshair) rather than a
          // filled dot - shouldn't read as "just another star" at a
          // glance.
          const R = 8;
          ctx.strokeStyle = "#ff9800";
          ctx.lineWidth = 1.5;
          ctx.beginPath();
          ctx.arc(center.x, center.y, R, 0, 2 * Math.PI);
          ctx.moveTo(center.x - R, center.y);
          ctx.lineTo(center.x + R, center.y);
          ctx.moveTo(center.x, center.y - R);
          ctx.lineTo(center.x, center.y + R);
          ctx.stroke();
        }
      }
    }

    // Framing preview: the same sensor rectangle as above, but centred on
    // the current VIEW instead of the mount's own live position - lets a
    // user pan/zoom the dome to wherever they're considering slewing next
    // and see how it would frame, without actually moving anything. Same
    // showSensorFov toggle (no separate setting), drawn in orange (same
    // hue as the mount reticle above, but this one tracks the view, not
    // the telescope) so the two are never mistaken for each other.
    //
    // Orientation caveat: there is no live rotator feedback, so this
    // reuses sensorOrientationDeg - the last successful plate SOLVE's own
    // orientation, wherever in the sky that solve actually happened. For
    // an equatorial mount that stays correct anywhere on the SAME side of
    // the meridian as that solve, but a meridian flip (or this preview
    // simply pointing at the opposite side of the sky from where the
    // mount currently is) rotates the real framing by 180deg with nothing
    // here to detect or correct it - same underlying gap as the mount's
    // own frame above (no pier-side data available at all yet, see
    // notes/NOTES-frontend-ostcore-planetarium.md).
    if (this.showSensorFov && this.sensorFovWidthDeg > 0 && this.sensorFovHeightDeg > 0) {
      const viewCenterHoriz = vectorToHorizontal(rotateVector(conjugate(this.rotation), { x: 0, y: 0, z: 1 }));
      const { ra: viewCenterRaDeg, dec: viewCenterDecDeg } = horizontalOfDateToEquatorial(
        ((viewCenterHoriz.azimuth % 360) + 360) % 360, viewCenterHoriz.altitude, this.observer, date,
      );
      const cols = Math.max(1, this.mosaicCols || 1), rows = Math.max(1, this.mosaicRows || 1);
      const overlapFraction = Math.max(0, Math.min(0.9, (this.mosaicOverlapPercent || 0) / 100));
      ctx.strokeStyle = "#ff9800";
      ctx.lineWidth = 1.5;
      // Every tile shares the same single grid, itself centred as a WHOLE
      // on the view (Gilles, 2026-10-21: "le centrage du motif affiche
      // doit toujours correspondre au centre de l'affichage") -
      // sensorMosaicTileCorners()'s own cols/rows centring does that, 1x1
      // degenerating to exactly the single-frame case this replaced.
      for (let row = 0; row < rows; row++) {
        for (let col = 0; col < cols; col++) {
          const tileCorners = sensorMosaicTileCorners(
            viewCenterRaDeg, viewCenterDecDeg,
            this.sensorFovWidthDeg, this.sensorFovHeightDeg,
            this.sensorOrientationDeg, cols, rows, col, row, overlapFraction,
            this.observer, date,
          ).map((h) => toScreen(horizontalToVector(h.azimuth, h.altitude)));
          if (!tileCorners.every((c) => c.visible)) continue;
          ctx.beginPath();
          ctx.moveTo(tileCorners[0].x, tileCorners[0].y);
          for (let i = 1; i < tileCorners.length; i++) ctx.lineTo(tileCorners[i].x, tileCorners[i].y);
          ctx.closePath();
          ctx.stroke();

          // Tile label ("L<row>C<col>", 1-indexed) - same hue as the tile
          // outline but lighter (lower alpha), sized off the tile's own
          // rendered height so it scales with zoom like the outline does.
          // Skipped for a plain 1x1 mosaic - "L1C1" on the one and only
          // frame has nothing to disambiguate.
          if (rows === 1 && cols === 1) continue;
          const tileCx = (tileCorners[0].x + tileCorners[1].x + tileCorners[2].x + tileCorners[3].x) / 4;
          const tileCy = (tileCorners[0].y + tileCorners[1].y + tileCorners[2].y + tileCorners[3].y) / 4;
          const tileTopMidX = (tileCorners[0].x + tileCorners[1].x) / 2;
          const tileTopMidY = (tileCorners[0].y + tileCorners[1].y) / 2;
          const tileBotMidX = (tileCorners[2].x + tileCorners[3].x) / 2;
          const tileBotMidY = (tileCorners[2].y + tileCorners[3].y) / 2;
          const tileHeightPx = Math.hypot(tileBotMidX - tileTopMidX, tileBotMidY - tileTopMidY);
          const labelFontPx = tileHeightPx * (1 / 3);
          if (labelFontPx > 2) {
            ctx.save();
            ctx.fillStyle = "rgba(255, 152, 0, 0.55)";
            ctx.font = `${labelFontPx}px sans-serif`;
            ctx.textAlign = "center";
            ctx.textBaseline = "middle";
            ctx.fillText(`L${row + 1}C${col + 1}`, tileCx, tileCy);
            ctx.restore();
          }
        }
      }

      // "This way up" marker, drawn once for the whole grid (every tile
      // shares the same orientation) rather than once per tile - doubly
      // useful given the orientation caveat above, so the assumption being
      // made is at least visible at a glance. Based on the single centred
      // frame regardless of grid size, same marker geometry the mount's
      // own frame above uses.
      const markerCorners = sensorFovCorners(
        viewCenterRaDeg, viewCenterDecDeg,
        this.sensorFovWidthDeg, this.sensorFovHeightDeg,
        this.sensorOrientationDeg, this.observer, date,
      ).map((h) => toScreen(horizontalToVector(h.azimuth, h.altitude)));
      if (markerCorners.every((c) => c.visible)) {
        const topMidX = (markerCorners[0].x + markerCorners[1].x) / 2;
        const topMidY = (markerCorners[0].y + markerCorners[1].y) / 2;
        let dx = topMidX - cx, dy = topMidY - cy;
        const dlen = Math.hypot(dx, dy) || 1;
        dx /= dlen; dy /= dlen;
        const perpX = -dy, perpY = dx;
        const TIP_LEN = 12, BASE_HALF = 6;
        const tipX = topMidX + dx * TIP_LEN, tipY = topMidY + dy * TIP_LEN;
        ctx.fillStyle = "#ff9800";
        ctx.beginPath();
        ctx.moveTo(tipX, tipY);
        ctx.lineTo(topMidX + perpX * BASE_HALF, topMidY + perpY * BASE_HALF);
        ctx.lineTo(topMidX - perpX * BASE_HALF, topMidY - perpY * BASE_HALF);
        ctx.closePath();
        ctx.fill();
      }
    }

    // Sun/Moon/planets - live position for `date`, not from any static file
    // (a fixed file would drift the instant the displayed time isn't "now").
    // Gated on showPlanets (Gilles, 2026-10-06: previously drawn
    // unconditionally, no toggle existed at all).
    if (this.showPlanets) {
      for (const p of PLANETS) {
        const equ = Equator(p.body, date, this.observer, true, true);
        const h = Horizon(date, this.observer, equ.ra, equ.dec, "normal");
        const scr = toScreen(horizontalToVector(h.azimuth, h.altitude));
        if (!scr.visible) continue;
        const illum = Illumination(p.body, date);
        let radiusPx;
        if (p.body === Body.Sun || p.body === Body.Moon) {
          // Real angular diameter (varies with actual Earth-Sun/Earth-Moon
          // distance - a genuine "supermoon" is visibly bigger here too, not
          // just brighter) - measured directly on screen (offset the
          // altitude by half the angular diameter and project it, same
          // "offset + project()" technique as the Messier ellipses' own
          // radii) rather than a fixed px-per-degree constant, so it stays
          // correct at any zoom/projection. Floored at 5px (bigger than
          // magnitudeToRadius()'s own 3.2px ceiling for stars/planets, so
          // the Sun/Moon read as clearly bigger than anything else even
          // dezoomed) - the REAL angular size only exceeds that floor once
          // zoomed in a fair amount (whole-dome view: ~0.5deg is only ~1-2px
          // no matter how the Earth-Moon distance varies), which is also
          // exactly the regime where seeing it actually vary starts to
          // matter (e.g. examining the Moon up close).
          const radiusKm = p.body === Body.Sun ? SUN_RADIUS_KM : MOON_RADIUS_KM;
          const angularDiameterDeg = (2 * Math.atan(radiusKm / (illum.geo_dist * AU_KM)) * 180) / Math.PI;
          const edge = toScreen(horizontalToVector(h.azimuth, h.altitude + angularDiameterDeg / 2));
          radiusPx = edge.visible ? Math.max(5, Math.hypot(edge.x - scr.x, edge.y - scr.y)) : magnitudeToRadius(illum.mag);
        } else {
          // The five naked-eye planets: real angular size (at most ~1
          // arcminute for Venus) is too small to matter at this scale - only
          // brightness does, and it genuinely varies a lot (e.g. Venus
          // ranges roughly mag -4.9 to -3.8). Same star scale (magnitudeToRadius)
          // so a dim Mars/Mercury doesn't outsize a bright Venus/Jupiter.
          radiusPx = magnitudeToRadius(illum.mag);
        }
        ctx.fillStyle = p.color;
        ctx.beginPath();
        ctx.arc(scr.x, scr.y, radiusPx, 0, 2 * Math.PI);
        ctx.fill();
        // Unconditional (not gated on showNames, unlike stars/messier
        // above) - there are at most 7 of these, always worth naming.
        objectLabelCandidates.push({ x: scr.x + radiusPx + 3 * labelScale, y: scr.y, text: p.label, mag: illum.mag, fontPx: 10, color: p.color });
      }
    }

    // Declutter pass: brightest (lowest mag) first, real measureText()-
    // based bounding boxes (labels vary a lot in length - "M" vs
    // "Andromeda Galaxy"), later/fainter candidates simply skipped on any
    // overlap rather than drawn on top of an already-placed label.
    if (objectLabelCandidates.length) {
      objectLabelCandidates.sort((a, b) => a.mag - b.mag);
      const placedBoxes = [];
      const padX = 3, padY = 2;
      ctx.textAlign = "left";
      ctx.textBaseline = "middle";
      for (const c of objectLabelCandidates) {
        ctx.font = uiFont(c.fontPx);
        const textWidth = ctx.measureText(c.text).width;
        const halfH = (c.fontPx * labelScale) / 2;
        const box = { left: c.x - padX, right: c.x + textWidth + padX, top: c.y - halfH - padY, bottom: c.y + halfH + padY };
        const overlaps = placedBoxes.some((b) => box.left < b.right && box.right > b.left && box.top < b.bottom && box.bottom > b.top);
        if (overlaps) continue;
        placedBoxes.push(box);
        ctx.fillStyle = c.color;
        ctx.fillText(c.text, c.x, c.y);
      }
    }

    if (groundClipActive) ctx.restore(); // matches the ctx.save() in the ground-mask block above

    // Ground-branch deferred paint - see groundPolyToPaint's own assignment
    // above for why this happens here (after every star/grid-line/label
    // draw call above) instead of as an upfront clip.
    if (groundPolyToPaint) {
      ctx.fillStyle = fg.ground;
      ctx.beginPath();
      groundPolyToPaint.forEach((p, i) => {
        if (i === 0) ctx.moveTo(cx + p.x, cy + p.y); else ctx.lineTo(cx + p.x, cy + p.y);
      });
      ctx.closePath();
      ctx.fill();
    }

    // HiPS background sync (js/hips-background.js) - fires every render(),
    // not just showHips-gated, so Aladin is already caught up the instant
    // it's switched on rather than waiting for the next pan/zoom/30s
    // refresh. Center: the screen center's own pre-rotation vector is
    // always {0,0,1} (vectorToScreen(0,0,...) with no offset), "undone"
    // the same way _select() above turns an arbitrary tapped screen point
    // back into a fixed-frame vector. Field of view: solves
    // vectorToScreen()'s own r=R*sin(theta) (orthographic) / r=R*tan(theta/2)
    // (stereographic) for theta at the screen edge (r=edgePx) instead of
    // at a given point - capped at 90deg either way, since this engine
    // never shows more than one hemisphere (same "visible iff v.z>=0" rule
    // the ground mask/vectorToScreen itself already enforce).
    if (this.onViewChange) {
      const fixed = rotateVector(conjugate(this.rotation), { x: 0, y: 0, z: 1 });
      const { azimuth, altitude } = vectorToHorizontal(fixed);
      const { ra, dec } = horizontalToEquatorial(azimuth, altitude, this.observer, date);
      // Gilles, 2026-10-14, after the first pass: "l'echelle n'est pas
      // bonne, le HIPS est plus zoome 1.5x ou 2x environ" - lib/aladin.js's
      // own getFov() (grepped directly: `E = height/width * fov`) confirms
      // its `fov` parameter is specifically the WIDTH-axis angle, deriving
      // the height-axis one FROM it - not "whichever axis is smaller" like
      // domeRadius above (our OWN dome always touches the SHORTER screen
      // axis). On any non-square/landscape canvas those two differ by
      // exactly the aspect ratio, matching the reported 1.5-2x - fixed by
      // computing the angle at the WIDTH edge specifically for Aladin
      // (domeRadius itself, min(w,h)-based, still drives our OWN star
      // rendering elsewhere in this method, untouched).
      const hipsRatio = (w / 2) / domeRadius;
      const hipsFovDeg = 2 * Math.min(90, this.projection === "stereographic"
        ? (2 * Math.atan(hipsRatio) * 180) / Math.PI
        : (Math.asin(Math.min(1, hipsRatio)) * 180) / Math.PI);
      // Gilles, 2026-10-16: "lorsque je dezoome completement l'affichage du
      // hips reste etale sur tout l'ecran ... alors que la boule des
      // etoiles diminue encore bien" - once domeRadius drops below w/2
      // (hipsRatio > 1), hipsFovDeg above is pinned at its 180deg max (no
      // real angle solves "show more than a full hemisphere" for either
      // projection) - but Aladin's own rendered sky-disc still fills its
      // full-width div at that max fov, so it stops shrinking with our own
      // dome while domeRadius keeps getting smaller. hips-background.js's
      // CSS transform below makes up the rest of the shrink past that
      // point - 1 (no-op) while hipsRatio <= 1, matching "correct a partir
      // du moment ou la boule le rejoint sur les bords".
      const hipsScale = hipsRatio > 1 ? 1 / hipsRatio : 1;
      // Position angle of the North Celestial Pole as WE actually draw it
      // on screen (Gilles, 2026-10-13, after seeing the background drift
      // during a pan: "les mouvements sont inverses sur l'image de fond")
      // - found in lib/aladin.js itself (grepped the vendored bundle
      // directly, not left unimplemented like the first pass's doc
      // comment said - a real public method exists, aliased
      // setViewCenter2NorthPoleAngle, exactly "the angle between view
      // center and the North pole"). Computed the same way every other
      // screen position in this file already is - project the NCP's own
      // horizontal-of-date direction through the current rotation +
      // vectorToScreen, same projection/rotation the stars themselves go
      // through - then read its angle off from screen-up, CLOCKWISE
      // (atan2(x,-y): 0=up, 90=right, 180=down, 270/-90=left).
      //
      // Negated below: fetched Aladin's own JSDoc straight from its GitHub
      // source (github.com/cds-astro/aladin-lite, src/js/Aladin.js) rather
      // than keep guessing after Gilles reported "pas generalisable a tous
      // les endroits" following the first (un-negated) attempt - degrees,
      // "positive angles rotate the view in counter clockwise order (or
      // towards the east) ... the east lies in the left direction of the
      // view". Positive = NCP moving LEFT = counterclockwise - the exact
      // opposite rotational sense from this engine's own clockwise-from-up
      // measurement above, hence the sign flip. A pure sign error (as
      // opposed to a fixed offset) produces a positiondependent-looking
      // symptom - matches "pas generalisable" exactly, since negating an
      // angle shifts it by 2x itself, not a constant, in the wrong
      // direction.
      const ncpHor = equatorialToHorizontal(0, 90, this.observer, date);
      const ncpVec = rotateVector(this.rotation, horizontalToVector(ncpHor.azimuth, ncpHor.altitude));
      const ncpScreen = vectorToScreen(ncpVec, domeRadius, this.projection);
      const rotationDeg = -(Math.atan2(ncpScreen.x, -ncpScreen.y) * 180) / Math.PI;
      this.onViewChange({ ra, dec, fovDeg: hipsFovDeg, rotationDeg, scale: hipsScale, projection: this.projection });
    }
  }
}
