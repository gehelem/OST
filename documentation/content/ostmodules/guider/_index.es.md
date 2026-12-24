---
title: Guider
weight: 20
description: Guiado automático por corrección de deriva
---

## Función

El módulo Guider realiza el guiado automático del telescopio. Detecta y sigue un campo de estrellas de referencia, mide la deriva en tiempo real y envía impulsos de corrección a la montura para mantener el apuntado.

![Captura de pantalla del módulo Guider](/images/modules/guider.png)

## Equipos requeridos

| Equipo | Función |
|---|---|
| Cámara de guiado | Adquisición de las imágenes del campo de guiado |
| Interfaz de guiado | Recibe los impulsos temporizados (`TELESCOPE_TIMED_GUIDE_*`) — la propia montura, o una caja que retransmite impulsos ST4 |

## Fases de funcionamiento

El guiado se desarrolla en tres fases sucesivas.

### Fase 1 — Inicialización

El módulo adquiere una imagen de referencia y conserva la lista de estrellas detectadas como referencia para toda la sesión de guiado. Cuando el guiado se inicia con una calibración guardada válida, solo esta fase precede al guiado: se toma una nueva referencia en el apuntado actual, lo que permite reutilizar la calibración tras un desplazamiento de la montura.

### Fase 2 — Calibración

El módulo mide la respuesta de la montura a los impulsos de corrección.

1. Se envía una serie fija de impulsos al Oeste, luego al Este, luego al Norte, luego al Sur (`Paso de calibración` impulsos por dirección).
2. Se mide el desplazamiento imagen por impulso de cada pasada respecto a la imagen anterior.
3. **La tasa de impulso se obtiene de las combinaciones antisimétricas `(Oeste − Este) / 2` y `(Norte − Sur) / 2`.** Una pasada unidireccional está contaminada por la deriva de fondo constante (error de seguimiento sideral, error periódico, deriva de la puesta en estación); la diferencia de las dos pasadas opuestas anula esta deriva y proporciona una tasa RA limpia y una tasa DEC limpia. Las tasas brutas por dirección se siguen mostrando, a título de diagnóstico.
4. La orientación del sensor se deduce de los dos ejes (una estimación por el eje RA y otra por el eje DEC, promediadas), resolviéndose la ambigüedad de 180° respecto al eje RA.
5. La tasa RA se reduce al ecuador (`tasa × cos(DEC de calibración)`) para poder transponerla a cualquier declinación en el momento del guiado.

Antes de la serie Norte y antes de la serie Sur, un impulso opcional de *recuperación de juego DEC* toma primero el juego mecánico del eje DEC, para que los impulsos de medición temporizados no se pierdan en parte al reengranar. Su propio desplazamiento se excluye del cálculo de la tasa.

El resultado de la calibración se guarda y se reutiliza de una sesión a otra, siempre que el lado del pie y la orientación de la cámara no hayan cambiado.

{{% notice style="note" title="Calidad de la calibración" %}}
Tras las cuatro pasadas, el módulo calcula un *ratio de deriva* — la magnitud de la deriva de fondo constante en relación con el desplazamiento debido a los impulsos — y un indicador **Calidad de calibración** (verde / naranja / rojo). Si el ratio supera el *Ratio de deriva de fondo máx*, la calibración se rechaza y se relanza, hasta *Número de intentos de calibración* veces, y luego se abandona con un mensaje que invita a comprobar la puesta en estación. Una calibración también se abandona si la estrella se aleja más de *Excursión de estrella máx* de su posición inicial, incluso antes de poder salir del sensor.
{{% /notice %}}

### Fase 3 — Guiado

Bucle de corrección continua:

