---
title: Fertige manuelle Steuerungen
weight: 60
description: "giveMeAFocuser(): Spiegelung der rohen INDI-Steuerungseigenschaften eines Geräts als fertiges Bedienfeld, ohne Code zu schreiben"
---

Beispielmodul: [`hellofocuscontrols`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellofocuscontrols).

{{% notice style="warning" title="Nicht mit defineMeAsFocuser() zu verwechseln" %}}
Trotz des ähnlichen Namens hat dies nichts mit `defineMeAsFocuser()` aus [Fertige Familien]({{% relref "families.de.md" %}}) zu tun. Jenes deklariert die OST-seitige "focus"-Familie/Rolle (`parms`/`signals`/`actions`, verwendbar als Master/Slave- oder Sequencer-Ziel). `giveMeAFocuser()` hier ist ein völlig anderer, unabhängiger Mechanismus: eine generische Spiegelung der **rohen INDI-Steuerungseigenschaften** des Fokussierers, für ein manuelles Bedienfeld. Ein Modul kann das eine, das andere, beide oder keines davon verwenden — keines setzt das andere voraus oder impliziert es.
{{% /notice %}}

## Ein einziger Aufruf, ein ganzes Bedienfeld

```cpp
HelloFocusControls::HelloFocusControls(...)
    : IndiModule(...)
{
    giveMeAFocuser();
}
```

Diese eine Zeile registriert selbst `devices`."focuser"` (`giveMeADevice()` darunter, kein eigener Aufruf nötig) und schaltet für dieses Modul die Spiegelung einer festen Liste fokussiererbezogener INDI-Eigenschaften ein — Richtung, absolute/relative Position, Maximum, Sync, Abbruch, Umkehrung, Spiel (Umschalter + Schritte), Geschwindigkeit, Timer — sobald sie auf dem verbundenen Fokussierer erscheinen. Nichts weiter zu schreiben: `IndiModule`s eigene `newProperty()`/`updateProperty()` bauen und aktualisieren diese Spiegelung generisch, und `onExternalEventIndi()` (ebenfalls schon in `IndiModule`, vor dem eigenen `onExternalEvent()` des Moduls in der [Ereigniskette]({{% relref "../basics/overview.de.md" %}})) leitet jede Schreibaktion direkt an das Gerät weiter — keine JSON-Deklaration, kein `onExternalEvent`-Code, für nichts davon.

`giveMeMountControls()` und `giveMeCameraControls()` folgen genau demselben Prinzip für eine Montierung und eine Kamera, jeweils mit ihrer eigenen festen Eigenschaftsliste — siehe `IndiModule`s eigenen Header für alle drei vollständigen Listen. `giveMeCameraControls()` ist die einzige Ausnahme, die **nicht** ihr eigenes Gerät registriert: fast jedes Imager-Modul ruft bereits selbst `giveMeADevice("camera", ...)` auf, oft unter eigenem Label.

{{% notice style="info" title="Schreibvorgänge umgehen sendModNewSwitch()/Number() absichtlich" %}}
Die obige Weiterleitung spricht über die native `INDI::BaseClient`-API mit dem Gerät (`dp.getSwitch()`/`getNumber()` + `sendNewSwitch()`/`sendNewNumber()`), nicht über die in [Auf das Gerät einwirken]({{% relref "device-actions.de.md" %}}) gesehenen Helfer `sendModNewSwitch()`/`sendModNewNumber()`: diese erzwingen ihre eigene Exklusivitätsbehandlung, was jedes andere Element einer Eigenschaft wie `TELESCOPE_PARK` löschen würde, sobald eines ausgeschaltet wird — genau die Art von "lesen, eines ändern, den ganzen Vektor zurücksenden"-Abkürzung, vor der dieses Kapitel bei einer Eigenschaft warnt, bei der mehrere Elemente gleichzeitig zählen.
{{% /notice %}}

## Das Bedienfeld während einer automatisierten Routine sperren

```cpp
void HelloFocusControls::onExternalEvent(OST::ExtEvent event)
{
    if (event.eltkey == "simulatebusy" && getBool(event.prpkey, event.eltkey))
    {
        disableFocusControls();
        // ... laufende Routine ...
        enableFocusControls();
    }
}
```

`disableFocusControls()`/`enableFocusControls()` sperren/entsperren auf der Client-Seite auf einmal alle gespiegelten Fokussierer-Steuerungseigenschaften als nur lesbar — ohne Wirkung, wenn `giveMeAFocuser()` nie aufgerufen wurde oder noch keine dieser Eigenschaften existiert. Das echte Core-Modul `Focus` ruft sie um seine eigenen Autofocus-/Loop-Sequenzen herum auf, aus demselben Grund, aus dem [Eine Eigenschaft während eines lang laufenden Vorgangs sperren]({{% relref "families.de.md" %}}) `parms` sperrt: Ein manueller Klick auf das obige Bedienfeld darf eine bereits laufende Routine nicht stören. `giveMeMountControls()`/`giveMeCameraControls()` haben jeweils ihr eigenes `disable`/`enable`-Paar, unabhängig von diesem.
