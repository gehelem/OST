---
title: Dof Assistant
weight: 45
description: Genera y ejecuta bibliotecas de fotogramas de calibración dark/offset y flat
---

## Función

El módulo Dof Assistant construye y ejecuta secuencias de fotogramas de calibración para una cámara: bibliotecas de dark/offset (bias) a través de una cuadrícula de temperaturas y ajustes de exposición/ganancia/offset, y bibliotecas de flat con un bucle automático de calibración de exposición que apunta a una banda de ADU medio determinada. Sustituye al antiguo módulo «darkassist», ya eliminado.

## Dispositivos requeridos

| Dispositivo | Función |
|---|---|
| Cámara | Captura cada fotograma de calibración |
| Rueda de filtros | Selecciona el filtro para cada línea de la secuencia de flats |

## Biblioteca de dark/offset

Las cuadrículas **Temperaturas**, **Exposiciones**, **Ganancias** y **Offsets** contienen cada una una lista de valores candidatos. **Crear**/**Añadir** (en **Generar**) construyen la cuadrícula **Secuencia** como el producto cruzado completo de esas cuatro listas, etiquetada con el **Tipo de fotograma** elegido y el **Recuento** de tomas por fila - la forma más rápida de cubrir toda una biblioteca de dark/offset a través de varias temperaturas y combinaciones de ganancia/offset en una sola ejecución. **Vaciar secuencia** la vacía.

**Iniciar secuencia** ejecuta cada fila de **Secuencia** en orden, rellenando **Secuencia en curso** con el estado y el progreso de tomas de cada fila; **Abortar secuencia** la detiene.

## Biblioteca de flat

**Parámetros de flat** contiene los ajustes compartidos por toda la ejecución de flats: temperatura, ganancia, offset, número de tomas y una exposición inicial. **Filtros** lista las propias posiciones de la rueda de filtros como interruptores on/off - las que estén activadas recibirán un flat. **Iniciar flats** construye una fila de **Secuencia en curso** (flats) por cada filtro seleccionado a partir de esos ajustes y las ejecuta por turno: para cada fila, el bucle de calibración toma una foto de prueba con la exposición actual, mide su ADU medio y ajusta la exposición para converger hacia la banda objetivo definida en **Calibración de flat** (**ADU objetivo bajo/alto**, como porcentaje del ADU máximo para la **Profundidad de bits** configurada), rindiéndose tras **Máx. tomas de calibración** y usando la última exposición probada si nunca se alcanza la banda. **Activar refrigeración de cámara** solicita la temperatura objetivo de la línea y espera a alcanzarla antes de disparar, tanto para la secuencia de dark/offset como para la de flat. **Abortar flats** detiene la ejecución; **Secuencia en curso** informa de la exposición en la que convergió el bucle y del último ADU medio medido para cada línea.

## Progreso

El grupo **Progreso** sigue la ejecución en su conjunto (**cola**) y la fila actual (**línea**) mientras cualquiera de las dos secuencias está en curso.