1. Adquirir una imagen.
2. Seguir el campo de estrellas respecto a la referencia (ver *Seguimiento de estrellas* abajo).
3. Calcular la deriva, proyectada sobre los ejes RA y DEC con la orientación de calibración.
4. **Regulación PI** — la corrección vale `agresividad × deriva + ganancia integral × deriva acumulada`. El término proporcional solo no puede anular una deriva constante (se estabiliza en `deriva / agresividad`); el término integral sigue creciendo hasta que el residuo sea realmente nulo. El acumulador está acotado (*Límite de la integral*) y se congela para un eje cuyo impulso ya está al máximo.
5. La tasa RA se adapta a la declinación actual: `tasa ecuatorial / cos(DEC actual)`.
6. Si la *Compensación de juego DEC* está activa y la dirección DEC se ha invertido desde la última corrección, la estimación de compensación actual se añade por encima.
7. Los impulsos de corrección se envían a la montura, limitados a *Impulso mín* / *Impulso máx*.
8. Se actualizan las estadísticas (RMS RA, DEC, total).
9. Si se envió un impulso de compensación de inversión en el ciclo anterior, la reducción de deriva realmente obtenida se compara con la predicción y la estimación de compensación se ajusta al alza (subcorrección) o a la baja (sobrecorrección), dentro de los límites configurados.

La **primera imagen** de una sesión se mide pero no se corrige — solo fija el cero de trabajo, para que unos pocos píxeles de estabilización tras el desplazamiento no desencadenen un primer impulso grande.

Una pérdida pasajera de correlación de estrellas simplemente **salta** la imagen (ningún impulso); el guiado solo se abandona tras *Imágenes perdidas consecutivas máx* seguidas. Un **watchdog de hardware** abandona la sesión si una exposición, un impulso, un reinicio de trama o una extracción de estrellas nunca termina dentro del plazo *Plazo de hardware*.

{{% notice style="note" title="Compensación de juego DEC" %}}
Los engranajes de la montura tienen un juego mecánico: en cada inversión de dirección del guiado DEC, los primeros impulsos toman en parte este juego en lugar de producir un movimiento real, de ahí un pico de deriva temporal. El juego real varía con la posición de apuntado y la carga, por lo que un valor fijo subcorrige o sobrecorrige. La estimación adaptativa se autoajusta: cada inversión es a la vez una corrección y una medición, por lo que converge hacia el juego realmente presente.
{{% /notice %}}

## Seguimiento de estrellas

Entre dos imágenes, el campo de estrellas sufre una traslación casi pura (la rotación de 180° de una inversión al meridiano se trata por separado mediante los indicadores de inversión). El seguimiento busca directamente la **traslación dominante**:

1. Cada par (estrella de referencia, estrella actual) implica una traslación candidata; la verdadera es aquella en la que más estrellas coinciden (etapa de votación / RANSAC).
2. Sus puntos coherentes se refinan mediante una ventana de dos etapas y un recorte sigma iterativo, y la deriva es una media de los residuos ponderada por el flujo — continua y subpíxel.

Este método es insensible a un cambio en la clasificación de las estrellas por flujo y a la aparición o desaparición de estrellas de una imagen a otra. Los ajustes asociados están en *Emparejamiento de estrellas* dentro de los parámetros.

{{% notice style="note" title="Transposición en declinación de la tasa RA" %}}
Un impulso desplaza la estrella `tasa × impulso × cos(DEC)` sobre el sensor, por lo que los ms/px varían en `1 / cos(DEC)`. La tasa RA se registra por tanto reducida al ecuador en el momento de la calibración y se divide por `cos(DEC actual)` en el guiado, para que una calibración hecha en una declinación siga siendo correcta en otra.
{{% /notice %}}

## Parámetros

Los parámetros son accesibles desde el menú **Parámetros** del módulo y un conjunto se puede guardar como perfil.

### Equipos

| Parámetro | Descripción |
|---|---|
| Exposición | Duración de exposición en segundos |
| Ganancia | Ganancia de la cámara |
| Offset | Offset de la cámara |

### Calibración

