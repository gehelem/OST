---
title: Detección de estrellas y plate-solving
weight: 35
description: "findStars()/solveField(): extracción SEP y astrometría a través del proceso hijo solverhost"
---

Módulo de ejemplo: [`hellosolver`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellosolver), construido directamente sobre la captura de [`helloindicapture`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/helloindicapture).

[Capturar una imagen]({{% relref "capture.es.md" %}}) señalaba que `ImgStats()` deja `HFRavg`, `HFRavgDev` y `starsCount` en cero, y remitía a la lógica de negocio de cada módulo para todo lo que fuera más allá de las estadísticas de píxeles brutos. `IndiModule` ahora ofrece exactamente eso, de forma genérica: extracción de estrellas SEP y resolución astrométrica (plate solving), cada una ejecutándose en su propio proceso hijo dedicado (`ostsolverhost`, uno por instancia de módulo), de modo que un solve lento o que falle nunca bloquea ni tira abajo el módulo mismo.

## Encontrar estrellas: `findStars()`

```cpp
bool started = findStars([this]()
{
    int profile = qBound(0, getInt("parameters", "sepprofile"), 7);
    return StellarSolver::getBuiltInProfiles()[profile];
});
```

`findStars()` toma una instantánea del frame actual del módulo (`currentImage()`) en `mAnalysisImage`, la escribe en un archivo de transferencia, y entrega el trabajo al proceso hijo. Devuelve `false` inmediatamente, sin iniciar nada, si no hay frame actual — comprobar siempre este valor, como hace `hellosolver` para informar "capturar primero" en vez de no hacer nada silenciosamente. El closure solo tiene que devolver unos `Parameters` (uno de `StellarSolver::getBuiltInProfiles()`, o uno ajustado a mano) — todo lo relativo a hablar con el proceso hijo se gestiona internamente.

## Leer el resultado

```cpp
connect(this, &IndiModule::starsFound, this, &HelloSolver::onStarsFound);
connect(this, &IndiModule::starsFindFailed, this, &HelloSolver::onStarsFindFailed);
```

Conectar una sola vez, en el constructor — no en cada llamada: `findStars()` reemite estas señales por sí mismo cada vez. `starsFound()` siempre se emite en cuanto llega la respuesta del hijo, se haya encontrado o no alguna estrella; `starsFindFailed()` se emite además, solo ante un fallo real (error al cargar la imagen, timeout o caída del hijo), lo que permite a un manejador que lo necesite distinguir "el solver en sí falló" de "este frame legítimamente no tenía estrellas".

```cpp
void HelloSolver::onStarsFound()
{
    int count = _solver.stars.size();
    float hfr = _solver.HFRavg;
    // ...
}
```

Los resultados en sí viven en `_solver` (un `SolverResult`, con `stars`, `HFRavg`, `HFRavgDev`, y los arrays opcionales de HFR/forma por zona usados por un análisis zonificado) — léelos desde el manejador, no antes: solo se rellena en el momento en que se emite la señal.

{{% notice style="warning" title="mAnalysisImage, no currentImage()" %}}
Para cuando se emite `starsFound()`/`fieldSolved()`/`fieldSolveFailed()`, el propio `_image` del módulo puede ya haber avanzado a un frame más nuevo — una nueva captura adelantándose al solve, por ejemplo. `mAnalysisImage` es el frame realmente analizado, cuya instantánea toma `findStars()`/`solveField()` justo antes de entregar el trabajo al proceso hijo. Siempre léelo a él, no `currentImage()`, desde uno de estos manejadores.
{{% /notice %}}

## Resolver el campo: `solveField()`

Mismo esquema, un trabajo distinto:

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

`SolveFieldRequest` lleva más que un simple `Parameters`: `indexFolders` (ubicación de los índices de astrometry.net — `/usr/share/astrometry/` en cualquier distribución soportada), y pistas opcionales de escala/posición (`useScale`/`scaleLow`/`scaleHigh`, `usePosition`/`searchRaDeg`/`searchDecDeg`). `hellosolver` hace deliberadamente un solve ciego (sin ninguna pista) para mantenerse independiente de cualquier configuración particular de óptica/montura — un módulo real casi siempre dispone de ambas (ver los módulos del core `Navigator`/`Polar`) y debería pasarlas: un solve ciego es considerablemente más lento, y puede fallar donde uno con pistas tendría éxito.

En caso de éxito, se emite `fieldSolved()` y `_solver.solution` (un `FITSImage::Solution`) queda rellenado: `ra`/`dec` (en **grados** — convertir a horas si se muestra junto a la RA propia de una montura, como hace `hellosolver`), `orientation`, `pixscale`, `fieldWidth`/`fieldHeight`, y `parity` (imagen espejada o no, independiente de la orientación).

## Devolver el resultado a la imagen

`OST::ImgData` (el tipo detrás de `ElementImg`, ver [El catálogo de tipos]({{% relref "../basics/types.es.md" %}})) ya tiene campos pensados exactamente para esto: `starsCount`, `HFRavg`, `HFRavgDev`, `isSolved`, `solverRA`, `solverDE`, `solverOrientation`, `solverFieldWidth`, `solverFieldHeight`, `solverFlipped`. El patrón habitual (`hellosolver`, y los módulos del core `Polar`/`Navigator`) consiste en releer `mAnalysisImage->ImgStats()`, rellenar los campos que el solve acaba de producir, y volver a empujar el conjunto al elemento `image` — así un cliente que muestra la imagen también obtiene la RA/DEC/orientación del solve, sin necesitar una propiedad separada solo para transportarlas:

```cpp
OST::ImgData data = mAnalysisImage->ImgStats();
data.mUrlJpeg = getModuleName() + ".jpeg";
data.isSolved = true;
data.solverRA = raHours;
data.solverDE = _solver.solution.dec;
getEltImg("image", "image")->setValue(data, true);
```

## Liberar el proceso hijo: `releaseSolver()`

```cpp
releaseSolver();
```

Cada instancia de módulo arranca su propio hijo `ostsolverhost` de forma perezosa, en la primera llamada a `findStars()`/`solveField()`, y lo mantiene residente después (arrancar uno no es gratis). Llama a `releaseSolver()` cuando el módulo termine de analizar por un tiempo — una toma única que acaba de terminar, un bucle detenido, un abort solicitado — no entre iteraciones de un bucle activo, lo que haría pagar de nuevo el coste de arranque para nada.
