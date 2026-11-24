---
title: Resolución de placa y detección de estrellas
weight: 120
description: "findStars()/solveField()/releaseSolver(), la caché de resultados _solver, y las 4 señales de finalización"
---

La detección de estrellas (extracción SEP, HFR) y la resolución astrométrica corren ambas en un **proceso hijo** dedicado (`ostsolverhost`, uno por instancia de módulo), generado de forma perezosa en el primer uso y eliminado por `releaseSolver()` — nunca compartido ni agrupado entre módulos. `IndiModule` es dueño de toda la danza de conectar/generar/IPC/desconectar; un módulo solo ve `findStars()`/`solveField()`, las cuatro señales de finalización, y la caché de resultados `_solver` que estas rellenan.

## `findStars()`: extracción de estrellas, usada por Focus, Guider, Inspector, Sequencer

```cpp
bool findStars(const std::function<Parameters()> &buildParams, int zones = 1);
```

`Sequencer` se conecta una vez a `starsFound()` justo antes de llamarla, con `Qt::UniqueConnection` para que una llamada repetida nunca conecte dos veces, y se desconecta de nuevo en cuanto el resultado llega o la llamada falló incluso en empezar:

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

`starsFound()` se dispara en cuanto llega la respuesta del hijo — siempre, se haya encontrado o no realmente una estrella, y también ante un fallo de más bajo nivel (el hijo crasheando). `Sequencer::OnSucessSEP()` comprueba `_solver.stars.isEmpty()` en lugar de conectar un manejador de fallo separado, deliberadamente: una trama sin estrellas por diseño (un dark/bias, filtrado antes en el propio `SMFindStars()`) y un fallo real del solver significan ambos "nada que medir", y la secuencia debe seguir adelante (`FindStarsDone`) en cualquier caso.

## `solveField()`: astrometría, usada por Navigator y Polar

```cpp
bool solveField(const std::function<SolveFieldRequest()> &buildRequest);
```

Misma forma, pero `buildRequest` devuelve un `SolveFieldRequest` más rico (carpetas de índice, una pista de posición para acotar la búsqueda, una ventana de búsqueda derivada del campo de visión) en lugar de un `Parameters` plano — ya no hay una instancia `StellarSolver` en vivo que configurar directamente, todo viaja al hijo como parte de la petición. `Polar` construye una a partir de las coordenadas actuales de la montura, convertidas a J2000:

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

`solveField()`, a diferencia de `findStars()`, tiene una señal de fallo propia y distinta que todo invocador conecta: `fieldSolved()` (lee `_solver.solution`) y `fieldSolveFailed()` siempre se conectan como un par — un fallo de resolución real no es lo mismo que "una trama sin estrellas", no hay una lectura de respaldo igualmente barata a la que recurrir.

## `_solver`/`mAnalysisImage`: leer estos, no `currentImage()`, desde un manejador de finalización

Ambas llamadas capturan en una instantánea, en `mAnalysisImage`, la trama que están a punto de analizar *antes* de lanzar al hijo — para cuando `starsFound()`/`fieldSolved()` realmente se dispara, `_image`/`currentImage()` puede ya haber avanzado a una trama más nueva ([Servir una imagen de previsualización en vivo]({{% relref "live-preview-frame.es.md" %}})). `_solver` (una simple caché de resultados, con los mismos nombres de campo que usaba la antigua clase `Solver` en proceso, así que los manejadores existentes la leen sin cambios) y `mAnalysisImage` son lo que un manejador de `starsFound`/`fieldSolved` debería leer en su lugar.

## `releaseSolver()`: llamar una vez terminado, no entre iteraciones de un bucle

Mata el propio proceso hijo del módulo y se olvida de él — la siguiente llamada a `findStars()`/`solveField()` genera uno nuevo de forma perezosa. El coste de un nuevo lanzamiento hace que esto sea para "terminado de analizar por un rato", no para justo después de cada toma en un bucle activo:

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

`Navigator` la llama de la misma forma, justo junto a `abortnavigator`.
