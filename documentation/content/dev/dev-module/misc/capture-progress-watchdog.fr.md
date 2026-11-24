---
title: Ce que requestCapture() met en place pour vous
weight: 90
description: "La propriété partagée captureprogress et le chien de garde de timeout d'exposition, entièrement automatiques"
---

[Capturer une image]({{% relref "../indi-modules/capture.fr.md" %}}) couvre `requestCapture()` elle-même. Cette page porte sur ce qui vient avec, gratuitement, sans rien à appeler : une barre de progression d'exposition générique et un chien de garde de timeout, partagés par tous les modules imageurs plutôt que chacun refaisant le sien à la main.

## `captureprogress` : créée paresseusement, à la première capture

La première fois que `requestCapture()` tourne sur un module donné, elle crée une propriété `captureprogress` dédiée si aucune n'existe encore — même style de création paresseuse que [Créer des propriétés dynamiquement]({{% relref "../basics/dynamic.fr.md" %}}) :

```cpp
// libs/indimodule.cpp, requestCapture()
// Issue #276: shared exposure progress, generic across every imager
// module instead of each one hand-rolling its own (Sequencer still
// keeps its own sequence-wide one on top of this, see newExp()). Its
// own property, not an element on "image" - that one also carries
// the actual jpeg, and the frontend reloads the image on every
// update to the property it belongs to, so a per-frame progress tick
// was making the preview flicker on every update.
if (!getStore().contains("captureprogress"))
{
    OST::PropertyMulti* dynprop = new OST::PropertyMulti("captureprogress", "Capture progress", OST::ReadOnly,
            "Control", "", "000Control2225", false, false);
    createProperty(dynprop);
}
```

C'est une propriété à part spécifiquement pour ne *pas* être un élément sur `image` — le commentaire explique pourquoi : le frontend recharge l'aperçu à chaque mise à jour de la propriété qui le porte, donc faire avancer la progression sur la même propriété que le jpeg lui-même aurait fait clignoter l'aperçu à chaque tick.

## Le chien de garde : `CCD_EXPOSURE` pour la progression, `CCD1` pour la remettre à zéro, un timer entre les deux

Entièrement piloté depuis `IndiModule::updateProperty()` — la valeur de `CCD_EXPOSURE` pilote le pourcentage et le libellé d'`exposureprogress` pendant qu'une exposition est en cours ; `CCD1` (l'arrivée du BLOB d'image) arrête le timer et remet à l'état inactif ; si ni l'un ni l'autre ne survient avant la durée d'exposition plus une marge de 5 secondes, le timer déclenche un timeout qui rapporte une erreur et remet la barre à zéro :

```cpp
// libs/indimodule.cpp
// Issue #276 - CCD1 never arrived within exposure duration + 5s margin.
void IndiModule::onCaptureTimeout()
{
    logError("%1 - exposure timeout on %2", {QString("requestCapture"), mCaptureDeviceName});
    getEltPrg("captureprogress", "exposureprogress")->setPrgValue(0.0, false);
    getEltPrg("captureprogress", "exposureprogress")->setDynLabel("Timeout", true);
    setStateEvent(OST::Error, "timeout", "capturetimeout", "exposure timeout");
}
```

Rien de tout cela — `onCaptureTimeout()`, `abortCapture()`, `formatCaptureDuration()` — n'est appelable par un module : les trois sont privées. Il n'y a vraiment rien à appeler ici ; la seule chose que l'auteur d'un module doit connaître est l'unique façon de le perdre par accident.

## L'unique façon de le perdre : surcharger `updateProperty()` sans chaîner vers le parent

[Le sélecteur de device et les vecteurs INDI standards]({{% relref "../indi-modules/_index.fr.md" %}}) signale déjà `updateProperty()` comme l'unique callback qu'un module surcharge directement (plutôt que `onUpdateProperty()`) quand il a besoin d'un accès plus précoce — une capture BLOB étant le cas principal. Oublier de chaîner vers le parent perd à la fois le rafraîchissement de la LOV de `devices.*` *et* ce chien de garde, puisque les deux vivent dans la même méthode de base. `Dofassistant` énonce les deux raisons d'un coup, juste là où il la surcharge :

```cpp
// src/modules/dofassistant/dofassistant.cpp
void Dofassistant::updateProperty(INDI::Property property)
{
    // Chain up: IndiModule::updateProperty() refreshes devices.*'s own LOV
    // on a CONNECTION change, and runs the shared captureprogress/timeout
    // watchdog (issue #276) - skipping this silently loses both.
    IndiModule::updateProperty(property);
    ...
```
