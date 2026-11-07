---
title: Desarrollo de módulos
weight: 20
description: "Cómo escribir un módulo OST: desde las bases del framework hasta los módulos que controlan hardware INDI"
---

Esta sección documenta cómo escribir un módulo OST — el componente que expone una funcionalidad (control de hardware, procesamiento, lógica de negocio) al resto del servidor y a los clientes conectados.

El contenido está organizado en tres capítulos, a seguir en orden para quien descubre el tema:

1. **[Las bases]({{% relref "basics/_index.es.md" %}})** — todo lo que no requiere ningún hardware: el esqueleto de un módulo, el modelo de datos (propiedades/elementos), los mecanismos del framework (actualización automática, grillas, gráficos, listas de valores, perfiles) y la relación maestro/esclavo entre módulos.
2. **[Módulos INDI]({{% relref "indi-modules/_index.es.md" %}})** — lo que se añade cuando un módulo controla realmente un device INDI (cámara, montura, filtro...).
3. **[Varios]({{% relref "misc/_index.es.md" %}})** — lo que no entra en ninguna de las dos categorías anteriores.

Cada concepto se ilustra con un módulo de ejemplo real y mínimo, del repositorio [`ost/ostmodules`](https://gitlab.ostserver.fr/ost/ostmodules), construido para esta documentación y pensado para ser leído, copiado y modificado.

{{% children description="true" %}}
