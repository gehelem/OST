---
title: Dof Assistant
weight: 45
description: Genera ed esegue librerie di frame di calibrazione dark/offset e flat
---

## Ruolo

Il modulo Dof Assistant costruisce ed esegue sequenze di frame di calibrazione per una camera: librerie dark/offset (bias) su una griglia di temperature e impostazioni di esposizione/guadagno/offset, e librerie flat con un ciclo automatico di calibrazione dell'esposizione che converge verso una banda di ADU media target. Sostituisce il vecchio modulo «darkassist», ora rimosso.

## Dispositivi richiesti

| Dispositivo | Ruolo |
|---|---|
| Camera | Acquisisce ogni frame di calibrazione |
| Ruota portafiltri | Seleziona il filtro per ogni riga della sequenza di flat |

## Libreria dark/offset

Le griglie **Temperature**, **Esposizioni**, **Guadagni** e **Offset** contengono ciascuna un elenco di valori candidati. **Crea**/**Aggiungi** (in **Genera**) costruiscono la griglia **Sequenza** come prodotto cartesiano completo di queste quattro liste, etichettata con il **Tipo di frame** scelto e il **Numero** di scatti per riga - il modo più rapido per coprire un'intera libreria dark/offset su più temperature e combinazioni guadagno/offset in un'unica esecuzione. **Svuota sequenza** la azzera.

**Avvia sequenza** esegue ogni riga di **Sequenza** in ordine, popolando **Sequenza in diretta** con lo stato e l'avanzamento degli scatti di ogni riga; **Annulla sequenza** la arresta.

## Libreria flat

**Parametri flat** contiene le impostazioni comuni a tutta la sessione di flat: temperatura, guadagno, offset, numero di scatti ed esposizione di partenza. **Filtri** elenca gli slot della ruota portafiltri come interruttori on/off - vengono acquisiti i flat solo per quelli attivati. **Avvia flat** costruisce, a partire da queste impostazioni, una riga di **Sequenza in diretta** (flat) per ogni filtro selezionato ed esegue le righe in sequenza: per ogni riga, il ciclo di calibrazione scatta una foto di prova all'esposizione corrente, misura l'ADU medio e adatta l'esposizione per convergere verso la banda target definita in **Calibrazione flat** (**ADU target basso/alto**, in percentuale dell'ADU massimo per la **Profondità di bit** configurata), rinunciando dopo **Scatti di calibrazione max** e usando l'ultima esposizione provata se la banda non viene mai raggiunta. **Attiva raffreddamento camera** richiede la temperatura target della riga e attende che sia raggiunta prima di scattare, sia per la sequenza dark/offset che per quella flat. **Annulla flat** arresta l'esecuzione; **Sequenza in diretta** riporta l'esposizione su cui il ciclo è convergente e l'ultimo ADU medio misurato per ogni riga.

## Avanzamento

Il gruppo **Avanzamento** segue l'esecuzione nel suo complesso (**coda**) e la riga corrente (**riga**) mentre una delle due sequenze è in corso.
