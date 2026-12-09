---
title: Finding stars and plate-solving
weight: 35
description: "findStars()/solveField(): SEP star extraction and astrometry via the solverhost child process"
---

Example module: [`hellosolver`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellosolver), built directly on top of [`helloindicapture`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/helloindicapture)'s own capture.

[Capturing an image]({{% relref "capture.en.md" %}}) noted that `ImgStats()` leaves `HFRavg`, `HFRavgDev` and `starsCount` at zero, and pointed to a module's own business logic for anything past raw pixel statistics. `IndiModule` now provides exactly that, generically: SEP star extraction and astrometry plate solving, each running in its own dedicated child process (`ostsolverhost`, one per module instance) so a slow or even crashing solve never blocks or takes down the module itself.

## Finding stars: `findStars()`

```cpp
bool started = findStars([this]()
{
    int profile = qBound(0, getInt("parameters", "sepprofile"), 7);
    return StellarSolver::getBuiltInProfiles()[profile];
});
```

`findStars()` snapshots the module's current frame (`currentImage()`) into `mAnalysisImage`, writes it to a transfer file, and hands the job to the child process. It returns `false` immediately, starting nothing, if there is no current frame — always check it, as `hellosolver` does to report "capture first" instead of silently doing nothing. The closure only has to return a `Parameters` (one of `StellarSolver::getBuiltInProfiles()`, or a hand-tuned one) — everything about talking to the child process itself is handled internally.

## Reading the result

```cpp
connect(this, &IndiModule::starsFound, this, &HelloSolver::onStarsFound);
connect(this, &IndiModule::starsFindFailed, this, &HelloSolver::onStarsFindFailed);
```

Connect once, in the constructor — not per call, `findStars()` re-emits these every time on its own. `starsFound()` always fires once the child's reply arrives, whether or not any star was actually found; `starsFindFailed()` fires alongside it only on a real failure (image load error, child timeout or crash), letting a handler that cares tell "the solver itself failed" apart from "this frame legitimately had no stars".

```cpp
void HelloSolver::onStarsFound()
{
    int count = _solver.stars.size();
    float hfr = _solver.HFRavg;
    // ...
}
```

The results themselves live in `_solver` (a `SolverResult`, with `stars`, `HFRavg`, `HFRavgDev`, and the optional per-zone HFR/shape arrays used by a zoned analysis) — read it from the handler, not before: it is only filled in once the signal fires.

{{% notice style="warning" title="mAnalysisImage, not currentImage()" %}}
By the time `starsFound()`/`fieldSolved()`/`fieldSolveFailed()` fires, the module's own `_image` may already have moved on to a newer frame — a fresh capture racing the solve, for instance. `mAnalysisImage` is the frame that was actually analyzed, snapshotted by `findStars()`/`solveField()` right before handing the job to the child process. Always read it, not `currentImage()`, from one of these handlers.
{{% /notice %}}

## Plate solving: `solveField()`

Same shape, a different job:

```cpp
bool started = solveField([this]()
{
    SolveFieldRequest req;
    req.indexFolders << "/usr/share/astrometry/";
    req.params = StellarSolver::getBuiltInProfiles()[0];
    return req;
});
```

```cpp
connect(this, &IndiModule::fieldSolved, this, &HelloSolver::onFieldSolved);
connect(this, &IndiModule::fieldSolveFailed, this, &HelloSolver::onFieldSolveFailed);
```

`SolveFieldRequest` carries more than a bare `Parameters`: `indexFolders` (astrometry.net index location — `/usr/share/astrometry/` on every supported distribution), and optional scale/position hints (`useScale`/`scaleLow`/`scaleHigh`, `usePosition`/`searchRaDeg`/`searchDecDeg`). `hellosolver` deliberately runs a blind solve (no hint at all) to stay independent of any particular optic/mount setup — a real module almost always has both available (see the core `Navigator`/`Polar` modules) and should pass them: a blind solve is considerably slower, and can fail where a hinted one would succeed.

On success, `fieldSolved()` fires and `_solver.solution` (a `FITSImage::Solution`) is filled in: `ra`/`dec` (in **degrees** — convert to hours if displaying alongside a mount's own RA, as `hellosolver` does), `orientation`, `pixscale`, `fieldWidth`/`fieldHeight`, and `parity` (mirrored vs. not, independent of orientation).

## Feeding the result back into the image

`OST::ImgData` (the type behind `ElementImg`, see [The type catalog]({{% relref "../basics/types.en.md" %}})) already has fields for exactly this: `starsCount`, `HFRavg`, `HFRavgDev`, `isSolved`, `solverRA`, `solverDE`, `solverOrientation`, `solverFieldWidth`, `solverFieldHeight`, `solverFlipped`. The common pattern (`hellosolver`, and the core `Polar`/`Navigator` modules) is to re-read `mAnalysisImage->ImgStats()`, fill in the fields the solve just produced, and push it back into the `image` element — so a client showing the image also gets the solve's RA/Dec/orientation attached to it, with no separate property needed just to carry them:

```cpp
OST::ImgData data = mAnalysisImage->ImgStats();
data.mUrlJpeg = getModuleName() + ".jpeg";
data.isSolved = true;
data.solverRA = raHours;
data.solverDE = _solver.solution.dec;
getEltImg("image", "image")->setValue(data, true);
```

## Releasing the child process: `releaseSolver()`

```cpp
releaseSolver();
```

Each module instance spawns its own `ostsolverhost` child lazily, on the first `findStars()`/`solveField()` call, and keeps it resident afterwards (spawning one is not free). Call `releaseSolver()` once the module is done analyzing for a while — a single shot just finished, a loop was stopped, an abort was requested — not between iterations of an active loop, which would only pay the spawn cost again right away for nothing.
