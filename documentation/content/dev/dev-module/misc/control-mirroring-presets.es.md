---
title: Espejos de control ya hechos para montura/focuser/cámara
weight: 70
description: "giveMeMountControls/giveMeAFocuser/giveMeCameraControls, y cómo desactivarlos mientras corre una rutina automatizada"
---

[Hacer espejo de una propiedad de device]({{% relref "../indi-modules/mirroring.es.md" %}}) muestra el mecanismo de espejo bidireccional hecho a mano para una sola propiedad. Para tres roles de device muy conocidos, `IndiModule` ofrece un paquete ya hecho que hace espejo de todo un conjunto conocido de vectores INDI estándar a la vez — sin necesidad de declarar ninguna propiedad en el lado propio del módulo, se crean sobre la marcha a medida que las propiedades INDI correspondientes van apareciendo de verdad.

## `giveMeMountControls()`: dirección, park/unpark, home, velocidad de slew, abort

```cpp
// src/modules/navigator/navigator.cpp / src/modules/parkmanager/parkmanager.cpp
giveMeMountControls();
```

Ambos la llaman directamente — no necesita primero `giveMeADevice("mount", ...)`, ni ningún rol particular declarado.

Un módulo que ejecuta su propia rutina automatizada de montura desactiva los controles en espejo durante su duración, para que un clic manual desde el panel del frontend no pueda pelear con un slew en curso — y los vuelve a activar en cada salida posible (éxito, fallo, abort por igual). El bucle de centrado de `Navigator` es el ejemplo real:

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

`enableMountControls()` reaparece en cada uno de los puntos de finalización propios de la rutina (solve con éxito, solve fallido, error de device, centrado terminado) — no solo en el abort explícito mostrado arriba.

## `giveMeAFocuser()`: dirección, posición, backlash, velocidad, inversión

```cpp
// src/modules/focus/focus.cpp, src/modules/inspector/inspector.cpp
giveMeAFocuser();
```

Independiente de `defineMeAsFocuser()` ([Familias ya hechas]({{% relref "../indi-modules/families.es.md" %}})) — `Focus` llama a ambos, pero `Inspector` llama a `giveMeAFocuser()` sola, sin ningún rol de focuser declarado en absoluto, puramente para dejar que su propia UI asistente de colimación maneje el focuser directamente.

Mismo patrón de desactivar/activar alrededor de la rutina que con la montura, esta vez protegiendo el propio barrido de autofoco de `Focus`:

```cpp
// src/modules/focus/focus.cpp, startCoarse()
// Issue #284 - a manual click on the focuser controls panel while
// this routine is in flight would fight its own focuser moves.
// startLoop() deliberately does NOT do this - manually nudging the
// focuser while a loop runs is the whole point of that mode.
disableFocusControls();
```

`enableFocusControls()` se vuelve a llamar en cada camino de salida del barrido (éxito, un fallo de lectura detectado temprano, abort) — incluso dentro de la propia gestión de abort de `startLoop()`, aunque `startLoop()` nunca los desactiva en primer lugar (el comentario de arriba explica por qué: mover el focuser a mano *durante* un loop es precisamente el sentido de ese modo).

## `giveMeCameraControls()`: temperatura/enfriamiento, binning, ROI de trama, controles de fabricante

```cpp
// src/modules/inspector/inspector.cpp
giveMeADevice("camera", "Camera", INDI::BaseDevice::CCD_INTERFACE);
giveMeCameraControls();
giveMeAFocuser();
```

`Inspector` es el único módulo del core que ejercita este hoy, declarando primero su propio device de cámara (a diferencia del par montura/focuser, este no llama a `giveMeADevice()` por ti).

{{% notice style="info" title="disableCameraControls()/enableCameraControls() todavía no tienen un uso real" %}}
Existen, con la misma firma e intención que el par montura/focuser de arriba, pero ningún módulo del core llama a ninguno de los dos hoy — `Inspector` nunca ejecuta una rutina automatizada que necesite bloquear sus controles de cámara frente a un clic manual.
{{% /notice %}}
