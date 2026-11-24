---
title: Résolution de champ et détection d'étoiles
weight: 120
description: "findStars()/solveField()/releaseSolver(), le cache de résultat _solver, et les 4 signaux de fin"
---

La détection d'étoiles (extraction SEP, HFR) et la résolution astrométrique tournent toutes deux dans un **processus enfant** dédié (`ostsolverhost`, un par instance de module), lancé paresseusement à la première utilisation et tué par `releaseSolver()` — jamais partagé ni mis en pool entre modules. `IndiModule` possède toute la chorégraphie connexion/lancement/IPC/déconnexion ; un module ne voit jamais que `findStars()`/`solveField()`, les quatre signaux de fin, et le cache de résultat `_solver` qu'ils remplissent.

## `findStars()` : extraction d'étoiles, utilisée par Focus, Guider, Inspector, Sequencer

```cpp
bool findStars(const std::function<Parameters()> &buildParams, int zones = 1);
```

`Sequencer` se connecte une fois à `starsFound()` juste avant de l'appeler, avec `Qt::UniqueConnection` pour qu'un appel répété ne se connecte jamais deux fois, et se déconnecte à nouveau dès que le résultat arrive ou que l'appel a échoué à même démarrer :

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

`starsFound()` se déclenche dès que la réponse de l'enfant arrive — toujours, qu'une étoile ait été réellement trouvée ou non, et aussi lors d'un échec de plus bas niveau (le crash de l'enfant). `Sequencer::OnSucessSEP()` vérifie `_solver.stars.isEmpty()` plutôt que de connecter un gestionnaire d'échec séparé, délibérément : une frame sans étoile par conception (un dark/bias, filtré plus tôt dans `SMFindStars()` lui-même) et un véritable échec du solveur signifient tous les deux « rien à mesurer », et la séquence doit continuer (`FindStarsDone`) dans les deux cas.

## `solveField()` : astrométrie, utilisée par Navigator et Polar

```cpp
bool solveField(const std::function<SolveFieldRequest()> &buildRequest);
```

Même principe, mais `buildRequest` renvoie une `SolveFieldRequest` plus riche (dossiers d'index, un indice de position pour réduire la recherche, une fenêtre de recherche dérivée du champ) au lieu d'un simple `Parameters` — il n'y a plus d'instance `StellarSolver` vivante à configurer directement, tout voyage vers l'enfant au sein de la requête. `Polar` en construit une à partir des coordonnées actuelles de la monture, converties en J2000 :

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

`solveField()`, contrairement à `findStars()`, a un vrai signal d'échec distinct que chaque appelant connecte : `fieldSolved()` (lire `_solver.solution`) et `fieldSolveFailed()` sont toujours câblés en paire — un véritable échec de résolution n'est pas la même chose qu'« une frame sans étoile », il n'y a pas de lecture de repli aussi peu coûteuse sur laquelle se rabattre.

## `_solver`/`mAnalysisImage` : à lire, pas `currentImage()`, depuis un gestionnaire de fin

Les deux appels capturent dans `mAnalysisImage` la frame qu'ils sont sur le point d'analyser *avant* de lancer l'enfant — au moment où `starsFound()`/`fieldSolved()` se déclenche réellement, `_image`/`currentImage()` a peut-être déjà avancé vers une frame plus récente ([Servir une image d'aperçu en direct]({{% relref "live-preview-frame.fr.md" %}})). `_solver` (un simple cache de résultats, avec les mêmes noms de champs que l'ancienne classe `Solver` en interne, pour que les gestionnaires existants la lisent sans changement) et `mAnalysisImage` sont ce qu'un gestionnaire `starsFound`/`fieldSolved` doit lire à la place.

## `releaseSolver()` : à appeler une fois terminé, pas entre les itérations de boucle

Tue le propre processus enfant du module et l'oublie — le prochain appel à `findStars()`/`solveField()` en relance paresseusement un nouveau. Le coût d'un lancement neuf fait que c'est pour « terminé d'analyser pour un moment », pas pour juste après chaque prise dans une boucle active :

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

`Navigator` l'appelle de la même façon, juste à côté d'`abortnavigator`.
