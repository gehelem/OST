---
title: Fertige Steuerungs-Spiegelungen für Mount/Fokussierer/Kamera
weight: 70
description: "giveMeMountControls/giveMeAFocuser/giveMeCameraControls, und ihre Deaktivierung, während eine automatisierte Routine läuft"
---

[Eine Geräte-Property spiegeln]({{% relref "../indi-modules/mirroring.de.md" %}}) zeigt den handgebauten, zweiseitigen Spiegelmechanismus für eine Property. Für drei bekannte Gerätetypen bietet `IndiModule` ein fertiges Bündel, das auf einmal einen ganzen bekannten Satz Standard-INDI-Vektoren spiegelt — ohne dass auf der Seite des Moduls selbst eine Property deklariert werden müsste, sie werden spontan erzeugt, sobald die passenden INDI-Properties tatsächlich auftauchen.

## `giveMeMountControls()`: Richtung, Park/Unpark, Home, Slew-Rate, Abbruch

```cpp
// src/modules/navigator/navigator.cpp / src/modules/parkmanager/parkmanager.cpp
giveMeMountControls();
```

Beide rufen es direkt auf — es braucht vorher weder `giveMeADevice("mount", ...)` noch irgendeine bestimmte deklarierte Rolle.

Ein Modul, das eine eigene automatisierte Mount-Routine ausführt, deaktiviert für deren Dauer die gespiegelten Steuerelemente, damit ein manueller Klick im Frontend-Panel nicht gegen einen laufenden Slew ankämpfen kann — und aktiviert sie dann bei jedem Ausgang wieder (Erfolg, Fehlschlag, Abbruch gleichermaßen). Die Zentrierschleife von `Navigator` ist das eigentliche Beispiel:

```cpp
// src/modules/navigator/navigator.cpp, "gototarget" handler
disableMountControls();
convertSelection();
...
slewToSelection();
```

```cpp
// src/modules/navigator/navigator.cpp, "abortnavigator" handler
releaseSolver();
...
enableMountControls();
```

`enableMountControls()` taucht an jedem einzelnen Abschlusspunkt der Routine erneut auf (erfolgreiches Solve, fehlgeschlagenes Solve, Gerätefehler, Zentrierung abgeschlossen) — nicht nur beim oben gezeigten expliziten Abbruch.

## `giveMeAFocuser()`: Richtung, Position, Backlash, Geschwindigkeit, Umkehrung

```cpp
// src/modules/focus/focus.cpp, src/modules/inspector/inspector.cpp
giveMeAFocuser();
```

Unabhängig von `defineMeAsFocuser()` ([Fertige Familien]({{% relref "../indi-modules/families.de.md" %}})) — `Focus` selbst ruft beide auf, aber `Inspector` ruft `giveMeAFocuser()` allein auf, ganz ohne deklarierte Fokussierer-Rolle, rein um der eigenen Kollimations-Assistenten-UI zu erlauben, den Fokussierer direkt zu steuern.

Dasselbe Deaktivieren/Aktivieren-um-die-Routine-Muster wie beim Mount, dieses Mal zum Schutz des eigenen Autofokus-Durchlaufs von `Focus`:

```cpp
// src/modules/focus/focus.cpp, startCoarse()
// Issue #284 - a manual click on the focuser controls panel while
// this routine is in flight would fight its own focuser moves.
// startLoop() deliberately does NOT do this - manually nudging the
// focuser while a loop runs is the whole point of that mode.
disableFocusControls();
```

`enableFocusControls()` wird auf jedem Ausgangspfad des Durchlaufs zurückgerufen (Erfolg, ein früh abgefangener Lesefehler, Abbruch) — auch innerhalb der eigenen Abbruchbehandlung von `startLoop()`, obwohl `startLoop()` selbst sie überhaupt nie deaktiviert (der Kommentar oben erklärt warum: den Fokussierer *während* einer Schleife manuell zu bewegen, ist genau der Sinn dieses Modus).

## `giveMeCameraControls()`: Temperatur/Kühlung, Binning, Frame-ROI, Hersteller-Steuerelemente

```cpp
// src/modules/inspector/inspector.cpp
giveMeADevice("camera", "Camera", INDI::BaseDevice::CCD_INTERFACE);
giveMeCameraControls();
giveMeAFocuser();
```

`Inspector` ist heute das einzige Core-Modul, das dies nutzt, und deklariert dabei zuerst sein eigenes Kameragerät (anders als bei den Mount-/Fokussierer-Spiegelungen ruft dieses hier `giveMeADevice()` nicht für dich auf).

{{% notice style="info" title="disableCameraControls()/enableCameraControls() haben noch keine echte Verwendung" %}}
Sie existieren, mit derselben Signatur und Absicht wie das Mount-/Fokussierer-Paar oben, aber heute ruft kein Core-Modul eine der beiden auf — `Inspector` führt nie eine automatisierte Routine aus, die ihre Kamerasteuerung vor einem manuellen Klick sperren müsste.
{{% /notice %}}
