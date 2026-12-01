---
title: Stacker
weight: 85
description: Apila en vivo los fotogramas entrantes en una imagen acumulada en curso
---

## Función

El módulo Stacker apila en vivo un flujo de fotogramas - procedentes de la salida BLOB propia de la cámara o de una carpeta vigilada - en una única imagen acumulada, actualizada a medida que llega cada nuevo fotograma. Funciona como una pequeña canalización (preprocesado → alineación+apilado → posprocesado → guardado), cada etapa en su propio hilo, de modo que un paso lento nunca bloquea los fotogramas ya encolados detrás de él.

## Dispositivos requeridos

| Dispositivo | Función |
|---|---|
| Cámara | Fuente de los fotogramas entrantes, cuando la fuente de entrada es **BLOB de cámara** |

## Fuente de entrada

**Fuente de entrada** es o bien el **BLOB de cámara** (fotogramas capturados directamente por el dispositivo de cámara) o bien una **carpeta vigilada** (cualquier archivo FITS depositado en **Ruta de la carpeta vigilada** por otra herramienta o módulo). Ambos modos alimentan la misma canalización.

## Preprocesado

Antes de apilar, un fotograma puede tener aplicado opcionalmente **Eliminar píxeles calientes** (sustituye un píxel mucho más brillante que la media de sus vecinos por esa media) y/o **Restar dark maestro** (resta un fotograma dark maestro cargado desde **Ruta del dark maestro**, limitado a cero en lugar de permitírsele volverse negativo).

## Alineación

**Alinear fotogramas antes de apilar** registra cada fotograma respecto al primer fotograma de la sesión antes de acumularlo, usando como **Método de alineación** la **Detección de estrellas (SEP)** o la **Coincidencia de características (OpenCV)**. Un fotograma que no logra alinearse, o que no coincide con la forma del fotograma de referencia de la sesión, se rechaza y se descarta en lugar de corromper la pila.

## Ejecución de una sesión

**Reproducir** inicia (o reanuda) el apilado; **Pausar** deja de aceptar nuevos fotogramas sin reiniciar el acumulador, de modo que una **Reproducir** posterior sigue añadiendo a la misma pila; **Detener** reinicia el acumulador para una sesión nueva en la siguiente **Reproducir**; **Estado** informa de idle/running/paused/stopping (al detener el apilado, igualmente se espera a que termine cualquier guardado en curso antes de pasar realmente a idle). **Estatus** también informa de la profundidad de cola y del estado ocupado/inactivo propios de cada etapa de la canalización, útil para ver dónde se está acumulando un paso lento. **Pila** informa de cuántos fotogramas se han integrado en el resultado actual, e **Imagen** es el propio resultado apilado en vivo.
