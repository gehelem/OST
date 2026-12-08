---
title: Détection d'étoiles et plate-solving
weight: 35
description: "findStars()/solveField() : extraction SEP et astrométrie via le processus enfant solverhost"
---

Module d'exemple : [`hellosolver`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellosolver), construit directement sur la capture de [`helloindicapture`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/helloindicapture).

[Capturer une image]({{% relref "capture.fr.md" %}}) notait que `ImgStats()` laisse `HFRavg`, `HFRavgDev` et `starsCount` à zéro, et renvoyait à la logique métier de chaque module pour tout ce qui va au-delà des statistiques de pixels bruts. `IndiModule` fournit désormais exactement ça, de façon générique : extraction d'étoiles SEP et résolution astrométrique (plate solving), chacune tournant dans son propre processus enfant dédié (`ostsolverhost`, un par instance de module), de sorte qu'un solve lent ou qui plante ne bloque ni ne fasse jamais tomber le module lui-même.

## Trouver les étoiles : `findStars()`

```cpp
bool started = findStars([this]()
{
    int profile = qBound(0, getInt("parameters", "sepprofile"), 7);
    return StellarSolver::getBuiltInProfiles()[profile];
});
```

`findStars()` prend un instantané de la trame courante du module (`currentImage()`) dans `mAnalysisImage`, l'écrit dans un fichier de transfert, et confie le travail au processus enfant. Elle renvoie `false` immédiatement, sans rien démarrer, s'il n'y a aucune trame courante — toujours vérifier ce retour, comme le fait `hellosolver` pour signaler "capturer d'abord" plutôt que de ne rien faire silencieusement. La closure n'a qu'à renvoyer des `Parameters` (l'un de `StellarSolver::getBuiltInProfiles()`, ou un réglage fait main) — tout ce qui concerne la communication avec le processus enfant lui-même est géré en interne.

## Lire le résultat

```cpp
connect(this, &IndiModule::starsFound, this, &HelloSolver::onStarsFound);
connect(this, &IndiModule::starsFindFailed, this, &HelloSolver::onStarsFindFailed);
```

Connecter une seule fois, dans le constructeur — pas à chaque appel : `findStars()` ré-émet ces signaux lui-même à chaque fois. `starsFound()` est toujours émis dès que la réponse de l'enfant arrive, qu'une étoile ait été trouvée ou non ; `starsFindFailed()` est émis en plus, uniquement sur un vrai échec (erreur de chargement de l'image, timeout ou crash de l'enfant), ce qui permet à un gestionnaire qui en a besoin de distinguer "le solveur lui-même a échoué" de "cette trame n'avait légitimement aucune étoile".

```cpp
void HelloSolver::onStarsFound()
{
    int count = _solver.stars.size();
    float hfr = _solver.HFRavg;
    // ...
}
```

Les résultats eux-mêmes vivent dans `_solver` (un `SolverResult`, avec `stars`, `HFRavg`, `HFRavgDev`, et les tableaux optionnels de HFR/forme par zone utilisés par une analyse zonée) — à lire depuis le gestionnaire, pas avant : il n'est rempli qu'au moment où le signal est émis.

{{% notice style="warning" title="mAnalysisImage, pas currentImage()" %}}
Au moment où `starsFound()`/`fieldSolved()`/`fieldSolveFailed()` est émis, le `_image` propre au module a pu déjà passer à une trame plus récente — une nouvelle capture arrivant pendant le solve, par exemple. `mAnalysisImage` est la trame réellement analysée, dont `findStars()`/`solveField()` prend l'instantané juste avant de confier le travail au processus enfant. Toujours la lire, et non `currentImage()`, depuis l'un de ces gestionnaires.
{{% /notice %}}

## Résoudre le champ : `solveField()`

Même principe, un travail différent :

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

`SolveFieldRequest` transporte plus qu'un simple `Parameters` : `indexFolders` (emplacement des index astrometry.net — `/usr/share/astrometry/` sur toute distribution supportée), et des indices optionnels d'échelle/position (`useScale`/`scaleLow`/`scaleHigh`, `usePosition`/`searchRaDeg`/`searchDecDeg`). `hellosolver` fait volontairement un solve à l'aveugle (aucun indice du tout) pour rester indépendant de toute configuration optique/monture particulière — un module réel dispose presque toujours des deux (voir les modules core `Navigator`/`Polar`) et devrait les transmettre : un solve à l'aveugle est nettement plus lent, et peut échouer là où un solve avec indices réussirait.

En cas de succès, `fieldSolved()` est émis et `_solver.solution` (un `FITSImage::Solution`) est rempli : `ra`/`dec` (en **degrés** — à convertir en heures pour un affichage aux côtés de la RA d'une monture, comme le fait `hellosolver`), `orientation`, `pixscale`, `fieldWidth`/`fieldHeight`, et `parity` (image inversée ou non, indépendamment de l'orientation).

## Reporter le résultat dans l'image

`OST::ImgData` (le type derrière `ElementImg`, voir [Le catalogue des types]({{% relref "../basics/types.fr.md" %}})) a déjà des champs prévus exactement pour ça : `starsCount`, `HFRavg`, `HFRavgDev`, `isSolved`, `solverRA`, `solverDE`, `solverOrientation`, `solverFieldWidth`, `solverFieldHeight`, `solverFlipped`. Le schéma courant (`hellosolver`, et les modules core `Polar`/`Navigator`) consiste à relire `mAnalysisImage->ImgStats()`, à y renseigner les champs que le solve vient de produire, puis à repousser le tout dans l'élément `image` — ainsi un client qui affiche l'image récupère aussi la RA/DEC/orientation du solve, sans propriété séparée juste pour les transporter :

```cpp
OST::ImgData data = mAnalysisImage->ImgStats();
data.mUrlJpeg = getModuleName() + ".jpeg";
data.isSolved = true;
data.solverRA = raHours;
data.solverDE = _solver.solution.dec;
getEltImg("image", "image")->setValue(data, true);
```

## Libérer le processus enfant : `releaseSolver()`

```cpp
releaseSolver();
```

Chaque instance de module démarre paresseusement son propre enfant `ostsolverhost`, au premier appel de `findStars()`/`solveField()`, et le garde ensuite résident (en démarrer un n'est pas gratuit). Appeler `releaseSolver()` une fois que le module n'a plus d'analyse à faire pendant un moment — une prise de vue unique qui vient de se terminer, une boucle arrêtée, un abandon demandé — pas entre deux itérations d'une boucle active, ce qui ferait payer à nouveau le coût de démarrage pour rien.
