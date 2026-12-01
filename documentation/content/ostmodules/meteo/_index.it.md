---
title: Meteo
weight: 65
description: Osserva e grafica qualsiasi proprietà di dispositivo INDI nel tempo
---

## Ruolo

Il modulo Meteo osserva un insieme scelto di valori di dispositivo/proprietà/elemento INDI - tipicamente le letture di temperatura, umidità, copertura nuvolosa o vento di una stazione meteo, ma funziona con qualsiasi widget numerico presente sul bus - e li registra nel tempo in un grafico storico condiviso. Non ha un dispositivo proprio fisso: le proprietà di qualsiasi dispositivo già connesso sono utilizzabili.

## Dispositivi richiesti

Nessuno direttamente - Meteo legge da qualsiasi dispositivo già connesso tramite altri moduli (una stazione meteo, il caso più comune).

## Parametri

| Parametro | Descrizione |
|---|---|
| **Intervallo di aggiornamento (s)** | Ogni quanto i valori osservati vengono campionati e aggiunti allo storico |
| **Conserva x valori** | Quanti punti storici conservare per ogni valore osservato |

## Osservare un valore

**Widget INDI da cercare** permette di ricercare un dispositivo/proprietà/elemento digitando parte del suo id o etichetta; selezionare una corrispondenza lo aggiunge a **Widget INDI da osservare**. Ogni voce osservata può opzionalmente essere tracciata sul **Grafico comune** (un grafico condiviso che sovrappone ogni voce che lo richiede) con un proprio colore RGB. **Reset** (in **Azioni**) azzera lo storico registrato.
