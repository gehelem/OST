---
title: Instalación mediante script
weight: 5
description: "Instalar o actualizar OST en cualquier sistema compatible con un único script"
---

{{% notice style="tip" title="Ideal para principiantes" %}}
¿Nunca ha usado antes una línea de comandos de Linux? Esta es la
página para usted. La única habilidad que necesita es saber abrir una
terminal y pegar texto en ella.
{{% /notice %}}

Un único script, `ostserver-setup.sh`, instala todo lo necesario en
una sola máquina: el back-end de OST, la interfaz web, nginx, INDI,
`astrometry.net` y la documentación que está leyendo ahora mismo. El
mismo script también se encarga de las actualizaciones posteriores —
vea [Actualizaciones posteriores](#actualizaciones-posteriores) más
abajo.

---

## Antes de empezar

Necesita:

- Una **instalación nueva** de uno de los sistemas siguientes —
  no hace falta hacer nada más en ella de antemano, el script se
  encarga de sus propios requisitos previos.
- **Acceso a ella**: directamente en la máquina con teclado y
  pantalla, o por SSH desde otro ordenador. En cualquier caso,
  necesita una cuenta que pueda usar `sudo`.

| Sistema | De dónde procede el paquete de OST |
|---|---|
| Ubuntu 24.04 LTS "Noble" (amd64) | GitLab |
| Ubuntu 26.04 LTS "Resolute" (amd64) | GitLab, o el PPA de Launchpad — usted elige, el script lo pregunta |
| Ubuntu 26.04 LTS "Resolute" (arm64 — Raspberry Pi) | PPA de Launchpad |
| Fedora (amd64) | GitLab |
| Arch Linux (amd64) | GitLab |

{{% notice style="note" title="¿Otro sistema?" %}}
¿Está usando un sistema distinto (otra distribución, una versión de
Ubuntu no compatible, Raspberry Pi OS...)? El script lo comprueba por
usted y se detiene con un mensaje claro si no reconoce su sistema - sin
riesgo de que haga algo incorrecto. Consulte en su lugar
[Instalación manual]({{% relref "manual.es.md" %}}).
{{% /notice %}}

---

## 1. Descargue el script

Abra una terminal (directamente en la máquina, o por SSH), copie el
siguiente comando, péguelo y pulse Enter:

```bash
wget https://gitlab.ostserver.fr/ost/ostserver/-/raw/main/ostserver-setup.sh
```

No ocurre nada en pantalla si funciona correctamente — es normal. Un
nuevo archivo, `ostserver-setup.sh`, existe ahora en su carpeta
actual.

---

## 2. Ejecútelo

```bash
chmod +x ostserver-setup.sh
./ostserver-setup.sh
```

Esto es lo que debe esperar, en orden:

1. Le indica qué sistema ha detectado, y le avisa primero si nota
   algo ya presente en la máquina que conviene conocer (una
   instalación de OST existente, nginx ya presente para otra cosa...).
   En este punto todavía no se toca nada.
2. Pregunta todo lo que necesita saber **de antemano**, todo a la
   vez — qué origen de paquete usar (cuando hay elección), qué
   versión, qué instalar (una instalación completa, una mínima solo
   con el back-end, o elegir los componentes uno por uno), y si
   desea añadir archivos de índice extra de `astrometry.net` para
   configuraciones de distancia focal larga. Una pantalla azul
   gestiona cada pregunta: **teclas de flecha** para moverse,
   **Espacio** para marcar/desmarcar, **Tab** y luego **Enter** para
   confirmar. Si no está seguro sobre los archivos de índice, deje
   todo sin marcar — siempre podrá añadirlos más tarde (vea
   [Actualizaciones posteriores](#actualizaciones-posteriores)).
3. A partir de ahí funciona totalmente por sí mismo — no necesita
   vigilarlo. Puede pedirle **su contraseña** una vez, cerca del
   principio (`sudo`, para instalar paquetes del sistema); después
   permanece autenticado durante el resto de la ejecución, incluso
   si un paso tarda un rato (compilar un paquete en Arch, o una
   descarga grande, pueden tardar varios minutos de verdad).
4. Van pasando mensajes de progreso mientras descarga e instala.
   Esto es normal y puede tardar unos minutos según su conexión a
   Internet.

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

## 3. Abra la interfaz web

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
el paso 1 — ejecutar una copia antigua sigue funcionando, pero
obtiene las últimas correcciones descargándolo de nuevo primero.

---

{{% notice style="info" title="¿Necesita más control?" %}}
Este script toma decisiones razonables por usted (SSL desactivado,
estructura de carpetas estándar, nginx como servidor web). Si
necesita algo diferente, consulte en su lugar
[Instalación manual]({{% relref "manual.es.md" %}}) — mismo
resultado, con cada paso explicado y ajustable.
{{% /notice %}}
