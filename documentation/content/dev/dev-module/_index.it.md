---
title: Sviluppo di moduli
weight: 20
description: "Come scrivere un modulo OST: dalle basi del framework ai moduli che pilotano hardware INDI"
---

Questa sezione documenta come scrivere un modulo OST — il blocco che espone una funzionalità (pilotaggio di hardware, elaborazione, logica di business) al resto del server e ai client connessi.

Il contenuto è organizzato in tre capitoli, da seguire in ordine per chi scopre l'argomento:

1. **[Le basi]({{% relref "basics/_index.it.md" %}})** — tutto ciò che non richiede alcun hardware: lo scheletro di un modulo, il modello dei dati (proprietà/elementi), i meccanismi del framework (aggiornamento automatico, griglie, grafici, liste di valori, profili) e la relazione master/slave tra moduli.
2. **[Moduli INDI]({{% relref "indi-modules/_index.it.md" %}})** — ciò che si aggiunge quando un modulo pilota realmente un device INDI (camera, montatura, filtro...).
3. **[Varie]({{% relref "misc/_index.it.md" %}})** — ciò che non rientra in nessuna delle due categorie precedenti.

Ogni concetto è illustrato da un modulo di esempio reale e minimale, dal repository [`ost/ostmodules`](https://gitlab.ostserver.fr/ost/ostmodules), costruito per questa documentazione e pensato per essere letto, copiato e modificato.

{{% children description="true" %}}
