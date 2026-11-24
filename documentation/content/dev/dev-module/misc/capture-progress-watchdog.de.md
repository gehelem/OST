---
title: Was requestCapture() für dich einrichtet
weight: 90
description: "Die gemeinsame Property captureprogress und der Belichtungs-Timeout-Watchdog, vollständig automatisch"
---

[Ein Bild aufnehmen]({{% relref "../indi-modules/capture.de.md" %}}) behandelt `requestCapture()` selbst. Diese Seite handelt von etwas, das kostenlos mitgeliefert wird, ohne dass etwas aufgerufen werden muss: ein generischer Belichtungsfortschrittsbalken und Timeout-Watchdog, gemeinsam genutzt von jedem Imager-Modul, statt dass jedes seinen eigenen von Hand baut.

## `captureprogress`: faul erzeugt, bei der ersten Aufnahme

Beim ersten Lauf von `requestCapture()` auf einem gegebenen Modul erzeugt es eine eigene Property `captureprogress`, falls noch keine existiert — derselbe Stil der faulen Erzeugung wie bei [Properties dynamisch erzeugen]({{% relref "../basics/dynamic.de.md" %}}):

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

Es ist eine eigenständige Property, gerade *weil* sie kein Element auf `image` sein soll — der Kommentar erklärt warum: Das Frontend lädt die Vorschau bei jeder Aktualisierung der Property, zu der sie gehört, neu, sodass ein Fortschritts-Tick auf derselben Property wie das JPEG selbst die Vorschau bei jedem Tick flackern lassen würde.

## Der Watchdog: `CCD_EXPOSURE` für den Fortschritt, `CCD1` zum Zurücksetzen, ein Timer dazwischen

Vollständig aus `IndiModule::updateProperty()` gesteuert — der Wert von `CCD_EXPOSURE` selbst steuert Prozentsatz und Beschriftung von `exposureprogress`, während eine Belichtung ausstehend ist; `CCD1` (das ankommende Bild-BLOB) stoppt den Timer und setzt auf Idle zurück; wenn keines von beiden vor Belichtungszeit plus 5-Sekunden-Puffer eintritt, löst der Timer ein Timeout aus, das einen Fehler meldet und den Balken zurücksetzt:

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

Nichts davon — `onCaptureTimeout()`, `abortCapture()`, `formatCaptureDuration()` — ist von einem Modul aufrufbar: alle drei sind privat. Hier gibt es wirklich nichts aufzurufen; das Einzige, was ein Modulautor wissen muss, ist der einzige Weg, es versehentlich zu verlieren.

## Der einzige Weg, es zu verlieren: `updateProperty()` überschreiben, ohne die Elternmethode aufzurufen

[Der Geräteauswahl und Standard-INDI-Vektoren]({{% relref "../indi-modules/_index.de.md" %}}) markiert `updateProperty()` bereits als den einen Callback, den ein Modul direkt überschreibt (statt `onUpdateProperty()`), wenn es früheren Zugriff braucht — eine BLOB-Aufnahme ist der Hauptfall. Vergisst man den Aufruf der Elternmethode, verliert man sowohl die LOV-Aktualisierung von `devices.*` *als auch* diesen Watchdog, da beide in derselben Basismethode leben. `Dofassistant` nennt beide Gründe gleichzeitig, genau dort, wo es sie überschreibt:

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
