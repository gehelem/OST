---
title: Richieste cross-modulo oltre otherModuleSetValue
weight: 30
description: "otherModuleRequestPropertyDump, otherModuleRequestProfileLoad, otherModuleCreateLine, e la coppia RPC otherModuleQuery/onModuleQuery"
---

[Relazione master/slave]({{% relref "../basics/master-slave.it.md" %}}) tratta `otherModuleSetValue()` — un modulo che scrive un singolo elemento su un altro. `Basemodule` offre altri quattro helper di richiesta per le altre cose che un master comunemente richiede al proprio slave, tutte risolte in modo asincrono tramite lo stesso `onOtherModuleEvent()` già visto lì.

## `otherModuleRequestPropertyDump()`: ottenere l'intero stato attuale di una proprietà

`Planner` chiede a `Navigator` di fare il dump della propria proprietà `actions` subito prima di iniziare a pilotarla, così il proprio `onOtherModuleEvent()` può reagire allo stato in cui essa si trova effettivamente, piuttosto che supporne uno:

```cpp
// src/modules/planner/planner.cpp, proceedToSlew()
otherModuleRequestPropertyDump(getString("slaves", "navigatormodule"), "actions");
```

## `otherModuleRequestProfileLoad()`: far caricare prima allo slave un profilo specifico

Stessa forma di un `PL` che l'utente cliccherebbe da solo ([Profili e famiglie, il lato C++]({{% relref "profiles-and-families.it.md" %}})), ma richiesto dal master. `Sequencer` lo usa due volte, una per ogni slave ausiliario, risolvendo ogni volta dai propri dati quale profilo richiedere prima di chiedere:

```cpp
// src/modules/sequencer/sequencer.cpp, SMFocusing()
QString focusProfile = getGridString("focusprofiles", "profile", "filter", QString::number(mCurrentFilterIndex));
if (focusProfile.isEmpty())
    focusProfile = getString("focusparameters", "focusprofile");
if (!focusProfile.isEmpty())
    otherModuleRequestProfileLoad(getString("slaves", "focusmodule"), focusProfile);
```

```cpp
// src/modules/sequencer/sequencer.cpp, SMGuideStarting()
QString guideProfile = getString("guideparameters", "guideprofile");
if (!guideProfile.isEmpty())
    otherModuleRequestProfileLoad(getString("slaves", "guidermodule"), guideProfile);
```

`Planner` usa la stessa chiamata sul proprio slave sequencer prima di consegnargli un target, scegliendo il profilo che l'utente ha selezionato nella griglia di pianificazione live:

```cpp
// src/modules/planner/planner.cpp, proceedToSlew()
otherModuleRequestProfileLoad(getString("slaves", "sequencemodule"), getString("liveplanning", "profile"));
```

## `otherModuleCreateLine()`: aggiungere una riga a una griglia posseduta da un altro modulo

`Navigator` invia direttamente il target attualmente selezionato nella griglia `planning` di `Planner`, come una nuova riga, piuttosto che impostare ogni elemento su una riga esistente:

```cpp
// src/modules/navigator/navigator.cpp
QVariantMap eltData;
eltData["object"] = getString("target", "targetname");
eltData["ra"]      = getFloat("target", "targetra");
eltData["dec"]     = getFloat("target", "targetde");
eltData["profile"] = profile;
otherModuleCreateLine(getString("slaves", "plannermodule"), "planning", eltData);
```

## `otherModuleQuery()`/`onModuleQuery()`: fare una domanda, ottenere una risposta calcolata

I tre helper sopra *fanno* tutti qualcosa sull'altro modulo. `otherModuleQuery()` è diverso — una chiamata RPC generica e nominata per chiedere a uno slave di **calcolare e restituire** qualcosa, senza caricare un profilo né duplicarne i dati. `Planner` chiede a `Sequencer` quanto tempo richiederebbe effettivamente un dato profilo per essere eseguito, prima di impegnarsi in uno slew:

```cpp
// src/modules/planner/planner.cpp, before slewing
otherModuleQuery(getString("slaves", "sequencemodule"), "profileduration",
{{"profile", getString("liveplanning", "profile")}});
```

Lo slave risponde sovrascrivendo `onModuleQuery()` — cerca il nome della query, calcola, restituisce una `QVariantMap`; qualsiasi cosa non gestita ricade sull'implementazione di base:

```cpp
// src/modules/sequencer/sequencer.cpp
QVariantMap Sequencer::onModuleQuery(const QString &queryName, const QVariantMap &params)
{
    if (queryName == "profileduration")
    {
        // Peek at a stored profile's "sequence" grid without loading it,
        // so this can be asked about any profile regardless of what is
        // currently active (e.g. by the planner, before starting a line).
        double totalSeconds = 0.0;
        QJsonObject obj;
        if (getDbProfile(getClassName(), params["profile"].toString(), obj))
        {
            // ... sums count*exposure across the stored grid ...
        }
        return { {"seconds", totalSeconds} };
    }
    return Basemodule::onModuleQuery(queryName, params);
}
```

La risposta viaggia indietro come un evento `OST::EvType::qa`, consegnato all'`onOtherModuleEvent()` del modulo richiedente esattamente come qualsiasi altra notifica cross-modulo — si rilegge il nome della query per distinguere tra risposte in sospeso diverse, dato che un modulo può avere più di una query in volo contemporaneamente:

```cpp
// src/modules/planner/planner.cpp, onOtherModuleEvent()
if (mod == getString("slaves", "sequencemodule") && ev == OST::EvType::qa && mWaitingDuration)
{
    QJsonObject q = data.toJsonValue().toObject()["q"].toObject();
    if (q["query"].toString() == "profileduration")
    {
        mWaitingDuration = false;
        double seconds = q["result"].toObject()["seconds"].toDouble();
        // ... decide whether there's still time to slew and shoot ...
    }
}
```

{{% notice style="tip" title="Stesso schema di flag in sospeso delle risposte di otherModuleSetValue" %}}
`mWaitingDuration` qui gioca lo stesso ruolo dei flag `mWaitingSequence`/`mWaitingNavigator` impostati in [Relazione master/slave]({{% relref "../basics/master-slave.it.md" %}}) prima di un semplice `otherModuleSetValue()` — ogni richiesta cross-modulo viene risolta in modo asincrono, quindi il modulo richiedente deve sempre ricordare cosa sta ancora aspettando.
{{% /notice %}}
