---
title: Mensajes Cliente → Servidor
weight: 50
description: "Todos los mensajes JSON que los clientes pueden enviar al servidor OST"
---

## Formato de los mensajes

Cada mensaje es un objeto JSON con **una única clave de primer nivel** que identifica el comando. El valor es un objeto cuya estructura depende del comando.

Todas las claves de comandos de cliente están en **MAYÚSCULAS** (ej. `DU`, `SV`, `SA`, `GC`).

---

## Índice de comandos

| Clave | Descripción |
|---|---|
| [`DU`](#du) | Solicitar el dump completo |
| [`XX`](#xx) | Heartbeat / keepalive |
| [`LO`](#lo) | Conexión |
| [`IL`](#il) | Cambiar el idioma |
| [`SV`](#sv) | Enviar el valor de un solo elemento |
| [`SA`](#sa) | Enviar todos los valores de elementos |
| [`DP`](#dp) | Solicitar el dump de una propiedad |
| [`I1`](#i1) | Clic en preicon1 de propiedad |
| [`I2`](#i2) | Clic en preicon2 de propiedad |
| [`I3`](#i3) | Clic en posticon1 de propiedad |
| [`I4`](#i4) | Clic en posticon2 de propiedad |
| [`J1`](#j1) | Clic en preicon de elemento |
| [`J2`](#j2) | Clic en posticon de elemento |
| [`PL`](#pl) | Cargar un perfil |
| [`PS`](#ps) | Guardar un perfil |
| [`GC`](#gc) | Crear una línea de cuadrícula |
| [`GU`](#gu) | Actualizar una línea de cuadrícula |
| [`GD`](#gd) | Eliminar una línea de cuadrícula |
| [`GF`](#gf) | Seleccionar una línea de cuadrícula |
| [`GH`](#gh) | Subir una línea de cuadrícula |
| [`GB`](#gb) | Bajar una línea de cuadrícula |
| [`GR`](#gr) | Restablecer (vaciar) la cuadrícula |
| [`CL`](#cl) | Cargar una configuración de módulos |
| [`CS`](#cs) | Guardar la configuración actual |
| [`CD`](#cd) | Eliminar una configuración guardada |
| [`CE`](#ce) | Crear una configuración guardada vacía |
| [`CA`](#ca) | Añadir/actualizar un módulo de una configuración guardada |
| [`CK`](#ck) | Eliminar un módulo de una configuración guardada |
| [`CU`](#cu) | Actualizar el setup de equipo/ópticas de una configuración guardada |
| [`FS`](#fs) | Elegir la carpeta de archivos vigilada |
| [`FA`](#fa) | Añadir o quitar un elemento del webroot de la selección de exportación |
| [`FC`](#fc) | Vaciar la selección de exportación |
| [`FZ`](#fz) | Comprimir la selección de exportación actual, como un nuevo trabajo |
| [`ML`](#ml) | Cargar un módulo |
| [`MK`](#mk) | Descargar un módulo |
| [`MR`](#mr) | Releer las bibliotecas de módulos instaladas |
| [`LP`](#lp) | Purgar los mensajes registrados de uno o varios emisores |
| [`QY`](#qy) | Consultar un módulo (mecanismo inter-módulo, no pensado para el cliente) |
| [`YA`](#indi) | Iniciar el servidor INDI embebido |
| [`YZ`](#indi) | Detener el servidor INDI embebido |
| [`YL`](#indi) | Cargar un driver INDI |
| [`YR`](#indi) | Recargar un driver INDI |
| [`YS`](#indi) | Detener un driver INDI |
| [`YC`](#indi) | Conectar el dispositivo de un driver INDI |
| [`YD`](#indi) | Desconectar el dispositivo de un driver INDI |
| [`YT`](#indi) | Matar un proceso INDI en bruto a nivel de OS (diagnóstico) |
| [`YX`](#indi) | Escanear el hardware USB conectado e iniciar los drivers correspondientes |
| [`YQ`](#indi) | Listar los dispositivos USB-serie conectados para emparejamiento manual |
| [`YW`](#indi) | Confirmar el driver de un dispositivo USB-serie |
| [`YV`](#indi) | Eliminar el emparejamiento de un dispositivo USB-serie |
| [`YE`](#indi) | Iniciar un equipo (drivers y dispositivos) |
| [`YF`](#indi) | Detener un equipo |

---

Todos los mensajes dirigidos a un módulo o a una propiedad usan la siguiente envoltura:

```json
{
  "COMANDO": {
    "m": {
      "NombreDelModulo": {
        "p": {
          "nombreDeLaPropiedad": { ... }
        }
      }
    }
  }
}
```

donde `m` designa *modules* y `p` designa *properties*.

---

## Gestión de sesión

### `DU` — Solicitar el dump completo {#du}

Debe enviarse inmediatamente tras la conexión. El servidor responde con un mensaje `d` que contiene todos los módulos.

```json
{ "DU": { "language": "es" } }
```

| Campo | Descripción |
|---|---|
| `language` | Idioma preferido para las etiquetas traducidas (`"en"`, `"fr"`, etc.) |

---

### `XX` — Heartbeat {#xx}

Enviar cada 30 segundos para mantener la conexión activa. El servidor responde con `xx`.

```json
{ "XX": {} }
```

---

### `LO` — Conexión {#lo}

Requerido cuando el servidor tiene activado el control de acceso (`grant-client` vale `"-1"` en la respuesta dump).

```json
{
  "LO": {
    "user": "username",
    "pw": "password",
    "language": "es"
  }
}
```

---

### `IL` — Cambiar el idioma {#il}

Modifica el idioma de las etiquetas traducidas sin reconectar.

```json
{ "IL": { "language": "es" } }
```

---

## Actualización de los valores de propiedad

### `SV` — Enviar el valor de un solo elemento {#sv}

A usar cuando `directedit` es `true` en el elemento — envía inmediatamente el valor de un solo elemento. Sobre un elemento con `directedit: false` el backend lo rechaza (error en el log del módulo, no se aplica nada): usar `SA` en su lugar.

```json
{
  "SV": {
    "m": {
      "Focus": {
        "p": {
          "parameters": {
            "e": {
              "iterations": 7
            }
          }
        }
      }
    }
  }
}
```

`e` contiene un único par `nombreElemento: valor`.

---

### `SA` — Enviar todos los valores de elementos {#sa}

Usado para enviar todos los elementos editables de una propiedad de una vez (ej. desde un formulario). También usado cuando `directedit` es `false`.

```json
{
  "SA": {
    "m": {
      "Focus": {
        "p": {
          "parameters": {
            "e": {
              "iterations": 7,
              "exposure": 3.5,
              "active": true
            }
          }
        }
      }
    }
  }
}
```

{{% notice style="warning" title="Enviar siempre todos los elementos" %}}
Un `SA` debe incluir todos los elementos editables de la propiedad. Si falta uno solo, el backend no aplica absolutamente nada — ni siquiera los elementos presentes — y registra una advertencia en el servidor (visible para el cliente mediante un mensaje `l`). No es un caso a gestionar con una degradación elegante: indica un error en el cliente, que siempre debe enviar el conjunto completo de elementos.
{{% /notice %}}

---

### `DP` — Solicitar el dump de una propiedad {#dp}

Pide al servidor que reenvíe el estado completo de una propiedad, como si acabara de (re)cargarse — útil para forzar la actualización de una propiedad que un cliente sospecha desincronizada, sin recargar todo el módulo. El servidor responde con un mensaje [`ap`]({{% relref "server-messages.es.md" %}}#ap) para esa sola propiedad.

```json
{
  "DP": {
    "m": {
      "Focus": {
        "p": {
          "parameters": {}
        }
      }
    }
  }
}
```

Sin campo `e`: `DP` afecta a toda la propiedad, no a un elemento concreto.

---

## Acciones sobre los iconos {#icon-actions}

`preicon1`/`preicon2`/`posticon1`/`posticon2` (propiedades) y `preicon`/`posticon` (elementos, ver [Modelo de datos]({{% relref "structure.es.md" %}})) no son decoraciones: cada una es una **acción clicable**. Un valor no vacío es el nombre del icono de Google Fonts (Material Icons) a mostrar; al hacer clic en el icono mostrado se envía el comando correspondiente de abajo, **sin ningún valor ni parámetro** — un payload vacío que simplemente apunta a la propiedad (o al elemento). Lo que la acción hace realmente en el servidor (guardar un perfil, cargar un perfil, lanzar un proceso...) depende enteramente del módulo; la única tarea del cliente es mostrar el icono y reenviar el clic tal cual.

Una **cadena vacía significa que no hay ningún icono** en ese lugar — nada que mostrar, y por tanto nada que hacer clic ni que enviar. No mostrar un marcador de posición ni conectar un manejador de clic para un campo de icono vacío.

### `I1` — Clic en preicon1 de propiedad {#i1}

```json
{
  "I1": {
    "m": {
      "Focus": {
        "p": {
          "saveprofile": {}
        }
      }
    }
  }
}
```

### `I2` — Clic en preicon2 de propiedad {#i2}

```json
{
  "I2": {
    "m": {
      "Focus": {
        "p": {
          "loadprofile": {}
        }
      }
    }
  }
}
```

### `I3` — Clic en posticon1 de propiedad {#i3}

Misma estructura que `I1` / `I2`.

### `I4` — Clic en posticon2 de propiedad {#i4}

Misma estructura que `I1` / `I2`.

---

### `J1` — Clic en preicon de elemento {#j1}

```json
{
  "J1": {
    "m": {
      "Focus": {
        "p": {
          "devices": {
            "e": {
              "myDevice": {}
            }
          }
        }
      }
    }
  }
}
```

### `J2` — Clic en posticon de elemento {#j2}

Misma estructura que `J1`.

---

## Gestión de perfiles

### `PL` — Cargar un perfil {#pl}

```json
{
  "PL": {
    "m": {
      "Focus": {
        "profile": "myProfile"
      }
    }
  }
}
```

El servidor responde con un mensaje `fl` (perfil cargado) y luego envía los valores de propiedades actualizados.

{{% notice style="note" title="Un `fc` transitorio precede a `fl`" %}}
El servidor envía un mensaje [`fc`]({{% relref "server-messages.es.md" %}}#fs) (modificaciones no guardadas) justo antes de `fl`, como paso intermedio de la carga del perfil, antes de que los valores de la propiedad cambien realmente. Un cliente que reaccione a `fc` mostrando un indicador de "modificaciones no guardadas" lo verá parpadear brevemente y autocorregirse en cuanto llegue `fl` justo después — es lo esperado, no un error.
{{% /notice %}}

---

### `PS` — Guardar un perfil {#ps}

```json
{
  "PS": {
    "m": {
      "Focus": {
        "profile": "myProfile"
      }
    }
  }
}
```

El servidor responde con un mensaje `fs` (perfil guardado).

---

## Operaciones sobre cuadrículas

Los comandos de cuadrícula apuntan a una propiedad específica dentro de un módulo. Todos usan la envoltura `m` / `p`.

### `GC` — Crear una línea de cuadrícula {#gc}

Añade una nueva línea a la cuadrícula con los valores de elementos proporcionados.

```json
{
  "GC": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "e": {
              "target": "M31",
              "exposure": 120,
              "count": 10
            }
          }
        }
      }
    }
  }
}
```

El servidor responde con un mensaje `gc` confirmando el índice de la nueva línea.

{{% notice style="note" title="Aplique cada `ea` tal cual llega — nada que cuestionarse" %}}
Crear una línea de cuadrícula aplica primero los valores enviados a los elementos base de la propiedad, luego añade la fila y emite `gc`. Esto puede requerir más de un mensaje `ea` (uno por cada elemento base modificado, enviados uno tras otro — enviar `target`/`exposure`/`count` como en el ejemplo de arriba produce tres mensajes `ea` distintos antes del `gc` final), pero un cliente nunca necesita saber ni predecir ese número: el servidor solo envía exactamente lo necesario para mantener correcto el datastore del cliente, ni más ni menos (ver [Principios de arquitectura del cliente]({{% relref "client-pattern.es.md" %}})). Aplique cada mensaje tal como llega, como hace siempre, y el resultado es correcto sea cual sea el número de mensajes recibidos.

El único efecto visible: una propiedad que muestra a la vez sus elementos base y su cuadrícula (`showElts` y `showGrid` ambos activos — combinación poco habitual) parpadeará a través de estos estados intermedios antes de que aparezca la nueva fila. Este es el estado real del datastore, no un error, y se resuelve solo — no hace falta filtrarlo ni hacer polling para evitarlo.
{{% /notice %}}

---

### `GU` — Actualizar una línea de cuadrícula {#gu}

Actualiza una línea específica (índice base cero `i`) con nuevos valores de elementos.

```json
{
  "GU": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 1,
            "e": {
              "target": "M42",
              "exposure": 60
            }
          }
        }
      }
    }
  }
}
```

---

### `GD` — Eliminar una línea de cuadrícula {#gd}

Elimina la línea en el índice `i` (base cero).

```json
{
  "GD": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 0
          }
        }
      }
    }
  }
}
```

---

### `GF` — Seleccionar una línea de cuadrícula {#gf}

Solicita al servidor que cargue una línea de la cuadrícula en los elementos editables de la propiedad (usado al hacer clic en una línea para editarla).

```json
{
  "GF": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 2
          }
        }
      }
    }
  }
}
```

---

### `GH` — Subir una línea de cuadrícula {#gh}

Desplaza la línea en el índice `i` una posición hacia arriba.

```json
{
  "GH": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 3
          }
        }
      }
    }
  }
}
```

---

### `GB` — Bajar una línea de cuadrícula {#gb}

Desplaza la línea en el índice `i` una posición hacia abajo.

```json
{
  "GB": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 2
          }
        }
      }
    }
  }
}
```

---

### `GR` — Restablecer la cuadrícula {#gr}

Vacía por completo la cuadrícula de una propiedad (todas las filas eliminadas) — no una sola fila como `GD`. El servidor difunde [`gr`]({{% relref "server-messages.es.md" %}}#gr) en respuesta.

```json
{
  "GR": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {}
        }
      }
    }
  }
}
```

Sin campo `i`: `GR` afecta a toda la cuadrícula, no a una fila concreta.

---

## Ciclo de vida de los módulos

### `CL` — Cargar una configuración {#cl}

Carga todos los módulos de una configuración guardada (lista en `controllerdata.availableconfs`, ver [Controlador]({{% relref "controller.es.md" %}})), y luego inicia los drivers de su equipo de la misma forma en que lo haría [`YE`](#indi) — ver [Setups de configuración]({{% relref "controller.es.md" %}}#configuration-setups). Una configuración sin equipo definido no inicia ningún driver, y el servidor registra una advertencia en su lugar.

```json
{ "CL": { "name": "modules" } }
```

---

### `CS` — Guardar la configuración actual {#cs}

Registra el conjunto de módulos actualmente cargados con el nombre indicado (`GlobalDatastore` nunca se incluye).

```json
{ "CS": { "name": "modules" } }
```

`setup` (opcional) es el setup de la configuración: una fila `equipments` y dos filas `optics`, por nombre. Se guarda cuando `equipment` no está vacío; sin él, se conserva el setup guardado. Ver [Setups de configuración]({{% relref "controller.es.md" %}}#configuration-setups).

```json
{ "CS": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `CD` — Eliminar una configuración guardada {#cd}

Elimina una configuración guardada (y su eventual setup) de la base de datos del servidor. No afecta a lo que está actualmente cargado/en ejecución - solo desaparece el registro guardado. Si la configuración eliminada era `controllerdata.currentconf`, ese campo se vacía (cadena vacía).

```json
{ "CD": { "name": "modules" } }
```

---

### `CE` — Crear una configuración vacía {#ce}

Crea una nueva configuración guardada sin módulos - a diferencia de `CS`, que siempre guarda lo que está cargado actualmente, esto escribe directamente un registro vacío, para poder construir la configuración después con `CA` sin perturbar lo que esté funcionando. Se rechaza (con un error en el registro del servidor) si ya existe una configuración con ese nombre.

`setup`, misma forma que el de `CS`, es obligatorio: una configuración sin módulos solo existe a través de su registro de setup (`equipment`/`optic`/`guideoptic`), por lo que un `setup.equipment` no vacío es obligatorio - de lo contrario la solicitud se rechaza.

```json
{ "CE": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `CA` — Añadir/actualizar un módulo de una configuración {#ca}

Añade o actualiza un módulo (`label`/`type`/`profile`, mismos campos que `ML`/`availableconfs`) de una configuración guardada directamente, sin cargarla ni afectar a la instancia de módulo que esté actualmente en ejecución con ese mismo label en otro sitio. `label` y `type` son obligatorios; `profile` puede estar vacío.

```json
{ "CA": { "name": "Sim", "label": "guider", "type": "guider", "profile": "default" } }
```

---

### `CK` — Eliminar un módulo de una configuración {#ck}

Elimina un módulo (por `label`) de una configuración guardada directamente, misma lógica que `CA` arriba.

```json
{ "CK": { "name": "Sim", "label": "guider" } }
```

---

### `CU` — Actualizar el setup de una configuración {#cu}

Actualiza solo el setup `equipment`/`optic`/`guideoptic` de una configuración guardada (misma forma que el de `CS`), sin afectar a su lista de módulos ni a la sesión en curso. `setup.equipment` es obligatorio - de lo contrario la solicitud se rechaza, misma regla que `CE`.

```json
{ "CU": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `ML` — Cargar un módulo {#ml}

Pide al servidor que cargue dinámicamente un módulo. Estos comandos se dirigen al controlador: el payload **no** usa la envoltura `m`/`p`.

```json
{ "ML": { "lib": "focus", "label": "MyFocuser", "profile": "default" } }
```

| Campo | Descripción |
|---|---|
| `lib` | Biblioteca del módulo, **sin** el prefijo `libost` (lo añade el servidor): `focus` para `libostfocus`. Las bibliotecas disponibles son las claves de `controllerdata.libraries` |
| `label` | Etiqueta de esta instancia; el **nombre del módulo** es esa etiqueta sin espacios. Si ya hay cargado un módulo con ese nombre, la petición se rechaza |
| `profile` | Nombre del perfil a cargar (opcional) |

{{% notice style="warning" title="No pasar tal cual una clave de controllerdata.libraries" %}}
Las claves de `controllerdata.libraries` ya están prefijadas (`libostfocus`, `libostdummy`...). El servidor vuelve a anteponer `libost` incondicionalmente, así que reenviar una clave tal cual la duplica y falla:

```json
{ "ML": { "lib": "libostdummy", "label": "MyDummy" } }
```
```
Error loading library MyDummy - Cannot load library libostlibostdummy: cannot open shared object file: No such file or directory
```

Quitar primero el prefijo `libost` de la clave (misma transformación de la que depende la convención de claves de `profiles`, ver [Datos del controlador]({{% relref "controller.es.md" %}})):

```json
{ "ML": { "lib": "dummy", "label": "MyDummy" } }
```
{{% /notice %}}

---

### `MK` — Descargar un módulo {#mk}

Pide al servidor que descargue un módulo en ejecución, designado por su nombre.

```json
{ "MK": { "name": "MyFocuser" } }
```

`GlobalDatastore` no puede descargarse: la petición se rechaza (mensaje de error en los logs).

---

### `MR` — Releer las bibliotecas de módulos instaladas {#mr}

Pide al servidor que vuelva a leer la descripción de cada biblioteca de módulo instalada y que publique de nuevo `controllerdata.libraries`. Sin contenido.

```json
{ "MR": {} }
```

Al arrancar, el servidor solo lee una vez la descripción de cada biblioteca: se guarda en su base de datos (tabla `MODULELIBS`) y solo se vuelve a leer para una biblioteca nueva o modificada (tamaño, fecha de modificación), o tras una actualización del servidor; una biblioteca desaparecida se olvida. `MR` las vuelve a leer todas, diga lo que diga la base — por ejemplo, para una biblioteca de módulo instalada o sustituida mientras el servidor funciona. Los módulos ya cargados no se ven afectados.

---

## Consultar un módulo

### `QY` — Consultar un módulo {#qy}

{{% notice style="warning" title="Comunicación inter-módulo, no una funcionalidad de cliente" %}}
`QY`/`qa` existe principalmente para que un módulo pueda hacerle una pregunta a otro módulo internamente (un módulo que llama a `Basemodule::otherModuleQuery()`, que pasa por este mismo mecanismo). Un cliente puede técnicamente enviar `QY` también — el sobre es idéntico — pero hoy no hay ningún caso de uso establecido del lado del cliente. Documentado aquí por exhaustividad, y porque será relevante cuando se documente cómo construir un módulo — no como algo sobre lo que un cliente deba construir una funcionalidad.
{{% /notice %}}

Mecanismo genérico de consulta/respuesta propio de cada módulo: hacer a un módulo una pregunta con nombre y parámetros, recibir una respuesta con nombre vía [`qa`]({{% relref "server-messages.es.md" %}}#qa). Qué nombres de consulta entiende realmente un módulo (si entiende alguno) depende enteramente de ese módulo — el protocolo solo define el sobre. Nótese: sin envoltorio `p` aquí, `QY` apunta al propio módulo, no a una de sus propiedades.

```json
{
  "QY": {
    "m": {
      "Sequencer": {
        "query": "profileduration",
        "params": { "profile": "default" }
      }
    }
  }
}
```

{{% notice style="note" title="Todavía poco que ver" %}}
Hoy solo el módulo `Sequencer` implementa una respuesta real (`profileduration`), usada internamente por el módulo Planner. Ningún otro módulo incluido responde de forma significativa a ningún nombre de consulta por ahora.
{{% /notice %}}

---

## Sistema de archivos

### `FS` — Elegir la carpeta vigilada {#fs}

Designa la carpeta cuya lista de archivos publica el servidor (ver [Sistema de archivos]({{% relref "controller.es.md" %}}#fichiers)). La ruta es **relativa al webroot**; la cadena vacía designa la raíz.

```json
{ "FS": { "folder": "/Sequencer/gam Cyg/LIGHT/Luminance" } }
```

El cambio es **global en el servidor** (todos los clientes ven la nueva lista). La ruta no se valida: una carpeta inexistente da una lista vacía.

### `FA` — Añadir o quitar un elemento de la selección de exportación {#fa}

Añade o quita una ruta del webroot (archivo o carpeta, misma convención que `folders`/`files`) de la selección de exportación global del servidor (ver [Exportación de archivos]({{% relref "controller.es.md" %}}#file-export)).

```json
{ "FA": { "item": "/Sequencer/gam Cyg/LIGHT/Luminance", "selected": true } }
```

### `FC` — Vaciar la selección de exportación {#fc}

```json
{ "FC": {} }
```

### `FZ` — Comprimir la selección de exportación {#fz}

Toma una instantánea de la selección actual e inicia un nuevo trabajo de compresión. La selección en sí no se modifica, así que se puede enviar otro `FZ` inmediatamente para un segundo trabajo independiente, a partir de la misma selección o de una ya ajustada.

```json
{ "FZ": {} }
```

---

## Registros

### `LP` — Purgar mensajes registrados {#lp}

Elimina toda entrada del historial registrada por uno o varios emisores - un módulo, pero también un contexto que no es un módulo, como `CT` (Controller) o el propio `GlobalDatastore`. El servidor responde enviando a cada cliente conectado su propio mensaje [`lr`]({{% relref "server-messages.es.md" %}}#lr), recién retraducido, con todo el historial restante - los clientes reemplazan toda su lista de registros en bloque en lugar de eliminar las entradas ellos mismos.

```json
{ "LP": { "sources": ["Focus", "CT"] } }
```

| Campo | Descripción |
|---|---|
| `sources` | Array de nombres de emisores (las mismas cadenas que aparecen en el campo `c` de una entrada de registro) cuyos mensajes deben eliminarse |

---

## Control del servidor INDI embebido {#indi}

De `YA` a `YD`, más `YX`, `YQ`, `YW` y `YV`, solo están disponibles cuando el servidor dispone de una instancia INDI embebida. `YT` es la excepción - ver más abajo.

| Comando | Descripción |
|---|---|
| `YA` | Iniciar el servidor INDI embebido |
| `YZ` | Detener el servidor INDI embebido |
| `YL` | Cargar un driver INDI (`{"YL": {"driver": "<binary>"}}`) |
| `YR` | Recargar un driver INDI (`{"YR": {"driver": "<binary>"}}`) |
| `YS` | Detener un driver INDI (`{"YS": {"driver": "<binary>"}}`) |
| `YC` | Conectar el dispositivo de un driver INDI (`{"YC": {"driver": "<binary>"}}`) |
| `YD` | Desconectar el dispositivo de un driver INDI (`{"YD": {"driver": "<binary>"}}`) |
| `YT` | Matar por PID un proceso en bruto `indiserver`/`indi_*` a nivel de OS (`{"YT": {"pid": <pid>}}`) |
| `YX` | Escanear el hardware USB conectado e iniciar todos los drivers que coincidan con un dispositivo conocido (`{"YX": {}}`) |
| `YQ` | Listar los dispositivos USB-serie actualmente conectados, para emparejamiento manual (`{"YQ": {}}`) |
| `YW` | Confirmar el driver de un dispositivo USB-serie (`{"YW": {"key": "<pairingKey>", "port": "<devnode>", "binary": "<binary>"}}`) |
| `YV` | Eliminar el emparejamiento de un dispositivo USB-serie (`{"YV": {"key": "<pairingKey>"}}`) |
| `YE` | Iniciar los drivers de un equipo y conectar sus dispositivos (`{"YE": {"name": "<nombre del equipo>"}}`) |
| `YF` | Detener los drivers de un equipo (`{"YF": {"name": "<nombre del equipo>"}}`) |

`YA` y `YZ` no tienen payload (`{"YA": {}}`). Para `YL`, `YR`, `YS`, `YC` y `YD`, `driver` es el campo `binary` de una entrada de `controllerdata.indidrivers`. Para `YT`, `pid` es el campo `pid` de una entrada de `controllerdata.systemwatcher.indiosprocesses`.

`YX`, `YQ`, `YW` y `YV` son los comandos de autodetección de hardware — ver [Autodetección de hardware]({{% relref "controller.es.md" %}}#hardware-auto-detect) para el panorama completo. En resumen: `YX` no tiene payload e inicia el driver que coincida con el hardware USB que encuentra, exactamente igual que haría `YL`. `YQ` (tampoco con payload) lista los dispositivos USB-serie en `controllerdata.serialdevices`, ya que un adaptador genérico no puede identificarse solo por su vendor/product id. `YW` registra el driver de un dispositivo: `key` y `port` provienen de los campos `pairingKey` y `devnode` de la entrada correspondiente de `controllerdata.serialdevices`, `binary` se elige de la misma forma que para `YL`. `YV` deshace un emparejamiento de `YW` solo con `key` - únicamente olvida el registro, un driver ya iniciado para ese dispositivo sigue funcionando (`YS` lo detiene por separado, si se desea).

`YE` y `YF` reciben el `name` de una fila de la cuadrícula `equipments` de GlobalDatastore. `YE` inicia el servidor INDI embebido si hace falta, inicia cada driver del equipo uno tras otro y conecta sus dispositivos. `YF` detiene esos drivers. El equipo iniciado está en `controllerdata.activeequipment` — ver [Equipos]({{% relref "controller.es.md" %}}#equipment-rigs).

{{% notice style="tip" title="YW también fija el puerto del dispositivo antes de conectarlo" %}}
Una vez que el driver iniciado mediante `YW` registra su dispositivo, el servidor ajusta su propiedad INDI `DEVICE_PORT` al puerto emparejado antes de que ocurra cualquier conexión automática — nada que el cliente deba hacer aquí, es enteramente del lado del servidor.
{{% /notice %}}

{{% notice style="tip" title="Cargar un driver también conecta su dispositivo" %}}
`YL` inicia el proceso del driver. Cuando su dispositivo se registra en el bus, el servidor lo conecta por sí mismo (propiedad INDI `CONNECTION.CONNECT`) y luego le pide cargar su configuración guardada. `YC`/`YD` siguen disponibles para conectar o desconectar a mano. Igual que `YA`/`YZ`, `YC`/`YD` no tienen confirmación propia (ver la advertencia anterior): leer `controllerdata.indiactivedrivers[].connection` (`connected`, `connecting`, `disconnected`, `error`, `unknown`) para saber si cada dispositivo está conectado, y `controllerdata.indidriverstatus` para el proceso del driver.
{{% /notice %}}

{{% notice style="warning" title="YT funciona incluso cuando controllerdata.indiserver es N" %}}
A diferencia de todos los demás comandos de esta tabla, `YT` no depende de que el servidor gestione su propia instancia INDI embebida - actúa directamente sobre un proceso del OS por PID, no sobre la contabilidad de drivers del servidor. Es intencional: es una herramienta de diagnóstico/reparación pensada para limpiar un proceso `indiserver`/`indi_*` huérfano sea cual sea su origen, incluso uno que el servidor nunca inició él mismo. El servidor nunca confía a ciegas en el PID recibido: vuelve a leer él mismo `/proc/<pid>/cmdline` y se niega a matar cualquier cosa cuyo binary no sea `indiserver` ni empiece por `indi_`, independientemente de la etiqueta enviada por el cliente.
{{% /notice %}}

---

## Resumen del control de acceso

| Valor grant servidor | Comandos permitidos |
|---|---|
| `grant-client: "1"` | Todos los comandos |
| `grant-client: "0"` | Solo `DU`, `LO`, `IL` |
| `grant-client: "-1"` | Solo `LO` (autenticación requerida) |

Los comandos enviados sin permisos suficientes son ignorados silenciosamente por el servidor.
