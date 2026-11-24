---
title: Requêtes entre modules au-delà d'otherModuleSetValue
weight: 30
description: "otherModuleRequestPropertyDump, otherModuleRequestProfileLoad, otherModuleCreateLine, et le couple RPC otherModuleQuery/onModuleQuery"
---

[La relation maître/esclave]({{% relref "../basics/master-slave.fr.md" %}}) couvre `otherModuleSetValue()` — un module qui écrit un seul élément sur un autre. `Basemodule` offre quatre autres helpers de requête pour les autres choses qu'un maître demande couramment à son esclave, toutes répondues de façon asynchrone à travers le même `onOtherModuleEvent()` déjà vu là-bas.

## `otherModuleRequestPropertyDump()` : récupérer tout l'état courant d'une propriété

`Planner` demande à `Navigator` de dumper sa propriété `actions` juste avant de commencer à la piloter, pour que son propre `onOtherModuleEvent()` puisse réagir à l'état réel plutôt que d'en supposer un :

```cpp
// src/modules/planner/planner.cpp, proceedToSlew()
otherModuleRequestPropertyDump(getString("slaves", "navigatormodule"), "actions");
```

## `otherModuleRequestProfileLoad()` : faire charger un profil précis à l'esclave en premier

Même principe qu'un `PL` que l'utilisateur cliquerait lui-même ([Profils et familles, côté C++]({{% relref "profiles-and-families.fr.md" %}})), mais demandé par le maître. `Sequencer` l'utilise deux fois, une par esclave auxiliaire, chacune résolvant quel profil demander à partir de ses propres données avant de le faire :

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

`Planner` utilise le même appel sur son esclave sequencer avant de lui confier une cible, en reprenant le profil choisi par l'utilisateur dans la grille de planification en direct :

```cpp
// src/modules/planner/planner.cpp, proceedToSlew()
otherModuleRequestProfileLoad(getString("slaves", "sequencemodule"), getString("liveplanning", "profile"));
```

## `otherModuleCreateLine()` : ajouter une ligne à une grille appartenant à un autre module

`Navigator` envoie la cible actuellement sélectionnée directement dans la grille `planning` propre à `Planner`, comme une nouvelle ligne, plutôt que de fixer chaque élément sur une ligne existante :

```cpp
// src/modules/navigator/navigator.cpp
QVariantMap eltData;
eltData["object"] = getString("target", "targetname");
eltData["ra"]      = getFloat("target", "targetra");
eltData["dec"]     = getFloat("target", "targetde");
eltData["profile"] = profile;
otherModuleCreateLine(getString("slaves", "plannermodule"), "planning", eltData);
```

## `otherModuleQuery()`/`onModuleQuery()` : poser une question, recevoir une réponse calculée

Les trois helpers ci-dessus *font* tous quelque chose sur l'autre module. `otherModuleQuery()` est différent — un appel RPC générique et nommé pour demander à un esclave de **calculer et renvoyer** quelque chose, sans charger de profil ni dupliquer ses données. `Planner` demande à `Sequencer` combien de temps un profil donné prendrait réellement à exécuter, avant de s'engager dans un slew :

```cpp
// src/modules/planner/planner.cpp, before slewing
otherModuleQuery(getString("slaves", "sequencemodule"), "profileduration",
{{"profile", getString("liveplanning", "profile")}});
```

L'esclave répond en surchargeant `onModuleQuery()` — chercher le nom de la requête, calculer, renvoyer une `QVariantMap` ; tout ce qui n'est pas traité retombe sur l'implémentation de base :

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

La réponse revient sous forme d'un événement `OST::EvType::qa`, livré au `onOtherModuleEvent()` du module demandeur exactement comme toute autre notification entre modules — relire le nom de la requête permet de distinguer les réponses en attente, puisqu'un module peut avoir plus d'une requête en vol à la fois :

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

{{% notice style="tip" title="Même schéma de drapeau d'attente que les réponses d'otherModuleSetValue" %}}
`mWaitingDuration` joue ici le même rôle que les drapeaux `mWaitingSequence`/`mWaitingNavigator` posés par [La relation maître/esclave]({{% relref "../basics/master-slave.fr.md" %}}) avant un simple `otherModuleSetValue()` — toute requête entre modules est répondue de façon asynchrone, donc le module demandeur doit toujours se souvenir de ce qu'il attend encore.
{{% /notice %}}
