---
title: Controller, GlobalDatastore e file
weight: 30
description: "Ciò che non è un modulo ordinario: dati del controller, carico di sistema, configurazioni, modulo GlobalDatastore, file system"
---

Questa pagina descrive ciò che esce dallo schema « moduli → proprietà → elementi » delle pagine precedenti: i **dati del controller**, il modulo centrale **`GlobalDatastore`** e il **file system** del server. Un client che si limita a mostrare i moduli non ne ha bisogno; un client che vuole offrire ciò che propone una pagina di parametri globali (configurazioni, driver INDI, carico del server, attrezzatura, immagini) deve gestirli.

## I dati del controller (`controllerdata`)

Il controller è il componente del server che carica i moduli e pilota il server INDI integrato. Espone i propri dati nel dump, sotto la chiave `controllerdata` (vedi [`d`]({{% relref "server-messages.it.md" %}}#d)), poi li mantiene aggiornati con messaggi [`uc`]({{% relref "server-messages.it.md" %}}#uc).

| Chiave | Contenuto |
|---|---|
| `availableconfs` | Configurazioni di moduli salvate: oggetto `nome della configurazione → elenco di {modulelabel, moduletype, profilename}` |
| `currentconf` | Nome della configurazione corrente |
| `banner` | Banner del server (testo libero, opzione `--banner`) |
| `git` | Versione del server: `Gitdate`, `Githash`, `Gitmessage`, `Gittag` |
| `libraries` | Librerie di moduli disponibili, un oggetto di metadati per libreria — le chiavi sono **con prefisso `libost`** (`libostfocus`, `libostdummy`...); rimuoverlo prima di passarlo a [`ML`]({{% relref "client-messages.it.md" %}}#ml). Rilette da [`MR`]({{% relref "client-messages.it.md" %}}#mr) |
| `profiles` | Profili disponibili: oggetto `nome libreria trasformato → elenco di nomi di profilo` — vedi la convenzione di chiave qui sotto |
| `indiserver` | `"N"` se il server INDI integrato è disattivato (`--indiserver`); altrimenti `"U"` una volta confermato in esecuzione, `"D"` una volta che non lo è più (avvio fallito, crash, o arresto) |
| `indidrivers` | Catalogo dei driver INDI dichiarati nei file XML di INDI: elenco di `{binary, family, label, mdpd, manufacturer, version, installed}` — vedi [Server INDI e driver](#indi-server-and-drivers) |
| `indiactivedrivers` | Dispositivi INDI presenti, un elemento per dispositivo: elenco di `{binary, family, label, name, onBus, connection, interfaces, driverExec, driverVersion, message, messageTime}` |
| `indidriverstatus` | Stato di ogni processo di driver INDI, un elemento per binario di driver — vedi [Stato dei driver](#indi-driver-status) |
| `activeequipment` | Attrezzatura avviata con `YE`: `{name, drivers, devices, unresolved, startedAt}` — vedi [Attrezzature](#equipment-rigs) |
| `configurationsetups` | Setup delle configurazioni salvati: oggetto `nome della configurazione → {equipment, optic, guideoptic}` — vedi [Setup delle configurazioni](#configuration-setups) |
| `serialdevices` | Dispositivi USB-seriali attualmente connessi, per l'abbinamento manuale dei driver — vedi [Rilevamento automatico dell'hardware](#hardware-auto-detect) più sotto |
| `systemwatcher` | Carico del server, vedi più avanti |
| `files`, `folders` | Copia di `d.files.files` e `d.files.folders`, vedi [File system](#fichiers) |
| `selecteditems` | Percorsi del webroot attualmente scelti per l'esportazione, vedi [Esportazione di file](#file-export) |
| `zipjobs` | Job di esportazione (in corso e terminati), vedi [Esportazione di file](#file-export) |

{{% notice style="warning" title="Chiave di `profiles`: non il nome della libreria così com'è, non `infos.template`" %}}
`profiles` è indicizzato dal **nome della libreria** del modulo (la stessa stringa passata come `lib` a [`ML`]({{% relref "client-messages.it.md" %}}#ml), cioè la chiave in `controllerdata.libraries` senza il prefisso `libost`) — ma trasformata: **prima lettera maiuscola, il resto minuscolo** (`"focus"` → `"Focus"`, non una semplice capitalizzazione — un nome di libreria con un'altra maiuscola verrebbe comunque appiattito, es. un ipotetico `"myFocus"` → `"Myfocus"`). Questa chiave non è né il nome/etichetta dell'istanza del modulo, né necessariamente identica a `infos.template` (di solito coincidono in pratica, ma i due sono impostati indipendentemente e nulla nel protocollo lo garantisce).

Questa convenzione non è documentata altrove e non è imposta dal backend — è stata ricostruita analizzando la logica di ricerca di Rooster. Due client indipendenti costruiti solo a partire da questa documentazione ci sono cascati (un selettore di profili che si rendeva silenziosamente vuoto). Se devi cercare i profili disponibili di un modulo, riproduci esattamente questa trasformazione sul nome della libreria invece di indovinare.
{{% /notice %}}

{{% notice style="warning" title="`uc`: una chiave per messaggio, valore sostituito in blocco" %}}
Un messaggio `uc` porta **una sola chiave** di `controllerdata`, e il suo valore sostituisce **interamente** quello precedente (nessuna fusione). Un client che legge solo la prima chiave del payload (come fa Rooster) è quindi corretto finché il server invia una sola chiave per messaggio, il che oggi è vero.
{{% /notice %}}

### `systemwatcher`: carico del server {#systemwatcher-server-load}

Il server misura il proprio carico a intervalli regolari e lo diffonde a tutti i client. L'intervallo si regola con l'opzione `--systemwatchinterval` (secondi, **10 per impostazione predefinita** se assente; non più disattivabile - `0` o un valore non valido ricade su 30s). Il messaggio è un normale `uc`, e l'ultimo valore è presente anche in `controllerdata.systemwatcher` del dump.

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

| Campo | Significato |
|---|---|
| `cpu.load_1m` / `load_5m` / `load_15m` | **Carico medio** del sistema (come `/proc/loadavg`), **non una percentuale di utilizzo**: 1.0 = un core saturo in media |
| `ram.used_mb` / `total_mb` | Memoria utilizzata (totale − disponibile) e totale, in MB |
| `disks[]` | Un elemento per dispositivo di archiviazione montato (`/dev/*`, esclusi i `loop`): `device`, `mountpoint`, `used_gb`, `total_gb` |
| `network[]` | Un elemento per interfaccia (escluso `lo`): velocità `rx_kbps` / `tx_kbps` misurate tra due messaggi; la prima misura di un'interfaccia vale 0 |
| `temperatures[]` | Sensori hardware del processore: `type`, `temp_c`. **L'elenco può essere vuoto** a seconda della macchina (vengono letti solo i sensori Intel `coretemp` e AMD `k10temp`) |
| `indiosprocesses[]` | Inventario grezzo a livello OS di ogni processo `indiserver`/`indi_*` effettivamente in esecuzione (`pid`, `ppid`, `binary`), orfani o duplicati inclusi — taskmanager di diagnostica, vedi [Server INDI e driver](#indi-server-and-drivers) più sotto |

{{% notice style="tip" title="Non presumere che gli array siano popolati" %}}
`disks`, `network` e soprattutto `temperatures` possono essere vuoti. Un client deve nascondere la sezione corrispondente invece di mostrare una tabella vuota. Il protocollo non fornisce il numero di core del server: un indicatore di CPU non può quindi essere una vera percentuale, il valore va mostrato come carico.
{{% /notice %}}

## Configurazioni e ciclo di vita dei moduli

Una **configurazione** è un insieme denominato di moduli (libreria, etichetta, profilo) che il server può ricaricare in un colpo solo. L'elenco si trova in `controllerdata.availableconfs`, la configurazione attiva in `controllerdata.currentconf`.

| Azione | Comando | Dettaglio |
|---|---|---|
| Caricare una configurazione | [`CL`]({{% relref "client-messages.it.md" %}}#cl) | Carica tutti i moduli della configurazione |
| Salvare la configurazione corrente | [`CS`]({{% relref "client-messages.it.md" %}}#cs) | Con il nome indicato |
| Eliminare una configurazione salvata | [`CD`]({{% relref "client-messages.it.md" %}}#cd) | Per nome - non tocca ciò che è attualmente caricato |
| Creare una configurazione salvata vuota | [`CE`]({{% relref "client-messages.it.md" %}}#ce) | Setup obbligatorio - senza moduli, a differenza di `CS` |
| Aggiungere/aggiornare un modulo di una configurazione salvata | [`CA`]({{% relref "client-messages.it.md" %}}#ca) | Modifica direttamente il record salvato, non la sessione in corso |
| Rimuovere un modulo di una configurazione salvata | [`CK`]({{% relref "client-messages.it.md" %}}#ck) | Per label - idem, modifica direttamente il record salvato |
| Aggiornare il setup di una configurazione salvata | [`CU`]({{% relref "client-messages.it.md" %}}#cu) | Solo attrezzatura/ottiche, non l'elenco dei moduli |
| Caricare un modulo | [`ML`]({{% relref "client-messages.it.md" %}}#ml) | Libreria, etichetta, profilo facoltativo |
| Scaricare un modulo | [`MK`]({{% relref "client-messages.it.md" %}}#mk) | Per nome del modulo |

I moduli effettivamente caricati sono quelli del dump (`d.m`); compaiono e scompaiono tramite [`aa`]({{% relref "server-messages.it.md" %}}#aa) e [`dm`]({{% relref "server-messages.it.md" %}}#dm). La configurazione **non contiene mai** `GlobalDatastore` (vedi sotto), che è sempre presente.

{{% notice style="note" title="Una configurazione avvia la propria attrezzatura, non un elenco di driver congelato" %}}
`CL` avvia i driver INDI di cui ha bisogno l'attrezzatura della configurazione, allo stesso modo in cui lo farebbe [`YE`]({{% relref "client-messages.it.md" %}}#indi) — vedi [Setup delle configurazioni](#configuration-setups). Non esiste più un'istantanea congelata di driver da tenere allineata con l'elenco dei moduli.
{{% /notice %}}

{{% notice style="note" title="Eliminare una configurazione salvata" %}}
[`CD`]({{% relref "client-messages.it.md" %}}#cd) rimuove una configurazione salvata (e il suo eventuale setup) dal database — senza toccare ciò che è attualmente caricato/in esecuzione, scompare solo il record salvato. Una configurazione che un client non vuole più resterebbe altrimenti indefinitamente in `controllerdata.availableconfs` (prima di `CD`, poteva solo essere sovrascritta con lo stesso nome da un altro `CS`).
{{% /notice %}}

{{% notice style="note" title="Modificare una configurazione salvata senza caricarla" %}}
[`CE`]({{% relref "client-messages.it.md" %}}#ce), [`CA`]({{% relref "client-messages.it.md" %}}#ca), [`CK`]({{% relref "client-messages.it.md" %}}#ck) e [`CU`]({{% relref "client-messages.it.md" %}}#cu) costruiscono o modificano l'elenco dei moduli o il setup di una configurazione salvata direttamente nel database, indipendentemente da `controllerdata.currentconf` e da quali moduli sono caricati in questo momento. `CS`/`CL` restano gli unici comandi che toccano la sessione in corso - questi quattro non avviano, uccidono o riconfigurano mai un modulo in esecuzione, cambiano solo ciò che `CL` caricherà in seguito.
{{% /notice %}}

### Setup delle configurazioni (`configurationsetups`) {#configuration-setups}

Una configurazione può avere un setup: l'attrezzatura (una riga della griglia `equipments` di GlobalDatastore), l'ottica principale e l'ottica di guida (righe della griglia `optics`) con cui viene usata, per nome. Il server lo conserva nella tabella `CONFIGURATIONSETUPS`, con il nome della configurazione come chiave. Un'attrezzatura non contiene ottiche, perché la stessa attrezzatura si usa con più tubi: l'abbinamento appartiene alla configurazione.

`CS` salva il setup quando il suo campo facoltativo `setup` ha un `equipment` non vuoto; senza di esso, il setup salvato con quel nome viene mantenuto. [`CU`]({{% relref "client-messages.it.md" %}}#cu) lo aggiorna da solo, senza salvare l'elenco dei moduli della sessione in corso. `CD` lo elimina. Le configurazioni salvate in precedenza non hanno setup.

```json
"configurationsetups": {
  "Sim": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" }
}
```

`CL` legge il setup della configurazione e avvia la sua attrezzatura allo stesso modo in cui lo farebbe [`YE`]({{% relref "client-messages.it.md" %}}#indi) (vedi [Attrezzature](#equipment-rigs)) — una configurazione senza attrezzatura impostata non avvia alcun driver, e il server registra un avviso. Il setup non cambia l'ottica dei moduli caricati: questa parte resta solo descrittiva, per il wizard di setup del client web e il pannello delle configurazioni.

### Server INDI e driver {#indi-server-and-drivers}

A meno che `controllerdata.indiserver` non valga `"N"`, il server pilota un'istanza INDI integrata. I comandi [`YA`/`YZ`/`YL`/`YR`/`YS`]({{% relref "client-messages.it.md" %}}#indi) la avviano, la arrestano e gestiscono i driver; `controllerdata.indidrivers` fornisce il catalogo disponibile e `controllerdata.indiactivedrivers` ciò che è in esecuzione. `binary` è il valore da passare come `driver` in `YL`, `YR` e `YS`. `controllerdata.indidriverstatus` indica se ogni processo di driver è effettivamente in esecuzione.

`controllerdata.indidrivers` è il catalogo, letto dai file XML di INDI. Un elemento per driver:

| Campo (`indidrivers[]`) | Significato |
|---|---|
| `label` | Nome del driver nel catalogo, per la visualizzazione |
| `binary` | Eseguibile del driver, il valore da passare come `driver` in `YL`, `YR` e `YS` |
| `family` | Gruppo di dispositivi INDI (`CCDs`, `Telescopes`, `Focusers`, `Filter Wheels`...); serve a raggruppare i driver per tipo di dispositivo |
| `mdpd` | `true` se un solo processo di questo binario può registrare più dispositivi ("multiple devices per driver") |
| `manufacturer` | Attributo `manufacturer` del driver nel file XML, `""` se assente |
| `version` | Versione del driver dichiarata nel file XML, `""` se assente |
| `installed` | `true` se il binario si trova nel `PATH` o nella cartella di `indiserver`. Un elemento con `false` è dichiarato nell'XML ma non può essere avviato |

`controllerdata.indiactivedrivers` ha un elemento per ogni dispositivo presente sul bus INDI:

| Campo (`indiactivedrivers[]`) | Significato |
|---|---|
| `name` | Nome reale del dispositivo sul bus; vale `label` finché il dispositivo non si registra. Un binario mdpd può registrare più dispositivi, quindi `name` e `label` possono differire |
| `label` | Nome nel catalogo del driver avviato |
| `binary` | Eseguibile del driver. Per un dispositivo non avviato da OST, compilato da `driverExec` appena noto |
| `family` | Gruppo di dispositivi INDI, preso dall'elemento del catalogo per `binary` |
| `onBus` | `true` appena il device è registrato sul bus. `false` per la voce pubblicata quando OST avvia un driver: il suo `name` è allora il label del catalogo, spesso diverso dal vero nome del device. Non scegliere né salvare un nome di device da una voce con `onBus: false` |
| `connection` | `connected`, `connecting`, `disconnected`, `error` o `unknown`, vedi la tabella seguente |
| `interfaces` | Tipi di dispositivo dichiarati dal driver. Decodificati dalla maschera di bit `DRIVER_INFO.DRIVER_INTERFACE` con una tabella di nomi fissa, in ordine di bit: `telescope`, `ccd`, `guider`, `focuser`, `filter`, `dome`, `gps`, `weather`, `ao`, `dustcap`, `lightbox`, `detector`, `rotator`, `spectrograph`, `correlator`, `aux`, `output`, `input`, `power`, `imu`, `pac`. I bit sconosciuti vengono ignorati. `[]` finché non noto |
| `driverExec` | Eseguibile a cui appartiene il dispositivo (`DRIVER_INFO.DRIVER_EXEC`), `""` finché non noto |
| `driverVersion` | Versione del driver dichiarata dal dispositivo (`DRIVER_INFO.DRIVER_VERSION`), `""` finché non nota |
| `message` | Ultimo messaggio inviato dal dispositivo, senza spazi ai lati, circa 200 caratteri al massimo, `""` se nessuno |
| `messageTime` | Ora di `message`, ISO 8601 UTC, `""` se nessuno |

`connection` deriva dalla proprietà switch `CONNECTION` del dispositivo:

| `connection` | Proprietà `CONNECTION` |
|---|---|
| `connected` | `CONNECT` a On, stato Ok o Idle |
| `connecting` | Stato Busy |
| `error` | Stato Alert |
| `disconnected` | `CONNECT` a Off |
| `unknown` | Proprietà non ancora ricevuta |

Un server più vecchio non invia i nuovi campi. Un client deve accettare elementi senza questi campi e trattarli come sconosciuti.

{{% notice style="warning" title="YA/YZ/YL/YR/YS non hanno una conferma dedicata" %}}
Nessuno di questi comandi invia un proprio messaggio di conferma. Per i driver, leggere [`indidriverstatus`](#indi-driver-status): dopo `YL`/`YR` il driver passa a `starting`, poi a `running` quando il suo dispositivo si registra, a `nodevice` se il processo è in esecuzione ma non trova hardware, o a `exited` se il processo si ferma. Dopo `YS` l'elemento esce dall'elenco quando il processo e i suoi dispositivi sono spariti. `indiactivedrivers[].connection` indica poi se ogni dispositivo è connesso. `YA`/`YZ` non producono alcun `uc` proprio, solo messaggi `l` (log) pensati per un umano; leggere invece `controllerdata.indiserver`, che traccia in diretta lo stato attivo/inattivo del server integrato (crash compresi).
{{% /notice %}}

### Stato dei driver (`indidriverstatus`) {#indi-driver-status}

`controllerdata.indidriverstatus` indica, per ogni binario di driver, se il processo del driver è in esecuzione e ha trovato il suo hardware. Il server lo costruisce da tre fonti: i processi OS locali (stessa scansione di `indiosprocesses`), i driver che OST ha ricevuto l'ordine di avviare, e i dispositivi presenti in `indiactivedrivers`. Un binario è elencato se almeno una di queste condizioni è vera: un processo locale lo esegue, OST lo ha avviato (`YL`, `YR`, `CL`, `YX`, `YW`, `YE`, vedi `requested`) e non lo ha fermato da allora (`YS`, `YF`, `YZ`), oppure un dispositivo presente gli appartiene.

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

| Campo (`indidriverstatus[]`) | Significato |
|---|---|
| `binary` | Eseguibile del driver, il valore da passare come `driver` in `YL`, `YR` e `YS` |
| `label` | Primo label del catalogo per questo binario, altrimenti il primo nome di dispositivo, altrimenti `binary` |
| `family` | Prima famiglia del catalogo per questo binario, `""` se non è nel catalogo |
| `state` | Stato del driver, vedi la tabella seguente |
| `pids` | PID dei processi OS locali che eseguono questo binario; `[]` se nessuno |
| `devices` | Nomi di tutti gli elementi di `indiactivedrivers` di questo binario (`indiactivedrivers[].name`), sul bus o non ancora. Può essere non vuoto in qualsiasi stato, per esempio `starting`, `nodevice` o `duplicate` |
| `requested` | `true` se OST ha ricevuto l'ordine di avviare questo driver (`YL`, `YR`, `CL`, `YX`, `YW`, `YE`) e non ha ricevuto alcun `YS`/`YF`/`YZ` da allora. Anche un `YL` su un driver già in esecuzione lo imposta |
| `startedAt` | Ora della richiesta di avvio, ISO 8601 UTC, `""` se `requested` è falso. Un `YL` su un driver già in esecuzione mantiene il valore esistente |

La prima regola che corrisponde dà lo stato:

| `state` | Regola | Significato |
|---|---|---|
| `duplicate` | Più di un processo locale esegue questo binario | Processi duplicati; terminare quelli in più con `YT` |
| `running` | Almeno uno dei suoi dispositivi è registrato sul bus | Il driver è attivo ed espone il suo o i suoi dispositivi |
| `starting` | Richiesto meno di 30 s fa, non `running` da questa richiesta, nessun dispositivo sul bus | Attendere |
| `nodevice` | Un processo locale è in esecuzione, nessun dispositivo sul bus | Il driver è attivo ma non ha trovato hardware (scollegato, porta errata, permessi) |
| `exited` | Richiesto, nessun processo, nessun dispositivo sul bus | Il driver si è fermato senza `YS` (crash, libreria mancante, errore hardware) |
| `nodevice` | Ogni altro caso: non richiesto, nessun processo, un dispositivo elencato in `indiactivedrivers` ma assente dal bus | Dispositivo noto ma assente dal bus |

Un dispositivo di `indiactivedrivers` non ancora registrato sul bus non conta per `running`. Una volta che un driver richiesto ha raggiunto `running`, non torna mai a `starting`, nemmeno nella sua finestra di 30 s: se i suoi dispositivi lasciano il bus, passa a `nodevice` o `exited`. Questo viene azzerato da `YS`, `YR`, `YZ`, o da un avvio che lancia davvero un nuovo processo. Quando un driver richiesto termina, i suoi dispositivi vengono tolti da `indiactivedrivers`, quindi `devices` è `[]` per un elemento `exited`.

L'elenco è ordinato per `family`, poi per `label`. Il server lo ricalcola a ogni tick del `systemwatcher`, quando un dispositivo si registra sul bus o lo lascia, quando cambia l'elenco dei dispositivi di `indiactivedrivers` (un aggiornamento solo di `connection`, `interfaces`, `driverExec`, `driverVersion` o `message` non lo provoca), ogni 2 s finché almeno un driver è `requested`, quando un driver viene avviato, fermato o ricaricato, quando la connessione al bus INDI viene persa e quando il server INDI viene fermato. Invia un `uc` solo se l'elenco differisce dall'ultimo inviato.

Quando un driver richiesto passa a `exited`, il server scrive un avviso nel log una sola volta. Un client gestisce questo stato con i comandi esistenti, non serve alcun nuovo comando:

- `YL` con questo `binary` riavvia il driver;
- `YS` con questo `binary` scarta l'elemento: rimette `requested` a falso e, poiché non restano né processo né dispositivo, l'elemento esce dall'elenco.

L'arresto del server INDI (`YZ`) rimette tutti i `requested` a falso. La perdita della connessione al bus INDI non li cambia.

Un server più vecchio non invia questa chiave. Un client può allora costruire un elemento `running` per ogni `binary` a partire da `indiactivedrivers`.

### Attrezzature (`activeequipment`) {#equipment-rigs}

Un'attrezzatura è un gruppo di righe della griglia `equipments` di GlobalDatastore con lo stesso `name`: una riga per device, ciascuna con un `device` (un nome di device INDI, o un binario di driver quando `role` vale `driver`) e un `role` (`camera`, `mount`, `focuser`, `filter`, `guidecamera`, `guidest4`, `gps`, `dome`, `weather`, o `driver` per un binario di driver aggiuntivo non legato ad alcun device). Due righe possono condividere lo stesso ruolo - es. due camere sulla stessa attrezzatura, ciascuna sul proprio tubo. Un'attrezzatura non contiene ottiche: è una configurazione ad abbinare un'attrezzatura alle sue ottiche (vedi [Setup delle configurazioni](#configuration-setups)).

[`YE`]({{% relref "client-messages.it.md" %}}#indi) avvia un'attrezzatura per nome. Il server:

1. trova il binario del driver di ogni riga: per una riga `driver`, il suo valore `device` è già il binario; per ogni altra riga, il binario del device attivo, il suo `DRIVER_EXEC`, il binario usato da questo device l'ultima volta che era attivo (il server conserva nome del device → binario nel suo database, da `DRIVER_EXEC`), la voce del catalogo il cui label corrisponde al nome del device (stessa regola dei driver mdpd), poi l'unico binario del catalogo del tipo del ruolo il cui produttore inizia il nome del device (es. «ToupTek ATR2600C» → `indi_toupcam_ccd`, label del catalogo «Toupcam»);
2. avvia il server INDI integrato se non è in esecuzione (non quando `indiserver` vale `"N"`);
3. avvia i driver. Finché un driver mdpd non ha ancora registrato il suo device, i driver mdpd successivi aspettano; gli altri driver partono subito;
4. connette ogni device dell'attrezzatura quando si registra, e connette i device già sul bus che non sono connessi.

È avviata una sola attrezzatura alla volta. A ogni `YE` vengono rilasciati i driver dell'attrezzatura avviata che la nuova lista non richiede, anche quando la stessa attrezzatura viene riavviata dopo una modifica della sua riga. [`YF`]({{% relref "client-messages.it.md" %}}#indi) rilascia i driver di un'attrezzatura; per un'attrezzatura che non è quella avviata, i driver usati dall'attrezzatura avviata vengono mantenuti. Rilasciare un driver lo ferma, o disconnette i suoi device quando `indiserver` vale `"N"`. Anche `YZ` azzera l'attrezzatura avviata.

Un nome di device senza driver trovato (il device non è sul bus e il suo nome non corrisponde ad alcun label del catalogo, cosa che accade con alcuni driver mdpd) compare in `unresolved` ed è registrato come avviso. Aggiungi il binario del suo driver come riga propria con ruolo `driver` per correggere.

```json
"activeequipment": {
  "name": "Sim rig",
  "drivers": ["indi_simulator_ccd", "indi_simulator_telescope"],
  "devices": ["CCD Simulator", "Telescope Simulator"],
  "unresolved": [],
  "startedAt": "2026-12-10T12:00:00Z"
}
```

| Campo (`activeequipment`) | Significato |
|---|---|
| `name` | Nome dell'attrezzatura avviata, `""` se nessuna |
| `drivers` | Binari dei driver avviati per l'attrezzatura |
| `devices` | Nomi dei device dell'attrezzatura (ogni nome una volta) |
| `unresolved` | Nomi di device senza driver trovato |
| `startedAt` | Ora del `YE`, ISO 8601 UTC, `""` se nessuna attrezzatura è avviata |

`YE` e `YF` non inviano una conferma propria: leggi `activeequipment` per l'attrezzatura, `indidriverstatus` per i driver e `indiactivedrivers[].connection` per i device. `CL` e `YX` usano la stessa coda di avvio: solo i driver mdpd si aspettano a vicenda, gli altri partono subito. La procedura guidata aggiunge una riga `driver` con i driver dei device scelti al suo interno (rotatori, coperture e altri accessori inclusi), così `YE` li avvia anche prima che i loro device siano sul bus.

{{% notice style="warning" title="Le modifiche alle griglie restano solo dopo il salvataggio del profilo" %}}
Le griglie `equipments`, `optics` e `locations` fanno parte del profilo di GlobalDatastore. `GC`, `GU` e `GD` cambiano solo la memoria del server. Invia `PS` a GlobalDatastore (profilo `default`) per mantenere la modifica dopo un riavvio. Il pannello delle attrezzature e la procedura guidata del client web lo inviano dopo le proprie modifiche.
{{% /notice %}}

### Rilevamento automatico dell'hardware {#hardware-auto-detect}

Due meccanismi complementari, entrambi basati sullo stesso percorso di avvio driver di `YL`, permettono a un client di avviare i driver INDI per l'hardware connesso senza che l'utente li scelga uno per uno dal catalogo.

**Livello 1 — hardware USB noto.** [`YX`]({{% relref "client-messages.it.md" %}}#indi) analizza i dispositivi USB attualmente connessi e confronta il vendor/product id di ciascuno con i file di regole udev già installati sulla macchina (il pacchetto SDK del produttore, o il pacchettizzamento proprio di indi-3rdparty/INDIGO) — non un elenco mantenuto dal server stesso, quindi un nuovo modello di camera o un nuovo id di accessorio viene riconosciuto non appena quel pacchetto viene aggiornato, senza bisogno di aggiornare il server. Una manciata di produttori privi di una regola utilizzabile per singolo prodotto (la cui regola udev concede permessi solo a livello di produttore) ricadono invece su un driver predefinito fisso. Avviare un candidato il cui hardware reale non è presente è innocuo — nulla si registra, e avviare di nuovo un driver già in esecuzione non ha effetto.

**Livello 2 — dispositivi USB-seriali.** Il vendor/product id di un adattatore USB-seriale generico non dice nulla su cosa sia realmente collegato, quindi questa metà è un abbinamento manuale fatto una volta per dispositivo: `controllerdata.serialdevices` (popolato da [`YQ`]({{% relref "client-messages.it.md" %}}#indi), senza payload) elenca ogni `/dev/ttyUSB*`/`/dev/ttyACM*` attualmente connesso, con un campo `knownBinary` già valorizzato per tutto ciò che è già stato abbinato in precedenza. Per una voce non abbinata, un client chiede all'utente quale sia il driver e invia [`YW`]({{% relref "client-messages.it.md" %}}#indi) con il `pairingKey` e il `devnode` di quella voce; il server avvia subito il driver e memorizza l'abbinamento, indicizzato dal numero di serie USB proprio dell'adattatore quando ne ha uno programmato, altrimenti dal suo percorso fisico sulla porta — in entrambi i casi, non `/dev/ttyUSBx` in sé, che non è garantito stabile tra un riavvio e l'altro. Un dispositivo abbinato viene poi risolto automaticamente a ogni `YX` successivo, esattamente come l'hardware di livello 1. [`YV`]({{% relref "client-messages.it.md" %}}#indi) annulla un abbinamento usando solo `key`, allo stesso modo in cui [`CD`]({{% relref "client-messages.it.md" %}}#cd) rimuove una configurazione salvata: scompare solo il record, un driver già avviato per quel dispositivo continua a funzionare.

| Campo (`serialdevices[]`) | Significato |
|---|---|
| `devnode` | Il percorso del device (`/dev/ttyUSBx`, `/dev/ttyACMx`) |
| `pairingKey` | Identificatore stabile da rinviare come `key` di `YW` |
| `vendorId` / `productId` | Gli id USB propri del chip dell'adattatore — identificano l'adattatore, non ciò che vi è collegato |
| `manufacturer` / `product` | Le stringhe USB proprie dell'adattatore, per la visualizzazione |
| `knownBinary` | Il driver a cui questo dispositivo è già stato abbinato, vuoto se non ancora |

{{% notice style="tip" title="YW imposta anche la porta del device prima che si connetta" %}}
Una volta che il driver avviato tramite `YW` registra il proprio device sul bus, il server imposta la sua proprietà INDI `DEVICE_PORT` sulla porta abbinata prima che avvenga qualsiasi auto-connessione — nulla da fare per il client, è interamente lato server.
{{% /notice %}}

### Taskmanager di diagnostica (`indiosprocesses` / `YT`)

`controllerdata.systemwatcher.indiosprocesses` (vedi [`systemwatcher`](#systemwatcher-server-load) sopra) è un inventario grezzo a livello OS di ogni processo `indiserver`/`indi_*` effettivamente in esecuzione, aggiornato a ogni tick del `systemwatcher` indipendentemente da `controllerdata.indiserver`. Si affianca a `indiactivedrivers`, non lo sostituisce: `indiactivedrivers` è a livello di bus, un elemento per **nome** di dispositivo distinto, quindi non può distinguere due processi OS duplicati che esibiscono lo stesso dispositivo — `indiosprocesses` può farlo, poiché elenca triplette grezze `pid`/`ppid`/`binary`.

[`YT`]({{% relref "client-messages.it.md" %}}#indi) termina uno di questi processi per PID. È disponibile deliberatamente qualunque sia il valore di `controllerdata.indiserver`, che il processo terminato sia o no quello avviato o ripreso dal server stesso — vedi l'avviso su `YT` in Messaggi Client → Server per la riverifica del PID lato server. Un'uccisione non richiede una resincronizzazione esplicita: quando un processo di driver muore, `indiserver` segnala i suoi dispositivi come spariti, e `indiactivedrivers` e `indidriverstatus` vengono aggiornati da lì. Se il processo terminato era l'`indiserver` tracciato dal server, `controllerdata.indiserver` passa immediatamente a `"D"`.

## Il modulo `GlobalDatastore` {#globaldatastore}

`GlobalDatastore` è un modulo **come gli altri nel dump** (`d.m.GlobalDatastore`, con proprietà, elementi, griglie, profili), ma il suo ruolo è centrale:

- è creato dal server **prima di tutti gli altri moduli** ed è **sempre presente**: `MK` su di esso viene rifiutato, e non è mai incluso in una configurazione;
- contiene il **riferimento condiviso dell'attrezzatura**, che tutti gli altri moduli consultano: ottiche, località, attrezzature (set di dispositivi) e server INDI.

Le sue griglie servono da sorgente per elenchi di scelta (LOV) con lo stesso nome, presenti in `d.lovs` (`optics`, `locations`, `equipments`, `servers`) e ricostruiti a ogni modifica della griglia - `equipments` a partire dal `name` di ogni riga, quindi elenca nomi di attrezzature anche se più righe ora ne condividono uno. Una LOV statica `equipmentroles`, non legata ad alcuna griglia, elenca i valori di ruolo (`camera`, `mount`, `focuser`, `filter`, `guidecamera`, `guidest4`, `gps`, `dome`, `weather`, `driver`). Gli altri moduli le usano così: scegliere un'ottica compila la focale e il diametro, scegliere una località compila latitudine, longitudine e altitudine, scegliere un set di attrezzature risolve i device dell'attrezzatura per ruolo (vedi [Attrezzature](#equipment-rigs)).

Proprietà esposte:

| Proprietà | Ruolo |
|---|---|
| `devices` | Set di attrezzature e GPS selezionati (`equipments`, `gps`) |
| `devicesactions` | Pulsanti: connettere/disconnettere i dispositivi, caricare le configurazioni (`condevs`, `discondevs`, `loadconfs`) |
| `server` | Host e porta del server INDI (`host`, `port`) |
| `serveractions` | Pulsanti: connettere/disconnettere il server INDI (`conserv`, `disconserv`) |
| `startup` | Caselle di avvio automatico (`indiatstart`, `devatstart`, `confsatstart`) |
| `equipments` | Griglia dei set di attrezzature |
| `locations` | Griglia delle località (icone `refresh` = leggere il GPS, `add` = aggiungere la riga corrente) |
| `optics` | Griglia delle ottiche |
| `servers` | Griglia dei server INDI |

Tutte le sue proprietà si manipolano con i messaggi standard (`SV`, `SA`, `GC`…, `I3`/`I4` su `locations`); un client generico le mostra come qualsiasi altro modulo. Rooster le presenta in una scheda dedicata della sua pagina di parametri, mantenendo le proprietà che hanno un profilo (`hasprofile`) e raggruppandole per `level1`/`level2`.

## File system {#fichiers}

Il server pubblica l'elenco dei file prodotti (immagini, sequenze, archivi) nella cartella `--webroot`, senza che il client debba interrogarlo. Questo meccanismo è indipendente dai moduli.

### Nel dump: `d.files`

```json
"files": {
  "folders": ["", "/Allsky", "/Sequencer/gam Cyg/LIGHT/Luminance"],
  "files": ["/image1.jpeg", "/rapport.txt"],
  "selectedfolder": "/home/gilles/ostmedia"
}
```

| Campo | Contenuto |
|---|---|
| `folders` | **Tutte** le sottocartelle del webroot, ricorsivamente, percorsi relativi al webroot che iniziano con `/`. La radice è la stringa vuota `""`. Non ordinato. |
| `files` | I file **della sola cartella selezionata** (non ricorsivo), percorsi relativi al webroot che iniziano con `/`. Tutti i file, senza filtro di estensione. |
| `selectedfolder` | La cartella selezionata, come **percorso assoluto del file system del server** (e non relativo). |

Non ci sono né paginazione né limite di dimensione: su un webroot molto pieno l'elenco può essere lungo.

### Scegliere la cartella: `FS`

[`FS`]({{% relref "client-messages.it.md" %}}#fs) indica la cartella da sorvegliare e di cui elencare i file. Il server sorveglia il **contenuto** di una sola cartella alla volta; l'albero delle cartelle (`folders`) è invece tracciato in modo indipendente, vedi sotto.

{{% notice style="warning" title="La cartella selezionata è globale per il server" %}}
Non esiste una cartella per client: un `FS` cambia l'elenco di file visto da **tutti** i client connessi. Un client non deve usarlo per una semplice navigazione «locale» se altri client possono essere connessi.

Il percorso **viene validato**: la destinazione deve esistere e trovarsi all'interno del webroot (nessuna via di fuga con `../`). Una richiesta non valida viene rifiutata lato server (registrata, senza cambiamento di stato) — non restituisce silenziosamente un elenco vuoto.
{{% /notice %}}

Un `FS` riuscito sostituisce l'elenco di file in blocco: il client riceve un solo messaggio [`uc`]({{% relref "server-messages.it.md" %}}#uc) `files` con l'elenco completo della nuova cartella, non un flusso di `af`/`df` — selezionare una cartella non è una mutazione del file system, non è stato realmente aggiunto o rimosso nulla. **Non** c'è alcun messaggio che annuncia il nuovo `selectedfolder` in sé, che esiste solo nel dump.

### Albero delle cartelle vs. file della cartella selezionata

`folders` (l'intero albero ricorsivo) e `files` (il contenuto della cartella selezionata) non hanno lo stesso ambito:

| | Ambito | Aggiornamenti live |
|---|---|---|
| `folders` / `ad` / `dd` | **Tutto il webroot**, ricorsivamente — indipendente da cosa è selezionato | Sempre, indipendentemente dalla selezione `FS` corrente |
| `files` / `af` / `df` | **Solo la cartella selezionata** | Solo per i cambiamenti alla cartella selezionata dall'ultimo `FS` |

Una cartella creata o eliminata ovunque nel webroot viene segnalata live tramite `ad`/`dd` anche se nessun client l'ha attualmente selezionata. Un file creato o eliminato viene segnalato tramite `af`/`df` solo se riguarda la cartella selezionata per ultima dal `FS` di un client — `files`/`af`/`df` non dicono nulla sul contenuto delle altre cartelle, un client deve farci un `FS` per scoprirlo.

### Aggiornamenti: `af` / `df` / `ad` / `dd`

Quando l'albero delle cartelle o il contenuto della cartella selezionata cambia realmente, il server invia un messaggio per ogni percorso interessato — il valore è il percorso nudo stesso, non racchiuso in un oggetto o array:

```json
{ "af": "/Sequencer/gam Cyg/LIGHT/Luminance/img_001.FITS" }
{ "df": "/rapport.txt" }
{ "ad": "/Sequencer/nuovo target" }
```

| Chiave | Significato |
|---|---|
| `af` | File apparso nella cartella selezionata |
| `df` | File scomparso dalla cartella selezionata |
| `ad` | Sottocartella apparsa ovunque nel webroot |
| `dd` | Sottocartella scomparsa ovunque nel webroot |

Ogni messaggio porta esattamente un percorso (N file = N messaggi) — vedi [`af`/`df`/`ad`/`dd`]({{% relref "server-messages.it.md" %}}#af) per il riferimento completo. Una rinomina viene segnalata come un'eliminazione seguita da una creazione: il server confronta un elenco prima/dopo, non rileva le rinomine in quanto tali.

Dopo i messaggi per percorso, il server invia [`uc`]({{% relref "server-messages.it.md" %}}#uc) `files` e/o `folders` con l'elenco completo aggiornato — ma solo per quello dei due che è realmente cambiato in questo passaggio, mai incondizionatamente. Un client può quindi applicare gli eventi per percorso in modo incrementale, oppure semplicemente sostituire il/i proprio/i elenco/i con il/i messaggio/i `uc` corrispondente/i.

### Costruire l'URL di un file {#building-a-file-url}

I percorsi di `files` sono relativi al webroot e iniziano con `/`. L'URL di un file è l'URL di base dei media del server (`http(s)://hostname/ostmedia/`, vedi la nota « URL media » del [Modello dati]({{% relref "structure.it.md" %}})) seguita dal percorso. Attenzione alla `/` iniziale: concatenarla a una base che termina già con `/` dà una doppia `//`.

### Ciò che l'evento non fa

Il server rileva l'**aggiunta, l'eliminazione e la ridenominazione** di file, non la modifica del contenuto di un file esistente: un'immagine riscritta con lo stesso nome non produce alcun evento. È il caso delle immagini di anteprima dei moduli, il cui URL resta identico a ogni ripresa: un client deve aggiungere un parametro di cache-busting (`?t=` + marca temporale) quando ricarica un'immagine dopo un aggiornamento della sua proprietà.

## Esportazione di file {#file-export}

Una selezione globale per il server di percorsi del webroot (file e/o cartelle, stessa convenzione di `folders`/`files` sopra) che possono essere compressi in un archivio e scaricati - indipendente dalla navigazione di cartelle/file sopra, e da qualsiasi modulo.

| Comando | Effetto |
|---|---|
| [`FA`]({{% relref "client-messages.it.md" %}}#fa) | Aggiungere/rimuovere un percorso dalla selezione |
| [`FC`]({{% relref "client-messages.it.md" %}}#fc) | Svuotare la selezione |
| [`FZ`]({{% relref "client-messages.it.md" %}}#fz) | Catturare un'istantanea della selezione e avviare un nuovo job di compressione |

`controllerdata.selecteditems` (un semplice elenco di percorsi) traccia la selezione corrente, aggiornato a ogni `FA`/`FC`. Resta inalterato da `FZ`, quindi un secondo job indipendente può essere avviato subito dopo, a partire dalla stessa selezione o da una selezione modificata.

`controllerdata.zipjobs` è l'elenco dei job di esportazione, in corso e terminati:

```json
"zipjobs": [
  { "id": "3", "state": "running", "link": "", "createdat": 1731600000000 },
  { "id": "2", "state": "done", "link": "/exports/export-2.zip", "createdat": 1731599000000 }
]
```

| Campo | Contenuto |
|---|---|
| `id` | Identificatore del job, univoco per la durata di vita del server |
| `state` | `running`, `done` oppure `error` |
| `link` | Percorso relativo al webroot dell'archivio terminato, vedi [Costruire l'URL di un file](#building-a-file-url) - vuoto finché non è `done` |
| `createdat` | Millisecondi epoch, quando il job è stato avviato |

{{% notice style="tip" title="Nessun messaggio dedicato al completamento del job" %}}
Come `YA`/`YZ` per il server INDI integrato, non esiste alcuna conferma del completamento di un job oltre all'aggiornamento `uc` di `zipjobs` che ne porta il nuovo `state` - un client che osserva un job deve riverificare `zipjobs` nel suo insieme a ogni cambiamento, non solo ciò che ha innescato l'aggiornamento.
{{% /notice %}}

{{% notice style="note" title="I job terminati non vengono ancora puliti" %}}
La voce di un job e il suo archivio restano entrambi indefinitamente una volta `done` - non c'è ancora scadenza o rimozione manuale. Esportazioni grandi o ripetute si accumulano in `/exports` come qualsiasi altro contenuto del webroot.
{{% /notice %}}
