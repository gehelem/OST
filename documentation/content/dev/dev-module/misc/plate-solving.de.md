---
title: Plate Solving und Sternerkennung
weight: 120
description: "findStars()/solveField()/releaseSolver(), der _solver-Ergebniscache und die 4 Abschlusssignale"
---

Sternerkennung (SEP-Extraktion, HFR) und Astrometrie-Solving laufen beide in einem eigenen **Kindprozess** (`ostsolverhost`, einer pro Modulinstanz), der bei der ersten Verwendung faul gestartet und von `releaseSolver()` beendet wird — nie zwischen Modulen geteilt oder gepoolt. `IndiModule` übernimmt den gesamten Tanz aus Verbinden/Starten/IPC/Trennen; ein Modul sieht nur `findStars()`/`solveField()`, die vier Abschlusssignale und den `_solver`-Ergebniscache, den sie befüllen.

## `findStars()`: Sternextraktion, verwendet von Focus, Guider, Inspector, Sequencer

```cpp
bool findStars(const std::function<Parameters()> &buildParams, int zones = 1);
```

`Sequencer` verbindet sich einmal mit `starsFound()` direkt vor dem Aufruf, mit `Qt::UniqueConnection`, damit ein wiederholter Aufruf nie doppelt verbindet, und trennt sich wieder, sobald das Ergebnis eintrifft oder der Aufruf nicht einmal starten konnte:

```cpp
// src/modules/sequencer/sequencer.cpp, SMFindStars()
connect(this, &IndiModule::starsFound, this, &Sequencer::OnSucessSEP, Qt::UniqueConnection);
bool started = findStars([this]()
{
    return StellarSolver::getBuiltInProfiles()[0];
});
if (!started)
{
    disconnect(this, &IndiModule::starsFound, this, &Sequencer::OnSucessSEP);
    pMachine->submitEvent("FindStarsDone");
}
```

`starsFound()` löst aus, sobald die Antwort des Kindprozesses eintrifft — immer, egal ob tatsächlich ein Stern gefunden wurde, und auch bei einem tieferliegenden Fehler (der Kindprozess stürzt ab). `Sequencer::OnSucessSEP()` prüft `_solver.stars.isEmpty()`, statt einen eigenen Fehlerhandler anzuschließen, ganz bewusst: ein Frame ohne Sterne by design (ein Dark/Bias, bereits in `SMFindStars()` selbst herausgefiltert) und ein echter Solver-Fehler bedeuten beide "nichts zu messen", und die Sequenz muss in jedem Fall weitergehen (`FindStarsDone`).

## `solveField()`: Astrometrie, verwendet von Navigator und Polar

```cpp
bool solveField(const std::function<SolveFieldRequest()> &buildRequest);
```

Dieselbe Form, aber `buildRequest` gibt eine reichhaltigere `SolveFieldRequest` zurück (Indexordner, ein Positionshinweis zur Eingrenzung der Suche, ein aus dem Bildfeld abgeleitetes Suchfenster) statt einfacher `Parameters` — es gibt keine lebende `StellarSolver`-Instanz mehr, die direkt konfiguriert werden könnte, alles reist als Teil der Anfrage zum Kindprozess. `Polar` baut eine aus den aktuellen Koordinaten des Mounts, umgerechnet nach J2000:

```cpp
// src/modules/polar/polar.cpp
connect(this, &IndiModule::fieldSolved,      this, &Polar::OnSucessSolve, Qt::UniqueConnection);
connect(this, &IndiModule::fieldSolveFailed, this, &Polar::OnFailSolve,   Qt::UniqueConnection);

bool started = solveField([this]()
{
    INDI::IEquatorialCoordinates mountEod, mountJ2000;
    mountEod.rightascension = _mountRA;
    mountEod.declination    = _mountDEC;
    double jdHint = 2440587.5 + QDateTime::currentMSecsSinceEpoch() / (86400.0 * 1000.0);
    INDI::ObservedToJ2000(&mountEod, jdHint, &mountJ2000);

    SolveFieldRequest req;
    req.indexFolders << "/usr/share/astrometry";
    req.usePosition = true;
    req.searchRaDeg = mountJ2000.rightascension * 360.0 / 24.0;
    req.searchDecDeg = mountJ2000.declination;

    int profile = qBound(0, getInt("parameters", "sepprofile"), 7);
    SSolver::Parameters params = StellarSolver::getBuiltInProfiles()[profile];
    double fovWidthDeg = _ccdX * _ccdSampling / 3600.0;  // actual horizontal FOV, not diagonal
    params.minwidth = 0.5 * fovWidthDeg;
    params.maxwidth = 1.1 * fovWidthDeg;
    params.search_radius = 3;
    req.params = params;
    return req;
});
if (!started)
{
    disconnect(this, &IndiModule::fieldSolved,      this, &Polar::OnSucessSolve);
    disconnect(this, &IndiModule::fieldSolveFailed, this, &Polar::OnFailSolve);
    emit Abort();
}
```

`solveField()` hat, anders als `findStars()`, ein echtes eigenständiges Fehlersignal, das jeder Aufrufer anschließt: `fieldSolved()` (liest `_solver.solution`) und `fieldSolveFailed()` werden immer als Paar verdrahtet — ein echter Solve-Fehlschlag ist nicht dasselbe wie "ein Frame ohne Sterne", es gibt keine ebenso billige Ausweich-Messung, auf die man zurückgreifen könnte.

## `_solver`/`mAnalysisImage`: diese lesen, nicht `currentImage()`, aus einem Abschlusshandler

Beide Aufrufe sichern den Frame, den sie analysieren werden, als Snapshot in `mAnalysisImage`, *bevor* der Kindprozess gestartet wird — bis `starsFound()`/`fieldSolved()` tatsächlich ausgelöst wird, kann `_image`/`currentImage()` bereits zu einem neueren Frame weitergezogen sein ([Ein Live-Vorschaubild bereitstellen]({{% relref "live-preview-frame.de.md" %}})). `_solver` (ein einfacher Ergebniscache, dieselben Feldnamen, die die alte prozessinterne `Solver`-Klasse verwendete, sodass bestehende Handler ihn unverändert lesen) und `mAnalysisImage` sind das, was ein `starsFound`/`fieldSolved`-Handler stattdessen lesen sollte.

## `releaseSolver()`: einmal nach Abschluss aufrufen, nicht zwischen Schleifendurchläufen

Beendet den eigenen Kindprozess des Moduls und vergisst ihn — der nächste Aufruf von `findStars()`/`solveField()` startet faul einen frischen. Die Kosten eines frischen Starts bedeuten, dass das für "für eine Weile mit dem Analysieren fertig" gedacht ist, nicht für direkt nach jeder einzelnen Aufnahme in einer aktiven Schleife:

```cpp
// src/modules/inspector/inspector.cpp, stopping
// Going idle for a while, not between loop iterations - kill
// the solver child process now rather than leave it resident
// (see IndiModule::releaseSolver()).
releaseSolver();
```

```cpp
// src/modules/inspector/inspector.cpp, a single (non-looping) shot finishing
// Single shot, not a loop - kill the solver child process now rather
// than leave it resident until the next shot (see
// IndiModule::releaseSolver()).
releaseSolver();
```

`Navigator` ruft es auf dieselbe Weise auf, direkt zusammen mit `abortnavigator`.