| Parámetro | Descripción |
|---|---|
| **Duración de impulso** | Duración en ms de cada impulso de calibración |
| **Paso de calibración** | Número de impulsos por dirección |
| **Recuperación de juego DEC** | Impulso adicional (ms) antes de las series Norte y Sur, para tomar primero el juego mecánico — 0 para desactivar |
| **Ratio de deriva de fondo máx** | Rechazar la calibración si la deriva de fondo constante supera esta fracción del desplazamiento debido a los impulsos — un valor elevado suele indicar una puesta en estación mediocre. 0 para desactivar el control |
| **Número de intentos de calibración** | Cuántas veces relanzar una calibración rechazada antes de abandonar |
| **Excursión de estrella máx** | Abandonar la calibración si la estrella se aleja más de esta fracción de la dimensión más pequeña de la imagen respecto a su inicio. 0 para desactivar |

### Guiado

| Parámetro | Descripción |
|---|---|
| **Impulso máx** | Duración máxima de un impulso de corrección (ms) |
| **Impulso mín** | Duración mínima de un impulso de corrección (ms) |
| **Agresividad RA** | Fracción proporcional de la corrección RA calculada que se aplica |
| **Agresividad DEC** | Fracción proporcional de la corrección DEC calculada que se aplica |
| **Ganancia integral RA** | Ganancia sobre el residuo RA acumulado — anula la desviación permanente frente a una deriva constante. 0 = puramente proporcional |
| **Ganancia integral DEC** | Idem, para el eje DEC |
| **Límite de la integral (px)** | Anti-saturación: amplitud a la que se limita el acumulador integral. 0 para desactivar el límite |
| **RMS calculado sobre x** | Número de imágenes sobre el cual se calcula el RMS |
| **Inversión según lado del pie** | Invertir automáticamente las correcciones RA/DEC cuando el lado del pie difiere del de la calibración |
| **Amplitud de dither (px)** | Desplazamiento aleatorio máximo aplicado durante un dither |
| **Imágenes perdidas consecutivas máx** | Saltar una imagen de guiado en caso de pérdida de correlación; abandonar solo tras este número seguidas |
| **Plazo de hardware (s)** | Abandonar si la cámara o la montura dejan de responder durante este tiempo. 0 para desactivar el watchdog |

### Algoritmo de guiado DEC

La corrección DEC puede usar una integral PI (el mismo esquema que RA) o Histéresis — un filtro paso bajo sobre el error bruto en lugar de un acumulador. Una integral PI sigue sumando el mismo residuo en cada imagen mientras el juego mecánico DEC absorbe los impulsos en una inversión de dirección (la estrella aún no se ha movido), y luego dispara esa corrección acumulada de golpe en cuanto los engranajes se reengranan, sobrecorrigiendo; la Histéresis no tiene acumulador que se cargue así, a costa de una respuesta más lenta ante un cambio de deriva real y duradero.

| Parámetro | Descripción |
|---|---|
| **PI (integral)** | Usar la ganancia integral DEC de arriba, igual que RA |
| **Histéresis** | Usar en su lugar un filtro paso bajo |
| **Factor de histéresis** | Peso conservado del error filtrado de la imagen anterior (valor por defecto de PHD2: 0.1). Más alto es más suave pero más lento para reaccionar a un cambio de deriva real; 0 desactiva el suavizado |

### Emparejamiento de estrellas

| Parámetro | Descripción |
|---|---|
| **Ventana de emparejamiento (px)** | Radio de búsqueda al emparejar una estrella de referencia en la imagen actual |
| **Estrellas emparejadas mín** | Número mínimo de estrellas de referencia a encontrar para que la deriva se considere fiable |
| **Estrellas usadas máx** | Límite del número de estrellas más brillantes retenidas en cada imagen |

### Compensación de juego DEC

| Parámetro | Descripción |
|---|---|
| **Activar** | Añadir un impulso adicional adaptativo en cada inversión de dirección del guiado DEC |
| **Compensación actual (ms)** | Estimación adaptativa, ajustada tras cada inversión — fijar un valor inicial o dejarlo en 0 para que se aprenda |
| **Compensación mínima / máxima (ms)** | Límites de la estimación adaptativa |
| **Paso de ajuste (ms)** | Cuánto se retoca la estimación tras cada inversión, según la sub/sobrecorrección medida |

### Compartición de montura

