---
title: Depurar un bloqueo
weight: 32
description: "Instalar los símbolos de depuración, habilitar los core dumps y analizar un bloqueo con gdb"
---

`ostserver` y `ostserver-complete` se distribuyen sin información de depuración (el binario se recorta para mantener el paquete ligero). Un paquete separado, `ostserver-dbgsym`, contiene esa información extraída en sus propios archivos indexados por build-id — el mismo mecanismo que usan los paquetes `-dbgsym` automáticos de Debian. Instálelo cuando necesite una traza de pila real y legible tras un bloqueo, en lugar de una sucesión de direcciones `??`.

---

## 1. Instalar ostserver-dbgsym

Descárguelo desde el mismo sitio donde obtuvo `ostserver`/`ostserver-complete`, siguiendo la misma convención de nombre `<paquete>_<canal>_<sufijo>` (ver [Instalación manual]({{% relref "manual.es.md" %}})):

```bash
DEB=ostserver-dbgsym_latest_2604_amd64.deb   # Ubuntu 26.04 (Resolute)
# DEB=ostserver-dbgsym_latest_2404_amd64.deb # Ubuntu 24.04 (Noble)
# DEB=ostserver-dbgsym_latest_2204_amd64.deb # Ubuntu 22.04 (Jammy)

wget "https://gitlab.ostserver.fr/api/v4/projects/1/packages/generic/latest/latest/${DEB}"
sudo apt install -y "./${DEB}"
```

{{% notice style="warning" title="Debe coincidir exactamente con su versión instalada" %}}
Los símbolos de depuración se asocian a un binario por build-id, no por nombre — una versión distinta no resuelve nada. Si sigue una versión concreta en lugar de `latest`, descargue el paquete dbgsym de esa misma versión, y reinstálelo cada vez que actualice `ostserver`/`ostserver-complete`.
{{% /notice %}}

{{% notice style="note" title="¿Instalado desde el PPA de Launchpad?" %}}
Esta página cubre el paquete descargado desde GitLab. El PPA de Launchpad genera sus propios símbolos de depuración mediante el mecanismo automático de ddebs de Ubuntu, publicado por separado del PPA principal — no se cubre aquí.
{{% /notice %}}

`ostserver-dbgsym` es voluminoso (no contiene *más que* información de depuración) y solo es útil mientras se investiga algo de forma activa — `sudo apt remove ostserver-dbgsym` una vez terminado.

---

## 2. Habilitar los core dumps para el servicio

Por defecto, un `ostserver` que se bloquea puede no dejar nada que examinar. La forma más simple es `systemd-coredump`, ya que `ostserver` se ejecuta como servicio systemd:

```bash
systemctl status systemd-coredump.socket
```

Si no está instalado:

```bash
sudo apt install systemd-coredump
```

Luego asegúrese de que el propio servicio tiene permiso para generar un dump:

```bash
sudo systemctl edit ostserver.service
```

Añada:

```ini
[Service]
LimitCORE=infinity
```

Guarde, luego recargue y reinicie:

```bash
sudo systemctl daemon-reload
sudo systemctl restart ostserver
```

---

## 3. Ejecutar el proceso manualmente (para reproducir un bloqueo en directo)

Para capturar un bloqueo en el momento en que ocurre en lugar de esperar a que suceda, detenga el servicio y relance el mismo binario con los mismos argumentos bajo `gdb`, con el mismo usuario:

```bash
sudo systemctl stop ostserver

sudo -u ostserver bash -c '
  grep -v "^[[:space:]]*#" "$HOME/.ost/ostserver.parms" 2>/dev/null \
    | grep -v "^[[:space:]]*$" \
    | xargs -d "\n" gdb --args /usr/bin/ostserver
'
```

Esto reutiliza exactamente el mismo mecanismo de análisis de argumentos que usa el propio `ostserver.service` (ver [Gestionar el servicio ostserver]({{% relref "service.es.md" %}})), de modo que esta ejecución manual se comporta como el servicio real. Dentro de `gdb`:

```
(gdb) run
```

Reproduzca el bloqueo. En el momento en que ocurra:

```
(gdb) bt full
```

Cuando termine, reinicie el servicio real:

```bash
sudo systemctl start ostserver
```

---

## 4. Analizar un bloqueo que ya ocurrió

Con `systemd-coredump` instalado (paso 2), cada bloqueo se captura automáticamente — no hay nada más que configurar:

```bash
coredumpctl list ostserver
coredumpctl debug ostserver
```

`coredumpctl debug` abre directamente `gdb` sobre el dump más reciente, con los símbolos resueltos automáticamente desde `ostserver-dbgsym` por build-id. A partir de ahí:

```
(gdb) bt full
(gdb) thread apply all bt
```

{{% notice style="tip" title="¿Sin systemd-coredump?" %}}
Sin él, un bloqueo solo deja un archivo core si `ulimit -c` lo permite y `kernel.core_pattern` apunta a un lugar sensato — en ese caso, abra directamente ese archivo:

```bash
gdb /usr/bin/ostserver /ruta/al/archivo-core
```

`gdb` encuentra el archivo `.debug` correspondiente bajo `/usr/lib/debug/.build-id/` de la misma forma, sin necesidad de ninguna opción adicional.
{{% /notice %}}

La salida de `bt full` (o `thread apply all bt` para un bloqueo multi-hilo) es lo que merece conservarse — es la parte que hay que adjuntar a un informe de error.
