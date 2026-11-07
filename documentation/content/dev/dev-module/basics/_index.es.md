---
title: Las bases
weight: 10
description: "El framework de módulos OST sin ningún hardware: esqueleto, propiedades, actualización, grillas, gráficos, listas de valores, perfiles, relación maestro/esclavo"
---

Este capítulo cubre todo lo que un módulo OST puede hacer **sin controlar ningún device INDI** — lo que ya constituye la esencia del framework: el modelo de datos (propiedades y elementos), cómo reaccionar a una escritura, cómo construir o modificar ese modelo dinámicamente, los tipos de elementos disponibles, las grillas y los gráficos, las listas de valores, la persistencia en perfiles, y la forma en que dos módulos colaboran (maestro/esclavo).

Cada página se apoya en un módulo de ejemplo real, mínimo, del repositorio [`ost/ostmodules`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples) — para leer, cargar y modificar libremente.

{{% children description="true" %}}
