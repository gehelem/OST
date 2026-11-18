---
title: Instalación mediante script
weight: 5
description: "Instalar o actualizar OST en cualquier sistema compatible con un único script"
---

{{% notice style="tip" title="Ideal para principiantes" %}}
¿Nunca ha usado antes una línea de comandos de Linux? Esta es la página
para usted. Simplemente siga los tres pasos siguientes, en orden.
{{% /notice %}}

Este único script, `ostserver-setup.sh`, instala todo lo necesario en
una sola máquina: el back-end de OST, la interfaz web, nginx, INDI,
`astrometry.net` y la documentación que está leyendo ahora mismo.
Cubre todos los sistemas compatibles, y el mismo script también se
encarga de las actualizaciones posteriores — vea
[Actualizaciones posteriores](#actualizaciones-posteriores) más abajo.

---

## 1. Instale un sistema recién instalado

Instale uno de los sistemas siguientes en la máquina que va a ejecutar
OST — una Raspberry Pi, un mini-PC o una máquina virtual. Use el
instalador estándar de ese sistema; no se necesita ninguna opción
especial.

| Sistema | De dónde procede el paquete de OST |
|---|---|
| Ubuntu 24.04 LTS "Noble" (amd64) | GitLab |
| Ubuntu 26.04 LTS "Resolute" (amd64) | GitLab, o el PPA de Launchpad — usted elige, el script lo pregunta |
| Ubuntu 26.04 LTS "Resolute" (arm64 — Raspberry Pi) | Solo el PPA de Launchpad |
| Fedora Server o Workstation (amd64) | GitLab |
| Arch Linux (amd64) | GitLab |

{{% notice style="note" title="¿Otro sistema?" %}}
¿Está usando un sistema distinto (otra distribución, una versión de
Ubuntu no compatible, Raspberry Pi OS...)? El script lo comprueba por
usted y se detiene con un mensaje claro en lugar de hacer algo
incorrecto - consulte en su lugar
[Instalación manual]({{% relref "manual.es.md" %}}).
{{% /notice %}}

Una vez instalado, abra una terminal — directamente en la máquina, o
por SSH desde otro ordenador — con una cuenta que pueda usar `sudo`.

---

## 2. Descargue el script

Copie el siguiente comando, péguelo en la terminal y pulse Enter:

```bash
wget https://gitlab.ostserver.fr/ost/ostserver/-/raw/main/ostserver-setup.sh
```

No ocurre nada en pantalla si funciona correctamente — es normal. Un
nuevo archivo, `ostserver-setup.sh`, existe ahora en su carpeta
actual.

---

## 3. Ejecute el script

```bash
chmod +x ostserver-setup.sh
./ostserver-setup.sh
```

El script se encarga entonces de todo por sí mismo. Algunas cosas que
debe esperar:

- Le indica qué sistema ha detectado, y le avisa primero si nota algo
  ya presente en la máquina que conviene conocer (una instalación de
  OST existente, nginx ya presente para otra cosa...). En este punto
  todavía no se toca nada.
- Pregunta todo lo que necesita saber **de antemano**, todo a la vez -
  no a mitad de camino, como solían hacer los scripts de instalación
  antiguos. Qué origen de paquete usar (cuando hay elección), qué
  versión, qué instalar (una instalación completa, una mínima solo
  con el back-end, o elegir los componentes uno por uno), y si desea
  añadir archivos de índice extra de `astrometry.net` para
  configuraciones de distancia focal larga. Una pantalla azul
  gestiona cada pregunta: **teclas de flecha** para moverse,
  **Espacio** para marcar/desmarcar, **Tab** y luego **Enter** para
  confirmar. Si no está seguro sobre los archivos de índice, deje
  todo sin marcar — siempre podrá añadirlos más tarde (vea
  [Actualizaciones posteriores](#actualizaciones-posteriores)).
- Le pedirá **su contraseña** una vez, cerca del principio (`sudo`,
  para instalar paquetes del sistema) - y permanece autenticado
  durante el resto de la ejecución a partir de ese momento, incluso
  si un paso tarda un rato.
- En **Arch Linux**, instalar `astrometry.net` y los drivers INDI de
  terceros compilan código real directamente desde el código fuente -
  es normal ver pasar páginas de salida del compilador, y que cada
  uno tarde varios minutos.
- En **Fedora**, los drivers INDI de terceros proceden de un
  repositorio COPR mantenido por la comunidad (no uno oficial de
  Fedora/RPM Fusion) - el script le avisa de ello antes de usarlo.
  También abre los puertos que necesitan la interfaz web y el
  WebSocket (`firewalld` bloquea ambos por defecto en Fedora, a
  diferencia de Ubuntu/Arch).
- Muestra mensajes de progreso mientras descarga e instala. Esto
  puede tardar unos minutos según su conexión a Internet.

Al final del todo, muestra dos direcciones, por ejemplo:

```
Web UI: http://192.168.1.42/
Documentation: http://192.168.1.42/documentation/
```

{{% notice style="note" title="En su propio idioma" %}}
El script habla inglés, francés, alemán, español e italiano, según el
idioma con el que ya esté configurado su sistema. No hay nada que
configurar.
{{% /notice %}}

---

## Listo

Abra la primera dirección (`Web UI: ...`) en un navegador web, desde
cualquier dispositivo de la misma red local que la máquina en la que
acaba de instalar OST. Debería ver la interfaz de OST.

---

## Actualizaciones posteriores

Ejecute exactamente el mismo script otra vez, en la misma máquina,
siempre que quiera actualizar. Reconoce que ya configuró esta máquina,
muestra un breve resumen de lo que está instalado, y actualiza el
paquete en lugar de volver a preguntar todo — lo único que vuelve a
preguntar es si desea añadir más archivos de índice de
`astrometry.net`.

```bash
./ostserver-setup.sh
```

Si ya no tiene el archivo, descárguelo de nuevo del mismo modo que en
el paso 2 — ejecutar una copia antigua sigue funcionando, pero obtiene
las últimas correcciones descargándolo de nuevo primero.

---

{{% notice style="info" title="¿Necesita más control?" %}}
Este script toma decisiones razonables por usted (SSL desactivado,
estructura de carpetas estándar, nginx como servidor web). Si
necesita algo diferente, consulte en su lugar
[Instalación manual]({{% relref "manual.es.md" %}}) — mismo
resultado, con cada paso explicado y ajustable.
{{% /notice %}}
