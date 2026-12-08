---
title: Sternerkennung und Plate-Solving
weight: 35
description: "findStars()/solveField(): SEP-Sternextraktion und Astrometrie über den solverhost-Kindprozess"
---

Beispielmodul: [`hellosolver`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellosolver), direkt auf der Aufnahme von [`helloindicapture`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/helloindicapture) aufgebaut.

[Ein Bild aufnehmen]({{% relref "capture.de.md" %}}) wies darauf hin, dass `ImgStats()` `HFRavg`, `HFRavgDev` und `starsCount` auf null lässt, und verwies für alles jenseits reiner Pixelstatistik auf die fachliche Logik jedes einzelnen Moduls. `IndiModule` bietet das jetzt generisch an: SEP-Sternextraktion und astrometrisches Plate-Solving, jeweils in einem eigenen dedizierten Kindprozess (`ostsolverhost`, einer pro Modulinstanz), sodass ein langsamer oder sogar abstürzender Solve das Modul selbst nie blockiert oder mit sich reißt.

## Sterne finden: `findStars()`

```cpp
bool started = findStars([this]()
{
    int profile = qBound(0, getInt("parameters", "sepprofile"), 7);
    return StellarSolver::getBuiltInProfiles()[profile];
});
```

`findStars()` erstellt einen Schnappschuss des aktuellen Frames des Moduls (`currentImage()`) in `mAnalysisImage`, schreibt ihn in eine Transferdatei und übergibt den Job an den Kindprozess. Sie liefert sofort `false`, ohne irgendetwas zu starten, wenn kein aktueller Frame vorhanden ist — dieser Rückgabewert sollte immer geprüft werden, wie `hellosolver` es tut, um "zuerst aufnehmen" zu melden, statt stillschweigend nichts zu tun. Die Closure muss nur `Parameters` zurückgeben (eines aus `StellarSolver::getBuiltInProfiles()`, oder eines von Hand angepasstes) — alles, was die Kommunikation mit dem Kindprozess selbst betrifft, wird intern erledigt.

## Das Ergebnis lesen

```cpp
connect(this, &IndiModule::starsFound, this, &HelloSolver::onStarsFound);
connect(this, &IndiModule::starsFindFailed, this, &HelloSolver::onStarsFindFailed);
```

Nur einmal verbinden, im Konstruktor — nicht pro Aufruf: `findStars()` sendet diese Signale selbst jedes Mal erneut aus. `starsFound()` wird immer ausgelöst, sobald die Antwort des Kindes eintrifft, egal ob tatsächlich ein Stern gefunden wurde oder nicht; `starsFindFailed()` wird zusätzlich nur bei einem echten Fehler ausgelöst (Fehler beim Laden des Bildes, Timeout oder Absturz des Kindes), sodass ein Handler, der das benötigt, "der Solver selbst ist fehlgeschlagen" von "dieser Frame hatte legitim keine Sterne" unterscheiden kann.

```cpp
void HelloSolver::onStarsFound()
{
    int count = _solver.stars.size();
    float hfr = _solver.HFRavg;
    // ...
}
```

Die Ergebnisse selbst liegen in `_solver` (ein `SolverResult`, mit `stars`, `HFRavg`, `HFRavgDev`, und den optionalen HFR-/Form-Arrays pro Zone für eine zonierte Analyse) — aus dem Handler lesen, nicht davor: es wird erst zum Zeitpunkt des Signals gefüllt.

{{% notice style="warning" title="mAnalysisImage, nicht currentImage()" %}}
Bis `starsFound()`/`fieldSolved()`/`fieldSolveFailed()` ausgelöst wird, kann das eigene `_image` des Moduls bereits zu einem neueren Frame weitergezogen sein — zum Beispiel eine neue Aufnahme, die dem Solve zuvorkommt. `mAnalysisImage` ist der tatsächlich analysierte Frame, dessen Schnappschuss `findStars()`/`solveField()` genau vor der Übergabe des Jobs an den Kindprozess erstellt. Aus einem dieser Handler immer ihn lesen, nicht `currentImage()`.
{{% /notice %}}

## Das Feld lösen: `solveField()`

Gleiches Schema, eine andere Aufgabe:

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

`SolveFieldRequest` trägt mehr als ein bloßes `Parameters`: `indexFolders` (Speicherort der astrometry.net-Indizes — `/usr/share/astrometry/` auf jeder unterstützten Distribution), sowie optionale Skalen-/Positionshinweise (`useScale`/`scaleLow`/`scaleHigh`, `usePosition`/`searchRaDeg`/`searchDecDeg`). `hellosolver` führt absichtlich einen blinden Solve durch (ohne jeden Hinweis), um von keiner bestimmten Optik-/Montierungs-Konfiguration abhängig zu sein — ein echtes Modul hat fast immer beide verfügbar (siehe die Core-Module `Navigator`/`Polar`) und sollte sie übergeben: ein blinder Solve ist erheblich langsamer und kann dort fehlschlagen, wo einer mit Hinweisen erfolgreich wäre.

Bei Erfolg wird `fieldSolved()` ausgelöst, und `_solver.solution` (ein `FITSImage::Solution`) wird gefüllt: `ra`/`dec` (in **Grad** — in Stunden umrechnen, wenn es neben der eigenen RA einer Montierung angezeigt wird, wie `hellosolver` es tut), `orientation`, `pixscale`, `fieldWidth`/`fieldHeight`, und `parity` (gespiegelt oder nicht, unabhängig von der Ausrichtung).

## Das Ergebnis ins Bild zurückspeisen

`OST::ImgData` (der Typ hinter `ElementImg`, siehe [Der Typenkatalog]({{% relref "../basics/types.de.md" %}})) hat bereits Felder genau dafür: `starsCount`, `HFRavg`, `HFRavgDev`, `isSolved`, `solverRA`, `solverDE`, `solverOrientation`, `solverFieldWidth`, `solverFieldHeight`, `solverFlipped`. Das übliche Muster (`hellosolver`, und die Core-Module `Polar`/`Navigator`) besteht darin, `mAnalysisImage->ImgStats()` erneut zu lesen, die Felder zu füllen, die der Solve gerade geliefert hat, und das Ganze wieder in das Element `image` zu schieben — so erhält ein Client, der das Bild anzeigt, auch die RA/DEC/Ausrichtung des Solves, ohne eine eigene Property nur dafür zu benötigen:

```cpp
OST::ImgData data = mAnalysisImage->ImgStats();
data.mUrlJpeg = getModuleName() + ".jpeg";
data.isSolved = true;
data.solverRA = raHours;
data.solverDE = _solver.solution.dec;
getEltImg("image", "image")->setValue(data, true);
```

## Den Kindprozess freigeben: `releaseSolver()`

```cpp
releaseSolver();
```

Jede Modulinstanz startet ihren eigenen `ostsolverhost`-Kindprozess erst bei Bedarf, beim ersten Aufruf von `findStars()`/`solveField()`, und hält ihn danach am Leben (einen zu starten ist nicht kostenlos). `releaseSolver()` aufrufen, sobald das Modul eine Weile nicht mehr analysieren muss — eine Einzelaufnahme ist gerade fertig, eine Schleife wurde gestoppt, ein Abbruch wurde angefordert — nicht zwischen den Durchläufen einer aktiven Schleife, das würde die Startkosten nur gleich wieder umsonst anfallen lassen.