Ajustes utilizados únicamente cuando varios Secuenciadores comparten este módulo (ver *Compartición de montura entre varios secuenciadores* más abajo) — sin relación con el caso de un único Secuenciador.

| Parámetro | Descripción |
|---|---|
| **Espera estricta** | Un secuenciador vinculado se congela en cuanto hay un dither/una recalibración/una suspensión pendiente, incluso la que él mismo ha solicitado — no se inicia ninguna toma más hasta que la acción se realice |
| **Espera permisiva** | (por defecto) Un secuenciador vinculado sigue exponiendo mientras una acción está pendiente, dentro de los límites de abajo, en lugar de congelarse de inmediato |
| **Tomas adicionales máx (permisiva)** | En modo permisivo, congelar de todos modos tras este número de tomas adicionales, independientemente del propio plazo del secuenciador. 0 para desactivar este límite |
| **Espera adicional máx (permisiva, minutos)** | En modo permisivo, congelar de todos modos tras esta duración, independientemente del propio plazo del secuenciador. 0 para desactivar este límite |
| **Plazo de gracia tras vencimiento (minutos)** | Si un secuenciador vinculado todavía no ha confirmado haberse congelado este tiempo después de su plazo previsto (exceso de exposición, hardware bloqueado), forzar la acción de todos modos en lugar de esperar indefinidamente |

### Inversiones manuales

| Parámetro | Descripción |
|---|---|
| **Invertir RA** | Invertir manualmente la dirección de corrección RA |
| **Invertir DEC** | Invertir manualmente la dirección de corrección DEC |

### Desactivación de correcciones

| Parámetro | Descripción |
|---|---|
| **Desactivar RA+ / RA− / DEC+ / DEC−** | Desactivar los impulsos de corrección en esta dirección |

### Ayudas de prueba

| Parámetro | Descripción |
|---|---|
| **SIM: falsa inversión al meridiano** | Añade 180° al ángulo de calibración al iniciar el guiado (el efecto que tiene una inversión real sobre la correspondencia deriva → RA/DEC), para probar la gestión de las inversiones de corrección con el simulador CCD, que nunca hace girar su propio campo. Dejar desactivado en uso real |

### Registro de sesión

| Parámetro | Descripción |
|---|---|
| **Activar** | Escribir un registro de sesión más completo, nativo de OST (JSON Lines), además del GuideLog estándar en formato PHD2: el conjunto completo de parámetros al inicio de la sesión, cada cambio de parámetro en mitad de la sesión, datos detallados de calibración por impulso, y estado interno adicional en cada imagen de guiado. Desactivado por defecto para no sobrecargar el webroot de los usuarios que no lo necesitan |

Este registro es lo que *Análisis de sesión* más abajo lee para sus consejos sobre juego mecánico/saturación integral/calibración — el registro en formato PHD2 por sí solo no lleva suficiente detalle para eso.

## Valores de calibración

| Valor | Descripción |
|---|---|
| **Calidad de calibración** | Indicador: verde (limpia) / naranja (utilizable, deriva de fondo notable) / rojo (rechazada) |
| **Tasa RA (ms/px)** | Tasa RA ecuatorial utilizada para el guiado (Oeste/Este combinados, deriva eliminada) |
| **Tasa DEC (ms/px)** | Tasa DEC utilizada para el guiado (Norte/Sur combinados) |
| **bruto N / S / E / W (ms/px)** | Tasas brutas por dirección, solo diagnóstico (aún llevan la deriva de fondo) |
| **Orientación CCD** | Ángulo de calibración (grados) |
| **DEC montura en la calibración** | Declinación de la montura en el momento de la calibración |
| **Invertir RA / DEC** | Inversiones de corrección registradas durante la calibración |

## Valores en directo

| Valor | Descripción |
|---|---|
| **Impulso N / S / E / W** | Duración del último impulso en cada dirección (ms) |
| **RMS RA / DEC / total** | Error cuadrático medio de la deriva (píxeles) |

## Gráficos

### Deriva (nube de puntos)

Nube XY de la deriva de cada corrección respecto a la posición de referencia, con círculos de tolerancia.

### Guiado (serie temporal)

