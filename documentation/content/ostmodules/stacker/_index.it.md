---
title: Stacker
weight: 85
description: Esegue lo stacking live dei frame in arrivo in un'immagine accumulata
---

## Ruolo

Il modulo Stacker esegue lo stacking live di un flusso di frame - provenienti dall'uscita BLOB della camera o da una cartella osservata - in un'unica immagine accumulata, aggiornata a ogni nuovo frame in arrivo. Funziona come una piccola pipeline (pre-elaborazione → allineamento+stacking → post-elaborazione → salvataggio), con ciascuna fase sul proprio thread, cosicché un passaggio lento non blocca mai i frame già in coda dietro di esso.

## Dispositivi richiesti

| Dispositivo | Ruolo |
|---|---|
| Camera | Fonte dei frame in arrivo, quando **Camera BLOB** è la sorgente di input |

## Sorgente di input

**Sorgente di input** è **Camera BLOB** (frame acquisiti direttamente dal dispositivo camera) oppure **Cartella osservata** (qualsiasi file FITS depositato nel **Percorso cartella osservata** da un altro strumento o modulo). Entrambe le modalità alimentano la stessa pipeline.

## Pre-elaborazione

Prima dello stacking, a un frame possono opzionalmente essere applicati **Rimuovi pixel caldi** (sostituisce un pixel molto più luminoso della media dei suoi vicini con quella media) e/o **Sottrai master dark** (sottrae un master dark caricato da **Percorso master dark**, limitato a zero piuttosto che lasciato andare negativo).

## Allineamento

**Allinea i frame prima dello stacking** registra ogni frame rispetto al primo frame della sessione prima di accumularlo, usando **Rilevamento stelle (SEP)** oppure **Corrispondenza di feature (OpenCV)** come **Metodo di allineamento**. Un frame che non si allinea, o che non corrisponde alla forma del frame di riferimento della sessione, viene rifiutato e scartato invece di corrompere lo stack.

## Eseguire una sessione

**Play** avvia (o riprende) lo stacking; **Pausa** interrompe l'accettazione di nuovi frame senza azzerare l'accumulatore, cosicché un successivo **Play** continua ad aggiungere allo stesso stack; **Stop** azzera l'accumulatore per una nuova sessione al successivo **Play**; **Stato** riporta idle/running/paused/stopping (uno Stop dello stacking attende comunque che un salvataggio in corso finisca prima di passare realmente a idle). **Stato pipeline** riporta anche la profondità di coda e lo stato busy/idle di ciascuna fase della pipeline, utile per individuare dove un passaggio lento sta accumulando ritardo. **Stack** riporta quanti frame sono stati integrati nel risultato corrente, e **Immagine** è il risultato dello stacking live stesso.
