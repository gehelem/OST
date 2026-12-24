---
title: Controlador, GlobalDatastore y archivos
weight: 30
description: "Lo que no es un módulo ordinario: datos del controlador, carga del sistema, configuraciones, módulo GlobalDatastore, sistema de archivos"
---

Esta página describe lo que se sale del esquema « módulos → propiedades → elementos » de las páginas anteriores: los **datos del controlador**, el módulo central **`GlobalDatastore`** y el **sistema de archivos** del servidor. Un cliente que se limite a mostrar los módulos no los necesita; un cliente que quiera ofrecer lo que propone una página de parámetros globales (configuraciones, drivers INDI, carga del servidor, equipamiento, imágenes) debe tratarlos.

## Los datos del controlador (`controllerdata`)

El controlador es el componente del servidor que carga los módulos y gestiona el servidor INDI embebido. Expone sus propios datos en el dump, bajo la clave `controllerdata` (ver [`d`]({{% relref "server-messages.es.md" %}}#d)), y luego los mantiene al día con mensajes [`uc`]({{% relref "server-messages.es.md" %}}#uc).

| Clave | Contenido |
|---|---|
| `availableconfs` | Configuraciones de módulos guardadas: objeto `nombre de configuración → lista de {modulelabel, moduletype, profilename}` |
| `currentconf` | Nombre de la configuración actual |
| `banner` | Banner del servidor (texto libre, opción `--banner`) |
| `git` | Versión del servidor: `Gitdate`, `Githash`, `Gitmessage`, `Gittag` |
| `libraries` | Bibliotecas de módulos disponibles, un objeto de metadatos por biblioteca — las claves están **prefijadas con `libost`** (`libostfocus`, `libostdummy`...); quitar el prefijo antes de pasarlo a [`ML`]({{% relref "client-messages.es.md" %}}#ml). Releídas por [`MR`]({{% relref "client-messages.es.md" %}}#mr) |
| `profiles` | Perfiles disponibles: objeto `nombre de biblioteca transformado → lista de nombres de perfil` — ver la convención de claves más abajo |
| `indiserver` | `"N"` si el servidor INDI embebido está desactivado (`--indiserver`); en caso contrario `"U"` una vez confirmado en ejecución, `"D"` una vez que no lo está (fallo de arranque, caída o detención) |
| `indidrivers` | Catálogo de drivers INDI declarados en los archivos XML de INDI: lista de `{binary, family, label, mdpd, manufacturer, version, installed}` — ver [Servidor INDI y drivers](#indi-server-and-drivers) |
| `indiactivedrivers` | Dispositivos INDI presentes, un elemento por dispositivo: lista de `{binary, family, label, name, onBus, connection, interfaces, driverExec, driverVersion, message, messageTime}` |
| `indidriverstatus` | Estado de cada proceso de driver INDI, un elemento por binario de driver — ver [Estado de los drivers](#indi-driver-status) |
| `activeequipment` | Equipo iniciado con `YE`: `{name, drivers, devices, unresolved, startedAt}` — ver [Equipos](#equipment-rigs) |
| `configurationsetups` | Setups de configuración guardados: objeto `nombre de configuración → {equipment, optic, guideoptic}` — ver [Setups de configuración](#configuration-setups) |
| `serialdevices` | Dispositivos USB-serie actualmente conectados, para el emparejamiento manual de drivers — ver [Autodetección de hardware](#hardware-auto-detect) más abajo |
| `systemwatcher` | Carga del servidor, ver más abajo |
| `files`, `folders` | Copia de `d.files.files` y `d.files.folders`, ver [Sistema de archivos](#fichiers) |
| `selecteditems` | Rutas del webroot actualmente elegidas para exportar, ver [Exportación de archivos](#file-export) |
| `zipjobs` | Trabajos de exportación (en curso y terminados), ver [Exportación de archivos](#file-export) |

{{% notice style="warning" title="Claves de `profiles`: ni el nombre de biblioteca tal cual, ni `infos.template`" %}}
`profiles` está indexado por el **nombre de biblioteca** del módulo (la misma cadena que se pasa como `lib` a [`ML`]({{% relref "client-messages.es.md" %}}#ml), es decir, la clave en `controllerdata.libraries` sin el prefijo `libost`) — pero transformada: **primera letra en mayúscula, el resto en minúsculas** (`"focus"` → `"Focus"`, no una simple capitalización — un nombre de biblioteca con otra mayúscula quedaría igualmente aplanado, por ejemplo un hipotético `"myFocus"` → `"Myfocus"`). Esta clave no es ni el nombre/etiqueta de la instancia del módulo, ni necesariamente idéntica a `infos.template` (suelen coincidir en la práctica, pero ambos se definen de forma independiente y el protocolo no garantiza nada al respecto).

Esta convención no está documentada en ningún otro sitio y el backend no la impone — se dedujo a partir de la propia lógica de búsqueda de Rooster. Dos clientes independientes construidos únicamente a partir de esta documentación tropezaron con ella (un selector de perfiles que se renderizaba vacío en silencio). Si necesitas buscar los perfiles disponibles de un módulo, reproduce exactamente esta transformación sobre el nombre de biblioteca en lugar de adivinar.
{{% /notice %}}

{{% notice style="warning" title="`uc`: una clave por mensaje, valor reemplazado por completo" %}}
Un mensaje `uc` lleva **una sola clave** de `controllerdata`, y su valor reemplaza **por completo** al anterior (sin fusión). Un cliente que solo lee la primera clave del payload (como hace Rooster) es por tanto correcto mientras el servidor envíe una sola clave por mensaje, que es lo que ocurre hoy.
{{% /notice %}}

### `systemwatcher`: carga del servidor {#systemwatcher-server-load}

El servidor mide su propia carga a intervalos regulares y la difunde a todos los clientes. El intervalo se ajusta con la opción `--systemwatchinterval` (segundos, **10 por defecto** si está ausente; ya no se puede desactivar - `0` o un valor no válido pasa a 30s). El mensaje es un `uc` ordinario, y el último valor también está presente en `controllerdata.systemwatcher` del dump.

```json
{
  "uc-update controller data": {
    "systemwatcher": {
      "cpu": { "load_1m": 10.42, "load_5m": 9.79, "load_15m": 4.51 },
      "ram": { "used_mb": 12194, "total_mb": 31941 },
      "disks": [
        { "device": "/dev/nvme0n1p2", "mountpoint": "/", "used_gb": 789.4, "total_gb": 915.3 }
      ],
      "network": [
        { "iface": "enp4s0", "rx_kbps": 16.27, "tx_kbps": 448.8 }
      ],
      "temperatures": [
        { "type": "Tctl", "temp_c": 75.375 }
      ],
      "indiosprocesses": [
        { "pid": 4821, "ppid": 1, "binary": "indiserver" },
        { "pid": 4830, "ppid": 4821, "binary": "indi_asi_ccd" }
      ]
    }
  }
}
```

| Campo | Significado |
|---|---|
| `cpu.load_1m` / `load_5m` / `load_15m` | **Carga media** del sistema (como `/proc/loadavg`), **no un porcentaje de uso**: 1.0 = un núcleo saturado de media |
| `ram.used_mb` / `total_mb` | Memoria utilizada (total − disponible) y total, en MB |
| `disks[]` | Un elemento por dispositivo de almacenamiento montado (`/dev/*`, excepto `loop`): `device`, `mountpoint`, `used_gb`, `total_gb` |
| `network[]` | Un elemento por interfaz (excepto `lo`): caudales `rx_kbps` / `tx_kbps` medidos entre dos mensajes; la primera medida de una interfaz vale 0 |
| `temperatures[]` | Sensores de hardware del procesador: `type`, `temp_c`. **La lista puede estar vacía** según la máquina (solo se leen los sensores de tipo Intel `coretemp` y AMD `k10temp`) |
| `indiosprocesses[]` | Inventario en bruto a nivel de OS de cada proceso `indiserver`/`indi_*` realmente en ejecución (`pid`, `ppid`, `binary`), huérfanos o duplicados incluidos — taskmanager de diagnóstico, ver [Servidor INDI y drivers](#indi-server-and-drivers) más abajo |

{{% notice style="tip" title="No suponer que los arrays están rellenos" %}}
`disks`, `network` y sobre todo `temperatures` pueden estar vacíos. Un cliente debe ocultar la sección correspondiente en lugar de mostrar un array vacío. El protocolo no da el número de núcleos del servidor: un indicador de CPU no puede por tanto ser un verdadero porcentaje, hay que mostrar el valor como una carga.
{{% /notice %}}

## Configuraciones y ciclo de vida de los módulos

Una **configuración** es un conjunto con nombre de módulos (biblioteca, etiqueta, perfil) que el servidor puede recargar de una vez. La lista está en `controllerdata.availableconfs`, la configuración activa en `controllerdata.currentconf`.

| Acción | Comando | Detalle |
|---|---|---|
| Cargar una configuración | [`CL`]({{% relref "client-messages.es.md" %}}#cl) | Carga todos los módulos de la configuración |
| Guardar la configuración actual | [`CS`]({{% relref "client-messages.es.md" %}}#cs) | Con el nombre indicado |
| Eliminar una configuración guardada | [`CD`]({{% relref "client-messages.es.md" %}}#cd) | Por nombre - no afecta a lo que está actualmente cargado |
| Crear una configuración guardada vacía | [`CE`]({{% relref "client-messages.es.md" %}}#ce) | Setup obligatorio - sin módulos, a diferencia de `CS` |
| Añadir/actualizar un módulo de una configuración guardada | [`CA`]({{% relref "client-messages.es.md" %}}#ca) | Modifica directamente el registro guardado, no la sesión en curso |
| Eliminar un módulo de una configuración guardada | [`CK`]({{% relref "client-messages.es.md" %}}#ck) | Por label - igual, modifica directamente el registro guardado |
| Actualizar el setup de una configuración guardada | [`CU`]({{% relref "client-messages.es.md" %}}#cu) | Solo equipo/ópticas, no la lista de módulos |
| Cargar un módulo | [`ML`]({{% relref "client-messages.es.md" %}}#ml) | Biblioteca, etiqueta, perfil opcional |
| Descargar un módulo | [`MK`]({{% relref "client-messages.es.md" %}}#mk) | Por nombre de módulo |

Los módulos efectivamente cargados son los del dump (`d.m`); aparecen y desaparecen mediante [`aa`]({{% relref "server-messages.es.md" %}}#aa) y [`dm`]({{% relref "server-messages.es.md" %}}#dm). La configuración **nunca** contiene `GlobalDatastore` (ver más abajo), que siempre está presente.

{{% notice style="note" title="Una configuración inicia su equipo, no una lista de drivers congelada" %}}
`CL` inicia los drivers INDI que necesita el equipo de la configuración, de la misma forma en que lo haría [`YE`]({{% relref "client-messages.es.md" %}}#indi) — ver [Setups de configuración](#configuration-setups). Ya no hay una instantánea congelada de drivers que mantener sincronizada con la lista de módulos.
{{% /notice %}}

{{% notice style="note" title="Eliminar una configuración guardada" %}}
[`CD`]({{% relref "client-messages.es.md" %}}#cd) elimina una configuración guardada (y su eventual setup) de la base de datos — sin tocar lo que está actualmente cargado/en ejecución, solo desaparece el registro guardado. Una configuración que un cliente ya no quiere permanecería si no indefinidamente en `controllerdata.availableconfs` (antes de `CD`, solo podía sobrescribirse con el mismo nombre mediante otro `CS`).
{{% /notice %}}

{{% notice style="note" title="Editar una configuración guardada sin cargarla" %}}
[`CE`]({{% relref "client-messages.es.md" %}}#ce), [`CA`]({{% relref "client-messages.es.md" %}}#ca), [`CK`]({{% relref "client-messages.es.md" %}}#ck) y [`CU`]({{% relref "client-messages.es.md" %}}#cu) construyen o editan la lista de módulos o el setup de una configuración guardada directamente en la base de datos, independientemente de `controllerdata.currentconf` y de los módulos cargados en ese momento. `CS`/`CL` siguen siendo los únicos comandos que tocan la sesión en curso - estos cuatro nunca inician, matan ni reconfiguran un módulo en ejecución, solo cambian lo que `CL` cargará más tarde.
{{% /notice %}}

### Setups de configuración (`configurationsetups`) {#configuration-setups}

Una configuración puede tener un setup: el equipo (una fila de la cuadrícula `equipments` de GlobalDatastore), la óptica principal y la óptica de guiado (filas de la cuadrícula `optics`) con las que se usa, por nombre. El servidor lo guarda en la tabla `CONFIGURATIONSETUPS`, indexado por nombre de configuración. Un equipo no contiene ninguna óptica, porque el mismo equipo se usa con varios tubos: la asociación pertenece a la configuración.

`CS` guarda el setup cuando su campo opcional `setup` tiene un `equipment` no vacío; sin él, se conserva el setup guardado con ese nombre. [`CU`]({{% relref "client-messages.es.md" %}}#cu) lo actualiza por sí solo, sin guardar la lista de módulos de la sesión en curso. `CD` lo elimina. Las configuraciones guardadas antes no tienen setup.

```json
"configurationsetups": {
  "Sim": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" }
}
```

`CL` lee el setup de la configuración e inicia su equipo de la misma forma en que lo haría [`YE`]({{% relref "client-messages.es.md" %}}#indi) (ver [Equipos](#equipment-rigs)) — una configuración sin equipo definido no inicia ningún driver, y el servidor registra una advertencia. El setup no cambia la óptica de los módulos cargados: esa parte sigue siendo solo descriptiva, para el asistente de configuración del cliente web y el panel de configuraciones.

### Servidor INDI y drivers {#indi-server-and-drivers}

A menos que `controllerdata.indiserver` valga `"N"`, el servidor gestiona una instancia INDI embebida. Los comandos [`YA`/`YZ`/`YL`/`YR`/`YS`]({{% relref "client-messages.es.md" %}}#indi) la inician, la detienen y gestionan los drivers; `controllerdata.indidrivers` da el catálogo disponible y `controllerdata.indiactivedrivers` lo que está en marcha. `binary` es el valor que se pasa como `driver` en `YL`, `YR` e `YS`. `controllerdata.indidriverstatus` indica si cada proceso de driver se ejecuta realmente.

`controllerdata.indidrivers` es el catálogo, leído de los archivos XML de INDI. Un elemento por driver:

| Campo (`indidrivers[]`) | Significado |
|---|---|
| `label` | Nombre del driver en el catálogo, para mostrar |
| `binary` | Ejecutable del driver, el valor que se pasa como `driver` en `YL`, `YR` e `YS` |
| `family` | Grupo de dispositivos INDI (`CCDs`, `Telescopes`, `Focusers`, `Filter Wheels`...); sirve para agrupar los drivers por tipo de dispositivo |
| `mdpd` | `true` si un solo proceso de este binario puede registrar varios dispositivos («multiple devices per driver») |
| `manufacturer` | Atributo `manufacturer` del driver en el archivo XML, `""` si no existe |
| `version` | Versión del driver declarada en el archivo XML, `""` si no existe |
| `installed` | `true` si el binario se encuentra en el `PATH` o en el directorio de `indiserver`. Un elemento con `false` está declarado en el XML pero no se puede iniciar |

`controllerdata.indiactivedrivers` tiene un elemento por dispositivo presente en el bus INDI:

| Campo (`indiactivedrivers[]`) | Significado |
|---|---|
| `name` | Nombre real del dispositivo en el bus; vale `label` hasta que el dispositivo se registra. Un binario mdpd puede registrar varios dispositivos, así que `name` y `label` pueden diferir |
| `label` | Nombre en el catálogo del driver iniciado |
| `binary` | Ejecutable del driver. Para un dispositivo que OST no inició, se rellena desde `driverExec` en cuanto se conoce |
| `family` | Grupo de dispositivos INDI, tomado del elemento del catálogo para `binary` |
| `onBus` | `true` en cuanto el dispositivo está registrado en el bus. `false` para la entrada publicada cuando OST inicia un driver: su `name` es entonces el label del catálogo, a menudo distinto del nombre real del dispositivo. No elija ni guarde un nombre de dispositivo de una entrada con `onBus: false` |
| `connection` | `connected`, `connecting`, `disconnected`, `error` o `unknown`, ver la tabla siguiente |
| `interfaces` | Tipos de dispositivo anunciados por el driver. Decodificados de la máscara de bits `DRIVER_INFO.DRIVER_INTERFACE` con una tabla de nombres fija, en orden de bits: `telescope`, `ccd`, `guider`, `focuser`, `filter`, `dome`, `gps`, `weather`, `ao`, `dustcap`, `lightbox`, `detector`, `rotator`, `spectrograph`, `correlator`, `aux`, `output`, `input`, `power`, `imu`, `pac`. Los bits desconocidos se ignoran. `[]` mientras no se conoce |
| `driverExec` | Ejecutable dueño del dispositivo (`DRIVER_INFO.DRIVER_EXEC`), `""` mientras no se conoce |
| `driverVersion` | Versión del driver anunciada por el dispositivo (`DRIVER_INFO.DRIVER_VERSION`), `""` mientras no se conoce |
| `message` | Último mensaje enviado por el dispositivo, sin espacios alrededor, unos 200 caracteres como máximo, `""` si no hay |
| `messageTime` | Hora de `message`, ISO 8601 UTC, `""` si no hay |

`connection` viene de la propiedad switch `CONNECTION` del dispositivo:

| `connection` | Propiedad `CONNECTION` |
|---|---|
| `connected` | `CONNECT` en On, estado Ok o Idle |
| `connecting` | Estado Busy |
| `error` | Estado Alert |
| `disconnected` | `CONNECT` en Off |
| `unknown` | Propiedad aún no recibida |

Un servidor más antiguo no envía los campos nuevos. Un cliente debe aceptar elementos sin ellos y tratarlos como desconocidos.

{{% notice style="warning" title="YA/YZ/YL/YR/YS no tienen confirmación dedicada" %}}
Ninguno de estos comandos envía un mensaje de confirmación propio. Para los drivers, leer [`indidriverstatus`](#indi-driver-status): tras `YL`/`YR` el driver pasa a `starting`, luego a `running` cuando su dispositivo se registra, a `nodevice` si el proceso se ejecuta pero no encuentra hardware, o a `exited` si el proceso se detiene. Tras `YS` el elemento sale de la lista cuando el proceso y sus dispositivos han desaparecido. `indiactivedrivers[].connection` indica después si cada dispositivo está conectado. `YA`/`YZ` no producen ningún `uc` propio, solo mensajes `l` (log) pensados para un humano; leer en su lugar `controllerdata.indiserver`, que sigue en vivo el estado arriba/abajo del servidor embebido (caídas incluidas).
{{% /notice %}}

### Estado de los drivers (`indidriverstatus`) {#indi-driver-status}

`controllerdata.indidriverstatus` indica, para cada binario de driver, si el proceso del driver se ejecuta y ha encontrado su hardware. El servidor lo construye a partir de tres fuentes: los procesos de OS locales (el mismo escaneo que `indiosprocesses`), los drivers que se pidió a OST iniciar, y los dispositivos presentes en `indiactivedrivers`. Un binario aparece en la lista si se cumple al menos una de estas condiciones: un proceso local lo ejecuta, OST lo inició (`YL`, `YR`, `CL`, `YX`, `YW`, `YE`, ver `requested`) y no lo detuvo desde entonces (`YS`, `YF`, `YZ`), o un dispositivo presente le pertenece.

```json
"indidriverstatus": [
  {
    "binary": "indi_simulator_ccd",
    "label": "CCD Simulator",
    "family": "CCDs",
    "state": "running",
    "pids": [12345],
    "devices": ["CCD Simulator"],
    "requested": true,
    "startedAt": "2026-12-10T12:00:00Z"
  }
]
```

| Campo (`indidriverstatus[]`) | Significado |
|---|---|
| `binary` | Ejecutable del driver, el valor que se pasa como `driver` en `YL`, `YR` e `YS` |
| `label` | Primer label del catálogo para este binario, si no el primer nombre de dispositivo, si no `binary` |
| `family` | Primera familia del catálogo para este binario, `""` si no está en el catálogo |
| `state` | Estado del driver, ver la tabla siguiente |
| `pids` | PID de los procesos de OS locales que ejecutan este binario; `[]` si no hay |
| `devices` | Nombres de todos los elementos de `indiactivedrivers` de este binario (`indiactivedrivers[].name`), en el bus o todavía no. Puede no estar vacío en cualquier estado, por ejemplo `starting`, `nodevice` o `duplicate` |
| `requested` | `true` si se pidió a OST iniciar este driver (`YL`, `YR`, `CL`, `YX`, `YW`, `YE`) y no ha recibido `YS`/`YF`/`YZ` desde entonces. Un `YL` sobre un driver que ya se ejecuta también lo activa |
| `startedAt` | Hora de la petición de inicio, ISO 8601 UTC, `""` si `requested` es falso. Un `YL` sobre un driver que ya se ejecuta conserva el valor existente |

La primera regla que se cumple da el estado:

| `state` | Regla | Significado |
|---|---|---|
| `duplicate` | Más de un proceso local ejecuta este binario | Procesos duplicados; matar los sobrantes con `YT` |
| `running` | Al menos uno de sus dispositivos está registrado en el bus | El driver funciona y expone su(s) dispositivo(s) |
| `starting` | Pedido hace menos de 30 s, no `running` desde esta petición, ningún dispositivo en el bus | Esperar |
| `nodevice` | Un proceso local se ejecuta, ningún dispositivo en el bus | El driver funciona pero no encontró hardware (desconectado, puerto erróneo, permisos) |
| `exited` | Pedido, sin proceso, ningún dispositivo en el bus | El driver se detuvo sin `YS` (caída, biblioteca ausente, error de hardware) |
| `nodevice` | Cualquier otro caso: no pedido, sin proceso, un dispositivo listado en `indiactivedrivers` pero ausente del bus | Dispositivo conocido pero ausente del bus |

Un dispositivo de `indiactivedrivers` que aún no está registrado en el bus no cuenta para `running`. Una vez que un driver pedido llegó a `running`, nunca vuelve a `starting`, ni siquiera dentro de su ventana de 30 s: si sus dispositivos dejan el bus, pasa a `nodevice` o `exited`. Esto se reinicia con `YS`, `YR`, `YZ`, o un inicio que lanza realmente un nuevo proceso. Cuando un driver pedido termina, sus dispositivos se quitan de `indiactivedrivers`, así que `devices` es `[]` para un elemento `exited`.

La lista está ordenada por `family` y luego por `label`. El servidor la recalcula en cada tick del `systemwatcher`, cuando un dispositivo se registra en el bus o lo deja, cuando cambia la lista de dispositivos de `indiactivedrivers` (una actualización solo de `connection`, `interfaces`, `driverExec`, `driverVersion` o `message` no la provoca), cada 2 s mientras al menos un driver esté `requested`, cuando un driver se inicia, se detiene o se recarga, cuando se pierde la conexión con el bus INDI y cuando se detiene el servidor INDI. Solo envía un `uc` si la lista difiere de la última enviada.

Cuando un driver pedido pasa a `exited`, el servidor escribe una advertencia en el log una sola vez. Un cliente trata este estado con los comandos existentes, no hace falta ningún comando nuevo:

- `YL` con este `binary` reinicia el driver;
- `YS` con este `binary` descarta el elemento: pone `requested` a falso y, como no queda ni proceso ni dispositivo, el elemento sale de la lista.

Detener el servidor INDI (`YZ`) pone todos los `requested` a falso. Perder la conexión con el bus INDI no los cambia.

Un servidor más antiguo no envía esta clave. Un cliente puede entonces construir un elemento `running` por `binary` a partir de `indiactivedrivers`.

### Equipos (`activeequipment`) {#equipment-rigs}

Un equipo es un grupo de filas de la cuadrícula `equipments` de GlobalDatastore que comparten el mismo `name`: una fila por dispositivo, cada una con un `device` (un nombre de dispositivo INDI, o un binario de driver cuando `role` vale `driver`) y un `role` (`camera`, `mount`, `focuser`, `filter`, `guidecamera`, `guidest4`, `gps`, `dome`, `weather`, o `driver` para un binario de driver adicional no ligado a ningún dispositivo). Dos filas pueden compartir el mismo rol - p. ej. dos cámaras en el mismo equipo, cada una en su propio tubo. Un equipo no contiene ninguna óptica: una configuración asocia un equipo con sus ópticas (ver [Setups de configuración](#configuration-setups)).

[`YE`]({{% relref "client-messages.es.md" %}}#indi) inicia un equipo por su nombre. El servidor:

1. encuentra el binario del driver de cada fila: para una fila `driver`, su propio valor `device` ya es el binario; para cualquier otra fila, el binario del dispositivo en línea, su `DRIVER_EXEC`, el binario que usó este dispositivo la última vez que estuvo en línea (el servidor guarda nombre de dispositivo → binario en su base de datos, a partir de `DRIVER_EXEC`), la entrada del catálogo cuyo label coincide con el nombre del dispositivo (misma regla que para los drivers mdpd), y luego el único binario del catálogo del tipo del rol cuyo fabricante empieza el nombre del dispositivo (p. ej. «ToupTek ATR2600C» → `indi_toupcam_ccd`, label del catálogo «Toupcam»);
2. inicia el servidor INDI embebido si no está en marcha (no cuando `indiserver` es `"N"`);
3. inicia los drivers. Mientras un driver mdpd no haya registrado aún su dispositivo, los siguientes drivers mdpd esperan; los demás drivers arrancan enseguida;
4. conecta cada dispositivo del equipo cuando se registra, y conecta los dispositivos ya presentes en el bus que no están conectados.

Solo hay un equipo iniciado a la vez. En cada `YE`, se liberan los drivers del equipo iniciado que la nueva lista no necesita, también cuando el mismo equipo se reinicia tras cambiar su fila. [`YF`]({{% relref "client-messages.es.md" %}}#indi) libera los drivers de un equipo; para un equipo que no es el iniciado, se conservan los drivers que usa el equipo iniciado. Liberar un driver lo detiene, o desconecta sus dispositivos cuando `indiserver` es `"N"`. `YZ` también borra el equipo iniciado.

Un nombre de dispositivo sin driver encontrado (el dispositivo no está en el bus y su nombre no coincide con ningún label del catálogo, lo que ocurre con algunos drivers mdpd) aparece en `unresolved` y se registra como aviso. Añada el binario de su driver como su propia fila con rol `driver` para corregirlo.

```json
"activeequipment": {
  "name": "Sim rig",
  "drivers": ["indi_simulator_ccd", "indi_simulator_telescope"],
  "devices": ["CCD Simulator", "Telescope Simulator"],
  "unresolved": [],
  "startedAt": "2026-12-10T12:00:00Z"
}
```

| Campo (`activeequipment`) | Significado |
|---|---|
| `name` | Nombre del equipo iniciado, `""` si no hay ninguno |
| `drivers` | Binarios de los drivers iniciados para el equipo |
| `devices` | Nombres de los dispositivos del equipo (cada nombre una vez) |
| `unresolved` | Nombres de dispositivos sin driver encontrado |
| `startedAt` | Hora del `YE`, ISO 8601 UTC, `""` si no hay ningún equipo iniciado |

`YE` y `YF` no envían acuse propio: lea `activeequipment` para el equipo, `indidriverstatus` para los drivers e `indiactivedrivers[].connection` para los dispositivos. `CL` e `YX` usan la misma cola de inicio: solo los drivers mdpd se esperan entre sí, los demás arrancan enseguida. El asistente de configuración añade una fila `driver` con los drivers de los dispositivos elegidos en él (rotadores, tapas y demás accesorios incluidos), para que `YE` los inicie incluso antes de que sus dispositivos estén en el bus.

{{% notice style="warning" title="Los cambios de cuadrícula solo se conservan tras guardar el perfil" %}}
Las cuadrículas `equipments`, `optics` y `locations` pertenecen al perfil de GlobalDatastore. `GC`, `GU` y `GD` solo cambian la memoria del servidor. Envíe `PS` a GlobalDatastore (perfil `default`) para conservar el cambio tras un reinicio. El panel de equipos y el asistente de configuración del cliente web lo envían tras sus propios cambios.
{{% /notice %}}

### Autodetección de hardware {#hardware-auto-detect}

Dos mecanismos complementarios, ambos reutilizando el mismo camino de arranque de driver que `YL`, permiten a un cliente iniciar drivers INDI para el hardware conectado sin que el usuario tenga que elegirlos uno a uno desde el catálogo.

**Nivel 1 — hardware USB conocido.** [`YX`]({{% relref "client-messages.es.md" %}}#indi) inspecciona los dispositivos USB actualmente conectados y compara el vendor/product id de cada uno con los archivos de reglas udev ya instalados en la máquina (el propio paquete SDK del fabricante, o el empaquetado propio de indi-3rdparty/INDIGO) — no es una lista que mantenga el propio servidor, así que un nuevo modelo de cámara o un nuevo id de accesorio se reconoce en cuanto se actualiza ese paquete, sin necesidad de actualizar el servidor. Un puñado de fabricantes sin una regla utilizable por producto (su propia regla udev solo concede permisos a nivel de fabricante) recurren en su lugar a un driver por defecto codificado. Iniciar un candidato cuyo hardware real no está presente es inofensivo — no se registra nada, y volver a iniciar un driver ya en marcha no tiene efecto.

**Nivel 2 — dispositivos USB-serie.** El vendor/product id de un adaptador USB-serie genérico no dice nada sobre lo que está realmente conectado a él, así que esta mitad es un emparejamiento manual que se hace una sola vez por dispositivo: `controllerdata.serialdevices` (rellenado por [`YQ`]({{% relref "client-messages.es.md" %}}#indi), sin payload) lista cada `/dev/ttyUSB*`/`/dev/ttyACM*` actualmente conectado, con un campo `knownBinary` ya relleno para todo lo emparejado anteriormente. Para una entrada sin emparejar, un cliente pregunta al usuario de qué driver se trata y envía [`YW`]({{% relref "client-messages.es.md" %}}#indi) con el `pairingKey` y el `devnode` de esa entrada; el servidor inicia el driver de inmediato y recuerda el emparejamiento, indexado por el número de serie USB propio del adaptador cuando tiene uno programado, o si no por su ruta física de puerto — en cualquier caso, nunca por el propio `/dev/ttyUSBx`, que no tiene garantizada su estabilidad entre reinicios. Un dispositivo emparejado se resuelve después automáticamente en cada `YX` posterior, igual que el hardware de nivel 1. [`YV`]({{% relref "client-messages.es.md" %}}#indi) deshace un emparejamiento solo con `key`, de la misma forma en que [`CD`]({{% relref "client-messages.es.md" %}}#cd) elimina una configuración guardada: solo desaparece el registro, un driver ya iniciado para ese dispositivo sigue funcionando.

| Campo (`serialdevices[]`) | Significado |
|---|---|
| `devnode` | La ruta del dispositivo (`/dev/ttyUSBx`, `/dev/ttyACMx`) |
| `pairingKey` | Identificador estable a reenviar como `key` de `YW` |
| `vendorId` / `productId` | Los ids USB propios del chip del adaptador — identifican el adaptador, no lo que está conectado a él |
| `manufacturer` / `product` | Las cadenas USB propias del adaptador, para mostrar |
| `knownBinary` | El driver con el que ya se emparejó este dispositivo, vacío si aún ninguno |

{{% notice style="tip" title="YW también fija el puerto del dispositivo antes de conectarlo" %}}
Una vez que el driver iniciado mediante `YW` registra su dispositivo en el bus, el servidor ajusta su propiedad INDI `DEVICE_PORT` al puerto emparejado antes de que ocurra cualquier conexión automática — nada que el cliente deba hacer aquí, es enteramente del lado del servidor.
{{% /notice %}}

### Taskmanager de diagnóstico (`indiosprocesses` / `YT`)

`controllerdata.systemwatcher.indiosprocesses` (ver [`systemwatcher`](#systemwatcher-server-load) arriba) es un inventario en bruto a nivel de OS de cada proceso `indiserver`/`indi_*` realmente en ejecución, actualizado en cada tick del `systemwatcher` independientemente de `controllerdata.indiserver`. Complementa a `indiactivedrivers`, no lo sustituye: `indiactivedrivers` es a nivel de bus, un elemento por **nombre** de dispositivo distinto, por lo que no puede distinguir dos procesos de OS duplicados que exponen el mismo dispositivo — `indiosprocesses` sí puede, ya que lista tripletas en bruto `pid`/`ppid`/`binary`.

[`YT`]({{% relref "client-messages.es.md" %}}#indi) mata uno de estos procesos por PID. Está deliberadamente disponible sea cual sea el valor de `controllerdata.indiserver`, tanto si el proceso matado es el que el propio servidor inició o recuperó como si no — ver la advertencia sobre `YT` en Mensajes Cliente → Servidor para la reverificación del PID en el servidor. Un kill no necesita resincronización explícita: cuando un proceso de driver muere, `indiserver` informa de que sus dispositivos han desaparecido, y `indiactivedrivers` e `indidriverstatus` se actualizan a partir de ahí. Si el proceso matado era el `indiserver` seguido por el propio servidor, `controllerdata.indiserver` pasa de inmediato a `"D"`.

## El módulo `GlobalDatastore` {#globaldatastore}

`GlobalDatastore` es un módulo **como los demás en el dump** (`d.m.GlobalDatastore`, con propiedades, elementos, cuadrículas, perfiles), pero su papel es central:

- lo crea el servidor **antes que todos los demás módulos** y está **siempre presente**: `MK` sobre él se rechaza, y nunca se incluye en una configuración;
- lleva el **referencial compartido del equipamiento**, que consultan todos los demás módulos: ópticas, ubicaciones, equipamientos (conjuntos de dispositivos) y servidores INDI.

Sus cuadrículas sirven de fuente a listas de opciones (LOV) del mismo nombre, presentes en `d.lovs` (`optics`, `locations`, `equipments`, `servers`) y reconstruidas con cada modificación de la cuadrícula - `equipments` a partir del `name` de cada fila, así que lista nombres de equipos aunque ahora varias filas compartan uno. Una LOV estática `equipmentroles`, no ligada a ninguna cuadrícula, lista los valores de rol (`camera`, `mount`, `focuser`, `filter`, `guidecamera`, `guidest4`, `gps`, `dome`, `weather`, `driver`). Los demás módulos las usan así: elegir una óptica rellena la focal y el diámetro, elegir una ubicación rellena latitud, longitud y altitud, elegir un conjunto de equipamiento resuelve los dispositivos del equipo por rol (ver [Equipos](#equipment-rigs)).

Propiedades expuestas:

| Propiedad | Función |
|---|---|
| `devices` | Conjunto de equipamiento y GPS seleccionados (`equipments`, `gps`) |
| `devicesactions` | Botones: conectar/desconectar los dispositivos, cargar las configuraciones (`condevs`, `discondevs`, `loadconfs`) |
| `server` | Host y puerto del servidor INDI (`host`, `port`) |
| `serveractions` | Botones: conectar/desconectar el servidor INDI (`conserv`, `disconserv`) |
| `startup` | Casillas de inicio automático (`indiatstart`, `devatstart`, `confsatstart`) |
| `equipments` | Cuadrícula de los conjuntos de equipamiento |
| `locations` | Cuadrícula de las ubicaciones (iconos `refresh` = leer el GPS, `add` = añadir la fila actual) |
| `optics` | Cuadrícula de las ópticas |
| `servers` | Cuadrícula de los servidores INDI |

Todas sus propiedades se manipulan con los mensajes estándar (`SV`, `SA`, `GC`…, `I3`/`I4` sobre `locations`); un cliente genérico las muestra como cualquier otro módulo. Rooster las presenta en una pestaña dedicada de su página de parámetros, reteniendo las propiedades que tienen perfil (`hasprofile`) y agrupándolas por `level1`/`level2`.

## Sistema de archivos {#fichiers}

El servidor publica la lista de los archivos producidos (imágenes, secuencias, archivos) en la carpeta `--webroot`, sin que el cliente tenga que consultarla. Este mecanismo es independiente de los módulos.

### En el dump: `d.files`

```json
"files": {
  "folders": ["", "/Allsky", "/Sequencer/gam Cyg/LIGHT/Luminance"],
  "files": ["/image1.jpeg", "/rapport.txt"],
  "selectedfolder": "/home/gilles/ostmedia"
}
```

| Campo | Contenido |
|---|---|
| `folders` | **Todas** las subcarpetas del webroot, recursivamente, rutas relativas al webroot que empiezan por `/`. La raíz es la cadena vacía `""`. Sin ordenar. |
| `files` | Los archivos **de la sola carpeta seleccionada** (no recursivo), rutas relativas al webroot que empiezan por `/`. Todos los archivos, sin filtro de extensión. |
| `selectedfolder` | La carpeta seleccionada, como **ruta absoluta del sistema de archivos del servidor** (y no relativa). |

No hay paginación ni límite de tamaño: en un webroot muy lleno, la lista puede ser larga.

### Elegir la carpeta: `FS`

[`FS`]({{% relref "client-messages.es.md" %}}#fs) designa la carpeta a vigilar y de la que listar los archivos. El servidor solo vigila el **contenido** de una carpeta a la vez; el árbol de carpetas (`folders`) se sigue de forma independiente, ver más abajo.

{{% notice style="warning" title="La carpeta seleccionada es global en el servidor" %}}
No hay carpeta por cliente: un `FS` cambia la lista de archivos que ven **todos** los clientes conectados. Un cliente no debe usarlo para una simple navegación « local » si es posible que haya otros clientes conectados.

La ruta **se valida**: el destino debe existir y quedar dentro del webroot (sin escapar vía `../`). Una solicitud inválida se rechaza en el servidor (se registra, sin cambio de estado) — no devuelve silenciosamente una lista vacía.
{{% /notice %}}

Un `FS` correcto reemplaza la lista de archivos en bloque: el cliente recibe un único mensaje [`uc`]({{% relref "server-messages.es.md" %}}#uc) `files` con la lista completa de la nueva carpeta, no un flujo de `af`/`df` — seleccionar una carpeta no es una mutación del sistema de archivos, no se añadió ni eliminó realmente nada. **No** hay ningún mensaje que anuncie el nuevo `selectedfolder` en sí, que solo existe en el dump.

### Árbol de carpetas frente a archivos de la carpeta seleccionada

`folders` (el árbol recursivo completo) y `files` (el contenido de la carpeta seleccionada) no tienen el mismo alcance:

| | Alcance | Actualizaciones en vivo |
|---|---|---|
| `folders` / `ad` / `dd` | **Todo el webroot**, recursivamente — independiente de lo seleccionado | Siempre, sea cual sea la selección `FS` actual |
| `files` / `af` / `df` | **Solo la carpeta seleccionada** | Solo para cambios en la carpeta que seleccionó el último `FS` |

Una carpeta creada o eliminada en cualquier parte del webroot se notifica en vivo vía `ad`/`dd` aunque ningún cliente la tenga seleccionada. Un archivo creado o eliminado solo se notifica vía `af`/`df` si ocurre en la carpeta que el `FS` de un cliente seleccionó por última vez — `files`/`af`/`df` no dicen nada sobre el contenido de otras carpetas, un cliente tiene que hacer un `FS` a ellas para saberlo.

### Actualizaciones: `af` / `df` / `ad` / `dd`

Cuando el árbol de carpetas o el contenido de la carpeta seleccionada cambia realmente, el servidor envía un mensaje por cada ruta afectada — el valor es la ruta en sí, sin envolver en un objeto ni en un array:

```json
{ "af": "/Sequencer/gam Cyg/LIGHT/Luminance/img_001.FITS" }
{ "df": "/rapport.txt" }
{ "ad": "/Sequencer/nuevo objetivo" }
```

| Clave | Significado |
|---|---|
| `af` | Archivo aparecido en la carpeta seleccionada |
| `df` | Archivo desaparecido de la carpeta seleccionada |
| `ad` | Subcarpeta aparecida en cualquier parte del webroot |
| `dd` | Subcarpeta desaparecida de cualquier parte del webroot |

Cada mensaje lleva exactamente una ruta (N archivos = N mensajes) — ver [`af`/`df`/`ad`/`dd`]({{% relref "server-messages.es.md" %}}#af) para la referencia completa. Un renombrado se notifica como una eliminación seguida de una creación: el servidor compara una lista antes/después, no detecta los renombrados como tales.

Tras los mensajes por ruta, el servidor envía [`uc`]({{% relref "server-messages.es.md" %}}#uc) `files` y/o `folders` con la lista completa actualizada — pero solo para el que realmente cambió en esta pasada, nunca incondicionalmente. Un cliente puede por tanto aplicar los eventos por ruta de forma incremental, o simplemente reemplazar su(s) lista(s) con el/los mensaje(s) `uc` correspondiente(s).

### Construir la URL de un archivo {#building-a-file-url}

Las rutas de `files` son relativas al webroot y empiezan por `/`. La URL de un archivo es la URL base de los medios del servidor (`http(s)://hostname/ostmedia/`, ver la nota « URLs media » del [Modelo de datos]({{% relref "structure.es.md" %}})) seguida de la ruta. Cuidado con el `/` inicial: concatenarlo a una base que ya termina en `/` da un doble `//`.

### Lo que no hace el evento

El servidor detecta el **alta, la baja y el cambio de nombre** de archivos, no la modificación del contenido de un archivo existente: una imagen reescrita con el mismo nombre no produce ningún evento. Es el caso de las imágenes de previsualización de los módulos, cuya URL permanece idéntica en cada toma: un cliente debe añadir un parámetro de cache-busting (`?t=` + marca de tiempo) al recargar una imagen tras una actualización de su propiedad.

## Exportación de archivos {#file-export}

Una selección global del servidor de rutas del webroot (archivos y/o carpetas, misma convención que `folders`/`files` más arriba) que se puede comprimir en un zip y descargar - independiente de la navegación de carpetas/archivos anterior, y de cualquier módulo.

| Comando | Efecto |
|---|---|
| [`FA`]({{% relref "client-messages.es.md" %}}#fa) | Añadir/quitar una ruta de la selección |
| [`FC`]({{% relref "client-messages.es.md" %}}#fc) | Vaciar la selección |
| [`FZ`]({{% relref "client-messages.es.md" %}}#fz) | Tomar una instantánea de la selección e iniciar un nuevo trabajo de compresión |

`controllerdata.selecteditems` (una simple lista de rutas) refleja la selección actual, actualizada en cada `FA`/`FC`. `FZ` no la modifica, así que se puede iniciar de inmediato un segundo trabajo independiente a partir de la misma selección o de una ya ajustada.

`controllerdata.zipjobs` es la lista de trabajos de exportación, en curso y terminados:

```json
"zipjobs": [
  { "id": "3", "state": "running", "link": "", "createdat": 1731600000000 },
  { "id": "2", "state": "done", "link": "/exports/export-2.zip", "createdat": 1731599000000 }
]
```

| Campo | Contenido |
|---|---|
| `id` | Identificador del trabajo, único durante la vida del servidor |
| `state` | `running`, `done` o `error` |
| `link` | Ruta relativa al webroot del archivo terminado, ver [Construir la URL de un archivo](#building-a-file-url) - vacío hasta `done` |
| `createdat` | Milisegundos desde el epoch, cuando se inició el trabajo |

{{% notice style="tip" title="Sin mensaje dedicado de finalización de trabajo" %}}
Igual que `YA`/`YZ` para el servidor INDI embebido, no hay ninguna confirmación propia de la finalización de un trabajo más allá de la actualización `uc` de `zipjobs` que lleva su nuevo `state` - un cliente que vigile un trabajo tiene que volver a comprobar `zipjobs` en su conjunto cada vez que cambia, no solo lo que provocó la actualización.
{{% /notice %}}

{{% notice style="note" title="Los trabajos terminados aún no se limpian" %}}
La entrada de un trabajo y su archivo permanecen indefinidamente una vez `done` - todavía no hay caducidad ni eliminación manual. Las exportaciones grandes o repetidas se acumulan en `/exports` como cualquier otro contenido del webroot.
{{% /notice %}}
