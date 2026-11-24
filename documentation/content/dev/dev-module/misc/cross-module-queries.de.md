---
title: Modulübergreifende Anfragen jenseits von otherModuleSetValue
weight: 30
description: "otherModuleRequestPropertyDump, otherModuleRequestProfileLoad, otherModuleCreateLine und das RPC-Paar otherModuleQuery/onModuleQuery"
---

[Master/Slave-Beziehung]({{% relref "../basics/master-slave.de.md" %}}) behandelt `otherModuleSetValue()` — ein Modul schreibt ein einzelnes Element eines anderen. `Basemodule` bietet vier weitere Anfrage-Hilfsmittel für die anderen Dinge, die ein Master üblicherweise von seinem Slave braucht, alle asynchron beantwortet über dasselbe `onOtherModuleEvent()`, das dort bereits vorkam.

## `otherModuleRequestPropertyDump()`: den gesamten aktuellen Zustand einer Property holen

`Planner` bittet `Navigator`, seine Property `actions` zu dumpen, kurz bevor er beginnt, sie zu steuern, damit sein eigenes `onOtherModuleEvent()` auf den tatsächlichen Zustand reagieren kann, statt einen anzunehmen:

```cpp
// src/modules/planner/planner.cpp, proceedToSlew()
otherModuleRequestPropertyDump(getString("slaves", "navigatormodule"), "actions");
```

## `otherModuleRequestProfileLoad()`: den Slave zuerst ein bestimmtes Profil laden lassen

Dieselbe Form wie ein `PL`, den der Benutzer selbst klicken würde ([Profile und Familien, die C++-Seite]({{% relref "profiles-and-families.de.md" %}})), aber vom Master angefordert. `Sequencer` nutzt es zweimal, je einmal pro Hilfs-Slave, wobei jeweils aus eigenen Daten ermittelt wird, welches Profil angefragt werden soll, bevor gefragt wird:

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

`Planner` verwendet denselben Aufruf auf seinem Sequencer-Slave, bevor er ihm ein Ziel übergibt, wobei das Profil gewählt wird, das der Benutzer im Live-Planungsraster ausgewählt hat:

```cpp
// src/modules/planner/planner.cpp, proceedToSlew()
otherModuleRequestProfileLoad(getString("slaves", "sequencemodule"), getString("liveplanning", "profile"));
```

## `otherModuleCreateLine()`: eine Zeile an ein Grid anhängen, das einem anderen Modul gehört

`Navigator` schickt das aktuell ausgewählte Ziel direkt in `Planner`s eigenes `planning`-Grid, als neue Zeile, statt die Elemente einer bestehenden Zeile zu setzen:

```cpp
// src/modules/navigator/navigator.cpp
QVariantMap eltData;
eltData["object"] = getString("target", "targetname");
eltData["ra"]      = getFloat("target", "targetra");
eltData["dec"]     = getFloat("target", "targetde");
eltData["profile"] = profile;
otherModuleCreateLine(getString("slaves", "plannermodule"), "planning", eltData);
```

## `otherModuleQuery()`/`onModuleQuery()`: eine Frage stellen, eine berechnete Antwort zurückerhalten

Die drei Hilfsmittel oben *tun* alle etwas am anderen Modul. `otherModuleQuery()` ist anders — ein generischer, benannter RPC-Aufruf, mit dem ein Slave gebeten wird, etwas zu **berechnen und zurückzugeben**, ohne ein Profil zu laden oder dessen Daten zu duplizieren. `Planner` fragt `Sequencer`, wie lange ein bestimmtes Profil tatsächlich laufen würde, bevor er sich auf einen Slew festlegt:

```cpp
// src/modules/planner/planner.cpp, before slewing
otherModuleQuery(getString("slaves", "sequencemodule"), "profileduration",
{{"profile", getString("liveplanning", "profile")}});
```

Der Slave antwortet, indem er `onModuleQuery()` überschreibt — den Abfragenamen nachschlagen, berechnen, eine `QVariantMap` zurückgeben; alles Unbehandelte fällt an die Basisimplementierung durch:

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

Die Antwort reist als `OST::EvType::qa`-Ereignis zurück, zugestellt an das `onOtherModuleEvent()` des anfragenden Moduls, genau wie jede andere modulübergreifende Benachrichtigung — der Abfragename wird zurückgelesen, um ausstehende Antworten voneinander zu unterscheiden, da ein Modul mehr als eine Abfrage gleichzeitig offen haben kann:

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

{{% notice style="tip" title="Dasselbe Pending-Flag-Muster wie bei den eigenen Antworten von otherModuleSetValue" %}}
`mWaitingDuration` spielt hier dieselbe Rolle wie die Flags `mWaitingSequence`/`mWaitingNavigator`, die [Master/Slave-Beziehung]({{% relref "../basics/master-slave.de.md" %}}) vor einem einfachen `otherModuleSetValue()` setzt — jede modulübergreifende Anfrage wird asynchron beantwortet, also muss sich das anfragende Modul immer merken, worauf es noch wartet.
{{% /notice %}}
