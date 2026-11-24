---
title: Plate solving e rilevamento stelle
weight: 120
description: "findStars()/solveField()/releaseSolver(), la cache dei risultati _solver, e i 4 segnali di completamento"
---

Il rilevamento di stelle (estrazione SEP, HFR) e la risoluzione astrometrica girano entrambi in un **processo figlio** dedicato (`ostsolverhost`, uno per istanza di modulo), avviato in modo pigro al primo utilizzo e terminato da `releaseSolver()` — mai condiviso né messo in pool tra moduli. `IndiModule` possiede l'intera danza di connessione/avvio/IPC/disconnessione; un modulo vede solo `findStars()`/`solveField()`, i quattro segnali di completamento, e la cache dei risultati `_solver` che essi riempiono.

## `findStars()`: estrazione delle stelle, usata da Focus, Guider, Inspector, Sequencer

```cpp
bool findStars(const std::function<Parameters()> &buildParams, int zones = 1);
```

`Sequencer` si connette una volta a `starsFound()` subito prima di chiamarlo, con `Qt::UniqueConnection` perché una chiamata ripetuta non si connetta mai due volte, e si disconnette di nuovo non appena il risultato arriva o la chiamata non è nemmeno riuscita a partire:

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

`starsFound()` scatta non appena arriva la risposta del figlio — sempre, che una stella sia stata effettivamente trovata o no, e anche in caso di fallimento a un livello più basso (il crash del figlio). `Sequencer::OnSucessSEP()` controlla `_solver.stars.isEmpty()` piuttosto che collegare un handler di fallimento separato, deliberatamente: un frame senza stelle per progetto (un dark/bias, filtrato prima in `SMFindStars()` stesso) e un vero fallimento del solver significano entrambi "niente da misurare", e la sequenza deve andare avanti (`FindStarsDone`) in entrambi i casi.

## `solveField()`: astrometria, usata da Navigator e Polar

```cpp
bool solveField(const std::function<SolveFieldRequest()> &buildRequest);
```

Stessa forma, ma `buildRequest` restituisce un `SolveFieldRequest` più ricco (cartelle di indice, un suggerimento di posizione per restringere la ricerca, una finestra di ricerca derivata dal campo di vista) invece di un semplice `Parameters` — non esiste più un'istanza `StellarSolver` live da configurare direttamente, tutto viaggia verso il figlio come parte della richiesta. `Polar` ne costruisce uno a partire dalle coordinate attuali della montatura, convertite in J2000:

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

`solveField()`, a differenza di `findStars()`, ha un vero segnale di fallimento distinto che ogni chiamante collega: `fieldSolved()` (legge `_solver.solution`) e `fieldSolveFailed()` sono sempre collegati in coppia — un vero fallimento della risoluzione non è la stessa cosa di "un frame senza stelle", non c'è una lettura di ripiego altrettanto a buon mercato su cui ricadere.

## `_solver`/`mAnalysisImage`: leggere questi, non `currentImage()`, da un completion handler

Entrambe le chiamate fanno uno snapshot del frame che stanno per analizzare in `mAnalysisImage` *prima* di avviare il figlio — nel momento in cui `starsFound()`/`fieldSolved()` scatta effettivamente, `_image`/`currentImage()` potrebbe già essere passato a un frame più recente ([Servire un'immagine di anteprima live]({{% relref "live-preview-frame.it.md" %}})). `_solver` (una semplice cache dei risultati, con gli stessi nomi di campo usati dalla vecchia classe `Solver` in-process, così gli handler esistenti la leggono senza modifiche) e `mAnalysisImage` sono ciò che un handler di `starsFound`/`fieldSolved` dovrebbe leggere invece.

## `releaseSolver()`: chiamarla una volta finito, non tra una iterazione di ciclo e l'altra

Termina il processo figlio proprio del modulo e lo dimentica — la successiva chiamata a `findStars()`/`solveField()` ne avvia pigramente uno nuovo. Il costo di un nuovo avvio significa che questo serve per "finito di analizzare per un po'", non per subito dopo ogni singolo scatto in un ciclo attivo:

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

`Navigator` lo chiama nello stesso modo, proprio a fianco di `abortnavigator`.
