---
title: Analizzare un crash
weight: 32
description: "Installare i simboli di debug, attivare i core dump e analizzare un crash con gdb"
---

`ostserver` e `ostserver-complete` vengono distribuiti senza informazioni di debug (per mantenere il pacchetto leggero). Un pacchetto separato, `ostserver-dbgsym`, contiene queste informazioni estratte in file indicizzati per build-id — lo stesso meccanismo dei pacchetti `-dbgsym` automatici di Debian. Installatelo quando avete bisogno di una vera pila di chiamate leggibile dopo un crash, invece di una serie di indirizzi `??`.

---

## 1. Installare ostserver-dbgsym

Scaricatelo dalla stessa fonte di `ostserver`/`ostserver-complete`, seguendo la stessa convenzione di nome `<pacchetto>_<canale>_<suffisso>` (vedere [Installazione manuale]({{% relref "manual.it.md" %}})):

```bash
DEB=ostserver-dbgsym_latest_2604_amd64.deb   # Ubuntu 26.04 (Resolute)
# DEB=ostserver-dbgsym_latest_2404_amd64.deb # Ubuntu 24.04 (Noble)
# DEB=ostserver-dbgsym_latest_2204_amd64.deb # Ubuntu 22.04 (Jammy)

wget "https://gitlab.ostserver.fr/api/v4/projects/1/packages/generic/latest/latest/${DEB}"
sudo apt install -y "./${DEB}"
```

{{% notice style="warning" title="Deve corrispondere esattamente alla versione installata" %}}
I simboli di debug sono associati a un binario per build-id, non per nome — una versione diversa non risolve nulla. Se seguite una versione specifica invece di `latest`, scaricate il pacchetto dbgsym di quella stessa versione, e reinstallatelo ogni volta che aggiornate `ostserver`/`ostserver-complete`.
{{% /notice %}}

{{% notice style="note" title="Installato tramite il PPA Launchpad?" %}}
Questa pagina copre il pacchetto scaricato da GitLab. Il PPA Launchpad produce i propri simboli di debug tramite il meccanismo automatico dei ddeb di Ubuntu, pubblicato separatamente dal PPA principale — non trattato qui.
{{% /notice %}}

`ostserver-dbgsym` è voluminoso (non contiene *altro* che informazioni di debug) ed è utile solo durante un'investigazione attiva — `sudo apt remove ostserver-dbgsym` una volta terminato.

---

## 2. Attivare i core dump per il servizio

Di default, un `ostserver` che va in crash può non lasciare nulla di utilizzabile. La soluzione più semplice è `systemd-coredump`, dato che `ostserver` funziona già come servizio systemd:

```bash
systemctl status systemd-coredump.socket
```

Se non è installato:

```bash
sudo apt install systemd-coredump
```

Poi assicuratevi che il servizio stesso sia autorizzato a produrre un dump:

```bash
sudo systemctl edit ostserver.service
```

Aggiungete:

```ini
[Service]
LimitCORE=infinity
```

Salvate, poi ricaricate e riavviate:

```bash
sudo systemctl daemon-reload
sudo systemctl restart ostserver
```

---

## 3. Avviare il processo manualmente (per riprodurre un crash in diretta)

Per catturare un crash nel momento in cui si verifica invece di aspettare che accada, arrestate il servizio e rilanciate lo stesso binario con gli stessi argomenti sotto `gdb`, con lo stesso utente:

```bash
sudo systemctl stop ostserver

sudo -u ostserver bash -c '
  grep -v "^[[:space:]]*#" "$HOME/.ost/ostserver.parms" 2>/dev/null \
    | grep -v "^[[:space:]]*$" \
    | xargs -d "\n" gdb --args /usr/bin/ostserver
'
```

Questo riutilizza esattamente lo stesso meccanismo di analisi degli argomenti usato da `ostserver.service` stesso (vedere [Gestire il servizio ostserver]({{% relref "service.it.md" %}})), così che l'avvio manuale si comporti come il servizio reale. Dentro `gdb`:

```
(gdb) run
```

Riproducete il crash. Quando si verifica:

```
(gdb) bt full
```

Una volta terminato, riavviate il servizio reale:

```bash
sudo systemctl start ostserver
```

---

## 4. Analizzare un crash già avvenuto

Con `systemd-coredump` installato (passo 2), ogni crash viene catturato automaticamente — nulla da configurare in più:

```bash
coredumpctl list ostserver
coredumpctl debug ostserver
```

`coredumpctl debug` apre direttamente `gdb` sull'ultimo dump, con i simboli risolti automaticamente da `ostserver-dbgsym` per build-id. Da qui:

```
(gdb) bt full
(gdb) thread apply all bt
```

{{% notice style="tip" title="Niente systemd-coredump?" %}}
Senza di esso, un crash lascia un file core solo se `ulimit -c` lo permette e `kernel.core_pattern` punta verso una posizione sensata — in tal caso apritelo direttamente:

```bash
gdb /usr/bin/ostserver /percorso/del/file-core
```

`gdb` trova il file `.debug` corrispondente sotto `/usr/lib/debug/.build-id/` allo stesso modo, senza bisogno di opzioni aggiuntive.
{{% /notice %}}

L'output di `bt full` (o `thread apply all bt` per un crash multi-thread) è ciò che vale la pena conservare — è questa la parte da allegare a una segnalazione di bug.
