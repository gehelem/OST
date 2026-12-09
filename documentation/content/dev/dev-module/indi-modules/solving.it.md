---
title: Rilevamento stelle e plate-solving
weight: 35
description: "findStars()/solveField(): estrazione SEP e astrometria tramite il processo figlio solverhost"
---

Modulo di esempio: [`hellosolver`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellosolver), costruito direttamente sulla cattura di [`helloindicapture`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/helloindicapture).

[Catturare un'immagine]({{% relref "capture.it.md" %}}) segnalava che `ImgStats()` lascia `HFRavg`, `HFRavgDev` e `starsCount` a zero, e rinviava alla logica di business di ciascun modulo per tutto ciò che va oltre le statistiche sui pixel grezzi. `IndiModule` ora offre esattamente questo, in modo generico: estrazione di stelle SEP e risoluzione astrometrica (plate solving), ciascuna eseguita nel proprio processo figlio dedicato (`ostsolverhost`, uno per istanza di modulo), così che un solve lento o che si blocca non blocchi né faccia mai cadere il modulo stesso.

## Trovare le stelle: `findStars()`

```cpp
bool started = findStars([this]()
{
    int profile = qBound(0, getInt("parameters", "sepprofile"), 7);
    return StellarSolver::getBuiltInProfiles()[profile];
});
```

`findStars()` prende uno snapshot del frame corrente del modulo (`currentImage()`) in `mAnalysisImage`, lo scrive in un file di trasferimento, e passa il lavoro al processo figlio. Restituisce immediatamente `false`, senza avviare nulla, se non c'è un frame corrente — controllare sempre questo valore, come fa `hellosolver` per segnalare "catturare prima" invece di non fare nulla silenziosamente. La closure deve solo restituire dei `Parameters` (uno tra `StellarSolver::getBuiltInProfiles()`, o uno regolato a mano) — tutto ciò che riguarda il dialogo con il processo figlio stesso è gestito internamente.

## Leggere il risultato

```cpp
connect(this, &IndiModule::starsFound, this, &HelloSolver::onStarsFound);
connect(this, &IndiModule::starsFindFailed, this, &HelloSolver::onStarsFindFailed);
```

Connettere una sola volta, nel costruttore — non a ogni chiamata: `findStars()` riemette questi segnali da sé ogni volta. `starsFound()` viene sempre emesso non appena arriva la risposta del figlio, che sia stata trovata o meno una stella; `starsFindFailed()` viene emesso in più, solo in caso di un fallimento reale (errore nel caricare l'immagine, timeout o crash del figlio), il che permette a un handler che ne ha bisogno di distinguere "il solver stesso è fallito" da "questo frame legittimamente non aveva stelle".

```cpp
void HelloSolver::onStarsFound()
{
    int count = _solver.stars.size();
    float hfr = _solver.HFRavg;
    // ...
}
```

I risultati stessi vivono in `_solver` (un `SolverResult`, con `stars`, `HFRavg`, `HFRavgDev`, e gli array opzionali di HFR/forma per zona usati da un'analisi zonata) — leggerli dall'handler, non prima: viene riempito solo nel momento in cui il segnale viene emesso.

{{% notice style="warning" title="mAnalysisImage, non currentImage()" %}}
Nel momento in cui `starsFound()`/`fieldSolved()`/`fieldSolveFailed()` viene emesso, il `_image` proprio del modulo può già essere passato a un frame più recente — una nuova cattura che supera il solve, per esempio. `mAnalysisImage` è il frame effettivamente analizzato, il cui snapshot viene preso da `findStars()`/`solveField()` appena prima di passare il lavoro al processo figlio. Leggere sempre quello, non `currentImage()`, da uno di questi handler.
{{% /notice %}}

## Risolvere il campo: `solveField()`

Stesso schema, un compito diverso:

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

`SolveFieldRequest` porta più di un semplice `Parameters`: `indexFolders` (posizione degli indici astrometry.net — `/usr/share/astrometry/` su ogni distribuzione supportata), e suggerimenti opzionali di scala/posizione (`useScale`/`scaleLow`/`scaleHigh`, `usePosition`/`searchRaDeg`/`searchDecDeg`). `hellosolver` esegue deliberatamente un solve alla cieca (nessun suggerimento) per restare indipendente da qualsiasi configurazione particolare di ottica/montatura — un modulo reale ha quasi sempre entrambi disponibili (vedi i moduli core `Navigator`/`Polar`) e dovrebbe passarli: un solve alla cieca è decisamente più lento, e può fallire dove uno con suggerimenti avrebbe successo.

In caso di successo, viene emesso `fieldSolved()` e `_solver.solution` (un `FITSImage::Solution`) viene riempito: `ra`/`dec` (in **gradi** — da convertire in ore se mostrato insieme alla RA propria di una montatura, come fa `hellosolver`), `orientation`, `pixscale`, `fieldWidth`/`fieldHeight`, e `parity` (immagine specchiata o no, indipendente dall'orientamento).

## Riportare il risultato nell'immagine

`OST::ImgData` (il tipo dietro `ElementImg`, vedi [Il catalogo dei tipi]({{% relref "../basics/types.it.md" %}})) ha già campi pensati esattamente per questo: `starsCount`, `HFRavg`, `HFRavgDev`, `isSolved`, `solverRA`, `solverDE`, `solverOrientation`, `solverFieldWidth`, `solverFieldHeight`, `solverFlipped`. Lo schema comune (`hellosolver`, e i moduli core `Polar`/`Navigator`) consiste nel rileggere `mAnalysisImage->ImgStats()`, riempire i campi che il solve ha appena prodotto, e rispingere il tutto nell'elemento `image` — così un client che mostra l'immagine ottiene anche la RA/DEC/orientamento del solve, senza bisogno di una proprietà separata solo per trasportarli:

```cpp
OST::ImgData data = mAnalysisImage->ImgStats();
data.mUrlJpeg = getModuleName() + ".jpeg";
data.isSolved = true;
data.solverRA = raHours;
data.solverDE = _solver.solution.dec;
getEltImg("image", "image")->setValue(data, true);
```

## Rilasciare il processo figlio: `releaseSolver()`

```cpp
releaseSolver();
```

Ogni istanza di modulo avvia il proprio processo figlio `ostsolverhost` in modo pigro, alla prima chiamata di `findStars()`/`solveField()`, e lo mantiene poi residente (avviarne uno non è gratuito). Chiamare `releaseSolver()` quando il modulo non deve più analizzare per un po' — una singola posa appena terminata, un loop fermato, un abort richiesto — non tra un'iterazione e l'altra di un loop attivo, il che farebbe pagare di nuovo il costo di avvio per niente.
