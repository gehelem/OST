---
title: Identità, avvio e spazio su disco
weight: 10
description: "getWebroot, getMinFreePercent, getClassName, e l'hook di avvio onAfterInit"
---

Questo capitolo non ha un singolo modulo di esempio da seguire, a differenza dei due precedenti: ogni argomento qui sotto è un helper autonomo di `Basemodule`/`IndiModule`, mostrato tramite il modo in cui un vero modulo del core (`src/modules/...`) lo usa oggi — non la serie pedagogica `hello*`.

## `getWebroot()`: dove un modulo scrive i propri file

Ogni file che un modulo espone al frontend (un JPEG di anteprima, un FITS salvato, una cartella di archivio) finisce sotto la stessa webroot, una sottocartella per modulo:

```cpp
// src/modules/allsky/allsky.cpp
QDir dir;
dir.mkdir(getWebroot() + "/" + getModuleName());
dir.mkdir(getWebroot() + "/" + getModuleName() + "/" + mFolder);
dir.mkdir(getWebroot() + "/" + getModuleName() + "/" + mFolder + "/images");
```

`getModuleName()` (il nome di questa istanza, non la sua classe — vedi [Tipo, template e famiglia]({{% relref "../basics/types.it.md" %}})) evita che due istanze della stessa classe di modulo collidano sul disco. `Navigator` segue lo stesso schema per la propria anteprima live:

```cpp
// src/modules/navigator/navigator.cpp
atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + ".jpeg", quality);
```

(`atomicSaveJpeg()` è trattato a sua volta in [Servire un'immagine di anteprima live]({{% relref "live-preview-frame.it.md" %}}).)

## `getMinFreePercent()`: la protezione contro il disco pieno ripetuta da ogni modulo di capture

Salvare un frame su un disco quasi pieno è un modo di fallire reale, non ipotetico — diversi moduli del core se ne proteggono con esattamente lo stesso tipo di controllo appena prima della scrittura:

```cpp
// src/modules/sequencer/sequencer.cpp, newBLOB()
QStorageInfo storage(mCurrentFolder);
qint64 freeBytes  = storage.bytesFree();
qint64 totalBytes = storage.bytesTotal();
if (totalBytes > 0 && freeBytes * 100 / totalBytes < getMinFreePercent())
{
    logWarning("Sequencer: disk too full (%1 MB free, threshold %2%) — FITS not saved: %3",
    {freeBytes / (1024 * 1024), getMinFreePercent(), mCurrentFolder});
}
```

`Allsky` e `Dofassistant` ripetono la stessa coppia `QStorageInfo`/`getMinFreePercent()` prima dei propri salvataggi. La soglia stessa (una percentuale, non una dimensione assoluta) è impostata a livello server dal controller — un modulo non chiama mai il corrispondente `setMinFreePercent()`, lo legge soltanto.

## `getClassName()`: memorizzazione per tipo, indipendente dal nome dell'istanza

`getClassName()` restituisce il tipo C++/libreria effettivo del modulo (`"Sequencer"`, `"Focus"`...), l'identità su cui si basano i profili e i dati memorizzati per tipo — mai il nome dell'istanza (`getModuleName()`) o il template di visualizzazione (vedi [Tipo, template e famiglia]({{% relref "../basics/types.it.md" %}})). `Sequencer` lo usa per consultare il profilo *memorizzato* di un'altra istanza senza caricarlo, così un planner può chiedere la durata di una sequenza indipendentemente da quale profilo sia attualmente attivo:

```cpp
// src/modules/sequencer/sequencer.cpp, onModuleQuery()
QJsonObject obj;
if (getDbProfile(getClassName(), params["profile"].toString(), obj))
{
    // obj is this profile's own stored JSON, as last saved — not the
    // live datastore, and not necessarily the profile currently loaded.
    ...
}
```

## `onAfterInit()`: viene eseguito una sola volta, subito dopo la costruzione — e deve richiamare il parent

`IndiModule::onAfterInit()` è ciò che implementa realmente `indiatstart`/`devatstart`/`confsatstart` ([Connettersi a un device]({{% relref "../indi-modules/connecting.it.md" %}})) — connettersi al server INDI e/o ai suoi device una sola volta, subito dopo l'istanziazione del modulo (`Controller::loadModule()`), senza che questo venga più riconsiderato a una successiva riconnessione manuale. Un modulo che ha bisogno di un proprio passo di avvio una tantum lo sovrascrive a sua volta, ma **deve** chiamare prima l'implementazione del parent, altrimenti la connessione all'avvio smette silenziosamente di avvenire per lui:

```cpp
// src/modules/allsky/allsky.cpp
void Allsky::onAfterInit(void)
{
    IndiModule::onAfterInit();
    checkArchives();
};
```

```cpp
// src/modules/parkmanager/parkmanager.cpp
void Parkmanager::onAfterInit(void)
{
    IndiModule::onAfterInit();
}
```

La sovrascrittura di `Parkmanager` non fa nulla oltre al richiamo del parent stesso — esiste solo perché chi cerca "cosa succede all'avvio" trovi una sovrascrittura esplicita e ricercabile, invece di chiedersi se il comportamento sia stato dimenticato.

{{% notice style="info" title="Non trattati qui: killMe, sendDump, getModuleInfo, getAvailableModuleLibs, getHelpContent, setMinFreePercent" %}}
Anche questi vivono su `Basemodule`, ma sono la API propria del **controller** per gestire un'istanza di modulo dall'esterno (elencarla, interrogarne i metadati, scaricarla, impostare la soglia del disco qui sopra) — nessun modulo del core li chiama mai su se stesso. Appartengono al lato controller/architettura della documentazione, non a "cosa può fare un modulo", che è l'ambito di questo capitolo.
{{% /notice %}}
