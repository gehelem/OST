---
title: Meteo
weight: 65
description: Supervisa y grafica cualquier propiedad de dispositivo INDI a lo largo del tiempo
---

## Función

El módulo Meteo supervisa un conjunto elegido de valores de dispositivo/propiedad/elemento INDI - típicamente las lecturas de temperatura, humedad, cobertura de nubes o viento de una estación meteorológica, pero cualquier widget numérico del bus funciona - y los registra a lo largo del tiempo en un gráfico de historial compartido. No tiene un dispositivo propio fijo: cualquier dispositivo ya conectado a través de otros módulos puede aportar sus propiedades.

## Dispositivos requeridos

Ninguno directamente - Meteo lee de cualquier dispositivo ya conectado a través de otros módulos (una estación meteorológica, lo más habitual).

## Parámetros

| Parámetro | Descripción |
|---|---|
| **Intervalo de actualización (s)** | Con qué frecuencia se muestrean los valores supervisados y se añaden al historial |
| **Mantener x valores** | Cuántos puntos de historial se conservan por valor supervisado |

## Supervisión de un valor

**Widgets INDI a buscar** permite localizar un dispositivo/propiedad/elemento escribiendo parte de su id o etiqueta; al elegir una coincidencia se añade a **Widgets INDI a supervisar**. Cada entrada supervisada puede trazarse opcionalmente en el **Gráfico común** (un gráfico compartido que superpone cada entrada que lo active) con su propio color RGB. **Reiniciar** (en **Acciones**) borra el historial registrado.