Gráfico de estilo PHD2 que muestra, por corrección:

| Curva | Descripción |
|---|---|
| Deriva RA / deriva DEC | Deriva medida en cada eje (píxeles) |
| Impulso RA / impulso DEC | Duración del impulso de corrección (ms) |
| SNR | Relación señal/ruido de la detección de estrellas |
| RMS | RMS total actual (píxeles) |

## Acciones

| Acción | Descripción |
|---|---|
| **Calibrar** | Inicialización y luego solo calibración |
| **Guiar** | Iniciar el guiado — utiliza la calibración guardada, o calibra primero si no hay ninguna |
| **Abandonar** | Detener inmediatamente la secuencia en curso |
| **Reiniciar la calibración** | Borrar los datos de calibración guardados |
| **Dither** | Desplazar aleatoriamente la posición de guiado hasta *Amplitud de dither* |

## Compartición de montura entre varios secuenciadores

Cuando varios módulos Secuenciador pilotan cada uno un tubo óptico sobre la misma montura, pueden compartir un único módulo Guider — cada uno simplemente indica este Guider como *Instancia del módulo de guiado* en sus propios *Módulos esclavos*. Cada Secuenciador se registra automáticamente ante el Guider al iniciar su secuencia, y se da de baja al finalizar, al interrumpirse, o en caso de error — no es necesario configurar ninguna asociación adicional en el lado del Guider.

Las tres acciones que perturban el apuntado — **Dither**, **Reiniciar la calibración**, y una suspensión del guiado (fin de secuencia, error, o durante un enfoque) — pasan entonces por un arbitraje antes de ejecutarse realmente, para no arruinar la toma en curso de otro secuenciador vinculado:

1. El Guider pide a cada secuenciador vinculado que congele sus próximas adquisiciones — sin interrumpir nunca una toma ya en curso, solo impidiendo el inicio de la siguiente.
2. Según *Espera estricta*/*Espera permisiva* (ver *Compartición de montura* en Parámetros), un secuenciador se congela de inmediato, o solo una vez alcanzado su límite de tomas o de tiempo adicional.
3. El secuenciador que originó la solicitud queda exento de esta espera: por construcción ya se encuentra en un estado compatible con la acción (entre dos tomas para un dither/una recalibración, o aún sin reanudar la toma para una suspensión ligada al enfoque).
4. La acción solo se ejecuta realmente una vez que todos los secuenciadores vinculados se han congelado — o, en su defecto, tras el *Plazo de gracia* configurado, para no quedar nunca bloqueado indefinidamente por un secuenciador desconectado o colgado.

Sin ningún secuenciador vinculado, las tres acciones se ejecutan inmediatamente, igual que con un único secuenciador.

## Análisis de sesión

Un espectro y resumen del error periódico, calculado a petición a partir del GuideLog estándar en formato PHD2 — el mismo análisis que ofrece el propio PHD2 — independiente del registro de sesión de arriba.

| Parámetro | Descripción |
|---|---|
| **Periodo máx (fracción de la ventana)** | Los periodos más largos que esta fracción de la duración total de la sesión se descartan del espectro/periodos principales — caben muy pocos ciclos en la ventana para fiarse de la estimación |

| Acción | Descripción |
|---|---|
| **Analizar** | Ejecuta el análisis sobre el registro de la sesión de guiado más reciente |

Resultados: número de imágenes, duración, RMS (RA/DEC/total, píxeles y arcsec), error máximo (RA/DEC), elongación, deriva (RA/DEC, px/min), una estimación del error de puesta en estación (arcmin, cuando la deriva es suficientemente limpia para derivarla), y una tabla con los principales periodos de error periódico encontrados (periodo en segundos, amplitud en arcsec) — un error periódico en RA suele señalar un engrane del tornillo sin fin.

Si el registro de sesión (arriba) estaba activado para esa ejecución, se registran además consejos sobre problemas comunes de guiado (juego mecánico, saturación integral, problemas de calibración) como una serie de avisos, derivados de ese registro más completo en lugar del formato PHD2.
