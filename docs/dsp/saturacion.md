# Saturación multibanda: diseño del DSP

Código: `src/dsp/sat/` (crossovers, curvas, estilos y su compensación) y `src/modules/sat/` (banda y módulo). Tests: `tests/SatDspTests.cpp` y `tests/SatModuleTests.cpp`; la interfaz, en `tests/SatUiTests.cpp`.

La especificación (§6) pide una saturación por bandas con estilos analógicos y controles independientes por banda. Las respuestas de P.P. a las nueve preguntas de la fase 3 (§12, 2026-11-27) fijan cómo suena cada parte. Este documento explica cómo está hecho. Referencia de comportamiento: Saturn 2 (regla 8: ni su código, ni su nombre, ni su interfaz).

```
entrada ─ crossovers (1–6 bandas, suma plana) ─┬─ banda 1 ─┐
                                               ├─ …        ├─ × peso de solo ─ suma ─ salida
                                               └─ banda N ─┘

banda:  x ─┬─ + feedback ─ estilo (drive, dynamics) ─┬─ tono ─ mezcla con x ─ × nivel ─ bypass
           │      └── pasa-banda en Frec. FB ◄────────┘
           └─ detector de nivel (dynamics y puerta del feedback)
```

Todo el módulo funciona a la frecuencia de oversampling: su selector (Off, 2x, 4x u 8x) o la calidad global, la mayor de las dos. No tiene latencia propia: la del plugin no cambia.

## 1. Crossovers (`Crossover.*`)

- **Linkwitz-Riley.** Cada crossover es un par de filtros Butterworth al cuadrado: 12 dB/oct es LR2 (dos primeros órdenes), 24 dB/oct es LR4 y 48 dB/oct es LR8. En el punto de cruce cada lado está a −6 dB, y la suma de los dos lados es un pasa-todo: magnitud plana.
- **6 dB/oct.** La banda baja es un pasa-bajos de primer orden y la alta es *x − baja*, así que las dos suman exactamente la entrada (−3 dB cada una en el cruce).
- **Polaridad en LR2.** Con dos primeros órdenes, baja + alta tiene un notch en el cruce, y baja − alta es un pasa-todo. La banda alta se entrega invertida, así que siempre basta con sumar las bandas. Con los estilos asimétricos (Válvula, Amp), eso invierte en esas bandas la polaridad de los armónicos pares respecto a la fundamental. No se oye, porque la polaridad absoluta de una banda no es audible.
- **Una pendiente por crossover** (revisión de P.P., 2026-12-21, como en Saturn 2). Cada crossover tiene su parámetro de pendiente (`satX1Slope` … `satX5Slope`) y su botón en mitad de su línea en la pantalla. Las identidades de arriba se cumplen crossover a crossover, así que mezclar pendientes sigue sumando plano: cada banda solo necesita el pasa-todo de cada crossover que tiene encima, sea cual sea su pendiente. La inversión de LR2 también encaja: si un crossover entrega invertido todo lo que tiene encima, la suma de arriba sale invertida entera y *baja − alta* sigue siendo su pasa-todo.
- **Compensación de fase.** Las bandas se separan de abajo arriba: la banda *b* es la salida baja del crossover *b*, y el resto sigue subiendo. Cada banda pasa además por el pasa-todo de cada crossover que no ha cruzado: los que están por encima de ella. Así todas las bandas comparten la fase y su suma es el producto de todos los pasa-todo: magnitud plana (Lipshitz y Vanderkooy). Con *N* bandas son (N − 1)(N − 2)/2 pasa-todo.
  - LR4: el pasa-todo es una sección SVF, *x − 2k·BP*, con la misma *k* = √2.
  - LR8: son dos secciones, una por cada sección del Butterworth de 4.º orden.
  - LR2: es un primer orden, *LP − HP*.
- **Filtros.** Secciones de estado variable TPT (Simper, 2013), en doble precisión para que un crossover a 20 Hz siga siendo exacto a 8x. Son la transformada bilineal exacta de las secciones analógicas, así que las identidades analógicas se cumplen también en digital: LP² + HP² = pasa-todo con LR4, y (s⁴ − √2 s² + 1)(s⁴ + √2 s² + 1) = s⁸ + 1 con LR8.
- **Mover un crossover.** La frecuencia se desliza en octavas durante 20 ms y los coeficientes se recalculan cada 16 muestras. La suma sigue plana durante el movimiento.
- **Límites.** Los crossovers van de 20 Hz a 20 kHz (por debajo de 0,45·fs a 44,1 kHz), separados al menos 1/3 de octava. El audio los ordena y separa siempre (`sanitiseCrossovers`), aunque la automatización los mande a cualquier sitio.
- **Cambiar el número de bandas o la pendiente de un crossover en uso** cambia la estructura de filtros. La ruta procesada se reinicia como en un cambio de oversampling (`ModuleBase::needsCoreRestart`): fundido de 10 ms a la señal seca, reinicio, *pre-roll* y fundido de entrada. No hay clic, pero durante unos 25 ms se oye la señal sin saturar.
- **Medido en los tests:**
  - con 1 a 6 bandas, las 4 pendientes y a 44,1, 48, 96 y 384 kHz, la suma de las bandas está a menos de 0,01 dB de 0 dB entre 20 Hz y 20 kHz;
  - lo mismo con pendientes distintas en cada crossover (seis mezclas, de 2 a 6 bandas, a 44,1 y 96 kHz), y cada banda cae con la pendiente de su propio crossover;
  - cada lado está a −3,01 dB (6 dB/oct) o −6,02 dB (LR) en el cruce, con la caída teórica a dos octavas;
  - dos bandas vecinas suman plano entre sus crossovers exteriores;
  - un crossover que barre de 200 Hz a 1,5 kHz y vuelve deja un seno de 600 Hz con el mismo nivel (±0,1 dB) y sin saltos.

## 2. Curvas (`SaturationCurves.h`)

Son piezas reutilizables. Las usan los estilos, y podría usarlas la ampliación pendiente del EQ (§13): saturar la frecuencia realzada.

- **Propiedades de todas las curvas:**
  - *f(0) = 0*;
  - pendiente 1 en el origen, así que la señal pequeña pasa igual;
  - monótonas;
  - acotadas, para que puedan ir dentro del bucle de feedback.
- **El drive escala la curva:** *f_a(u) = f(a·u)/a*. Con *a* → 0 es la identidad, y cuanto mayor es *a*, antes satura, con un techo de 1/*a*. Así, **con drive 0 la curva no hace nada** (respuesta 1), y el carácter crece de forma continua desde ahí, sin saltos al empezar a subir el drive.

| Curva | Forma | Carácter |
|---|---|---|
| tanh | tanh u | la saturación suave clásica |
| arctan | (2/π)·atan(π/2·u) | más suave: llega al techo despacio |
| algebraica | u / √(1 + u²) | aún más suave (transformador) |
| cúbica | u − (4/27)u³ hasta u = 1,5, después ±1 | llega al techo justo en 1,5 |
| rodilla suave | lineal hasta 0,7, parábola hasta el techo en 1,3 | clipper con la esquina redondeada |
| recorte duro | ±1 | la más dura, rica en armónicos altos |
| asimétrica | tanh u / (1 + tanh b · tanh u) | tanh con un sesgo *b*: armónicos pares |

- **La asimétrica** es (tanh(u + b) − tanh b)/tanh′(b), escrita con la fórmula de la suma para que valga exactamente 0 en el origen. Sus techos son 1/(1 + tanh b) y −1/(1 − tanh b).
- **tanh rápida.** Cerca de 0 se usa un aproximante de Padé (la fracción continua de Lambert); fuera, 1 − 2/(e^{2|x|} + 1). El error es menor de 1,1·10⁻⁷, es monótona y es unas tres veces más rápida que `std::tanh`. Un test la compara con `std::tanh` de −30 a 30.

## 3. Estilos (`SaturationStyles.*`, `StyleShaper.*`)

**Cantidad.** La especificación (§6) dice «16 estilos», pero su lista, la pantalla 03b y la respuesta 1 de P.P. tienen 15. Se hacen los 15.

Un estilo es una curva, la *dureza* con que el drive la empuja y un color lineal opcional:

```
x ─ campana previa ─ énfasis ─ curva (a) ─ des-énfasis ─┐
└───────────────────────────────────────────── − ───────┴─ bloqueo de DC ─ + x ─ × compensación ─ color posterior
```

- **Cantidad de curva.** *a* = (10^(drive/20) − 1) · dureza. A 0 dB vale 0, así que no hay curva.
- **Énfasis.** Un estante de primer orden antes de la curva y su inverso exacto después, resuelto de forma implícita sobre el mismo filtro TPT. Sin curva, los dos se anulan exactamente; con curva, esa zona satura más sin cambiar el sonido limpio. Cinta empuja los agudos (más saturación arriba, como la cinta); Transformador, los graves.
- **Bloqueo de DC.** Solo el residuo de la distorsión (la salida menos la entrada) pasa por un bloqueo de DC a 10 Hz. Así las curvas asimétricas no dejan offset, y la señal limpia conserva sus graves más bajos.
- **Color.** Una campana previa, que se queda (los medios del Amp), y una campana y un estante posteriores (*head bump* y pérdida de agudos de la cinta, recorte de agudos del Amp). El color crece con el knob de drive: nada a 0 dB y todo a 24 dB. Con drive 0, ningún estilo cambia el sonido (respuesta 1). Lo sigue el knob, no la modulación de Dynamics, para que los filtros no se rediseñen muestra a muestra.

| Familia | Estilo | Curva | Dureza | Color (a 24 dB de drive) |
|---|---|---|---|---|
| Cinta | Limpia | tanh | 0,35 | agudos +4 dB hacia la curva; −1 dB a 10 kHz |
| | Cálida | tanh | 0,6 | agudos +5 dB; *head bump* +1,5 dB a 90 Hz; −2,5 dB a 9 kHz |
| | Saturada | tanh | 1,2 | agudos +6 dB; +1,5 dB a 90 Hz; −4 dB a 8 kHz |
| Válvula | Limpia | asimétrica, b = 0,15 | 0,3 | — |
| | Cálida | asimétrica, b = 0,3 | 0,6 | −1 dB a 12 kHz |
| | Saturada | asimétrica, b = 0,45 | 1,4 | −1,5 dB a 12 kHz |
| Transformador | Suave | algebraica | 0,4 | graves +6 dB hacia la curva |
| | Grueso | algebraica | 0,9 | graves +9 dB; +1 dB a 70 Hz |
| Suave | Sutil | arctan | 0,4 | — |
| | Suave | tanh | 0,7 | — |
| | Fuerte | cúbica | 1,0 | — |
| Clipper | Suave | rodilla suave | 1,0 | — |
| | Duro | recorte duro | 1,0 | — |
| Amp | Limpio | asimétrica, b = 0,2 | 0,9 | medios +4 dB a 800 Hz (antes); −8 dB a 5 kHz (después) |
| | Crunch | asimétrica, b = 0,35 | 2,2 | medios +6 dB a 900 Hz; −14 dB a 4,5 kHz |

**Distorsión armónica total** de un tono de 1 kHz a −12 dBFS según el drive (test oculto `[.sat-report]`):

| Estilo | 3 dB | 6 dB | 12 dB | 18 dB | 24 dB |
|---|---:|---:|---:|---:|---:|
| Cinta limpia | 0,01 % | 0,06 % | 0,5 % | 2,6 % | 8,9 % |
| Cinta cálida | 0,03 % | 0,17 % | 1,5 % | 6,3 % | 16 % |
| Cinta saturada | 0,12 % | 0,7 % | 4,9 % | 14 % | 22 % |
| Válvula limpia | 0,2 % | 0,6 % | 1,7 % | 4,0 % | 9,5 % |
| Válvula cálida | 0,9 % | 2,2 % | 6,2 % | 12 % | 21 % |
| Válvula saturada | 3,0 % | 7,1 % | 16 % | 24 % | 34 % |
| Transformador suave | 0,02 % | 0,14 % | 1,2 % | 5,2 % | 14 % |
| Transformador grueso | 0,13 % | 0,75 % | 5,5 % | 16 % | 29 % |
| Suave sutil | 0,04 % | 0,2 % | 1,7 % | 6,5 % | 15 % |
| Suave suave | 0,04 % | 0,25 % | 2,1 % | 9,2 % | 22 % |
| Suave fuerte | 0,04 % | 0,23 % | 2,2 % | 16 % | 32 % |
| Clipper suave | 0 | 0 | 0,09 % | 19 % | 34 % |
| Clipper duro | 0 | 0 | 0 | 20 % | 35 % |
| Amp limpio | 1,0 % | 2,4 % | 7,3 % | 17 % | 26 % |
| Amp crunch | 4,0 % | 9,2 % | 19 % | 25 % | 24 % |

Los clippers no tocan la señal hasta que el drive baja su techo por debajo de los picos. Los valores se afinan de oído con P.P.

**Comprobado en los tests:**
- con drive 0, los 15 estilos dejan el ruido idéntico (diferencia < 10⁻⁶);
- Válvula y Amp dan más 2.º que 3.er armónico y no dejan DC; Cinta, Suave y Clipper dan sobre todo impares (el 2.º, 30 dB por debajo del 3.º);
- más drive da más distorsión en todos los estilos, y las variantes «saturadas» distorsionan más que las «limpias»;
- Transformador grueso distorsiona más del doble a 62 Hz que a 1 kHz, y Cinta cálida, más a 5 kHz que a 500 Hz;
- el Clipper duro tiene al menos 6 dB más de armónicos altos (9.º y 15.º) que el suave;
- en Cinta y Amp, la caída de agudos y los medios del Amp crecen con el drive.

## 4. Compensación de nivel

**Respuesta 2:** el volumen se compensa solo. Para cada estilo y cada drive (de 0 a 36 dB, en pasos de 0,25 dB) se calcula la ganancia que deja un seno de −18 dBFS RMS con el mismo RMS tras la curva. −18 dBFS es el nivel de referencia analógico habitual (0 VU).

- **Cuándo se calcula:** la tabla se construye una vez, en `prepareToPlay`. En el audio solo se interpola.
- **El color no entra en la tabla:** el Amp sube los medios a propósito; lo que falte se ajusta con Nivel.
- **A 0 dB de drive** la ganancia es exactamente 1.
- **Qué se oye:** una señal más fuerte que la referencia se aplana y sale algo más baja; una más débil, que apenas satura, sale más alta. Es el comportamiento habitual de una saturación compensada.
- **Medido:** con los 15 estilos y drives de 6, 12 y 24 dB, un seno de 1 kHz a −18 dBFS RMS sale a menos de ±1,5 dB de su nivel, por el color de algunos estilos. Sin color, el error es menor de 0,05 dB.

## 5. Dynamics

**Respuesta 4:** un detector de picos sigue el nivel de la banda.
- **Detector:** 1 ms de ataque y 60 ms de release, sobre el canal más fuerte (los dos canales se enlazan).
- **Cuánto mueve el drive:** a ±100, medio dB por cada dB que el nivel se aleja de −18 dBFS, con un tope de ±12 dB. El drive efectivo queda entre 0 y 36 dB.
- **Signo:** en positivo, los golpes saturan más; en negativo, salen más limpios.
- **Ritmo de cálculo:** el drive se recalcula cada 4 muestras (a la frecuencia de oversampling) mientras Dynamics actúa, y solo cuando cambia si no.
- **Compensación de nivel:** sigue al knob y no a la modulación. Así Dynamics cambia el carácter, no el volumen de cada golpe.
- **Medido:** con un tono a −6 dBFS y Cinta saturada a 6 dB, +100 más que duplica la distorsión y −100 la reduce a menos de la mitad.

## 6. Feedback

**Respuesta 3:** la salida del estilo vuelve a la entrada de la banda a través de un pasa-banda TPT en «Frec. FB» (Q = 3, ganancia 1 en el pico).
- **Limitador:** el retorno pasa por una tanh suave con techo de −6 dBFS antes de sumarse.
- **Ganancia del bucle:** el 100 % equivale a 1,25. Basta para sostener un tono mientras entra señal; la curva del estilo y el limitador lo mantienen acotado.
- **Puerta:** cierra el bucle cuando la entrada de la banda se queda por debajo de −60 dBFS. Abre en 10 ms y cierra en 100 ms. Con el release del detector, el feedback se apaga en menos de un segundo al parar la música (unos 0,5 s desde 0 dBFS).
- **Red de seguridad:** el clipper de seguridad del pie.
- **Medido:**
  - 5 estilos × Frec. FB de 20 Hz, 1 kHz y 20 kHz × drive 0, 12 y 24 dB, con feedback al 100 % y 2 s de ruido a −6 dBFS: el pico nunca pasa de +12 dBFS, nunca aparece un NaN, y un segundo después de que pare la entrada la salida está por debajo de −80 dBFS;
  - al 60 % se oye la resonancia: más de 3 dB alrededor de Frec. FB, y aún más al 100 %.

## 7. Tono, mezcla, nivel, bypass y solo

- **Tono (respuesta 5):** después del estilo y antes del Mix, con los filtros del EQ (`dsp::eq::designBand`). Graves: estante a 100 Hz. Medios: campana a 1 kHz. Agudos: estante a 8 kHz. Presencia: campana a 4 kHz con Q 1. Con la ganancia a 0, el filtro no se calcula.
- **Mix y Nivel:** salida = nivel · (x + mix · (procesada − x)). Con Mix a 0 % y Nivel a 0 dB, la banda es su entrada.
- **Bypass** (guardado y automatizable): la banda sale sin procesar, ni siquiera el Nivel, con un fundido de 20 ms.
- **Solo** (varias bandas, no se guarda): cada banda tiene un peso que va a 0 o a 1 en 20 ms. Se oyen solo las bandas en solo, con su procesado. Al cerrar la ventana del plugin se quita el solo.
- **Suavizado:**
  - drive, mix, feedback, dynamics, nivel y tono se deslizan en 20 ms;
  - Frec. FB se desliza en octavas;
  - los filtros se recalculan cada 32 muestras con rampa de coeficientes;
  - un cambio de estilo hace un fundido de 20 ms entre el estilo anterior y el nuevo, que arranca en reposo.

## 8. Cuándo es idéntico a la entrada

- **Banda neutra:** cuando con sus ajustes nunca puede cambiar su señal:
  - está en bypass; o
  - tiene Mix a 0 % y Nivel a 0 dB; o
  - tiene drive 0, Dynamics ≤ 0, sin feedback, tono plano y Nivel a 0 dB.

  Una banda neutra sin nada deslizándose no se calcula y deja su señal intacta.
- **Módulo neutro:** cuando todas sus bandas lo son y ninguna está en solo. Entonces `ModuleBase` no calcula nada y la salida es la entrada retrasada, idéntica bit a bit a cualquier calidad. Es el caso de los valores por defecto (una banda, Cinta cálida, drive 0) y también de varias bandas con drive 0 (respuesta 6).
- **Al salir de neutro con varias bandas:** al subir el primer drive, los crossovers entran con el fundido de 10 ms de `ModuleBase`. Las bandas sin procesar suman plano en magnitud, pero con la fase de los crossovers, así que durante esos 10 ms la mezcla con la señal seca forma un pequeño valle cerca de cada crossover. Es breve y suave, sin clic.
- **Medido:**
  - idéntico bit a bit con los valores por defecto, con 6 bandas de estilos distintos a drive 0, con drive 24 y Mix 0 % en todas las bandas, y con Dynamics negativo o bypass, a 1x, 2x y 8x;
  - los cambios de bandas, de pendiente, de crossover, de estilo, de drive, de bypass y de solo con un tono sonando no producen clics: la puntuación del detector de la fase 0 queda a menos de 0,002 de la de la señal sin cambios.

## 9. Oversampling y aliasing

El factor del módulo es el mayor entre su selector (Off, 2x, 4x u 8x) y la calidad global: 2x al reproducir y 8x al exportar, por defecto.

**Medido en los tests.** Un tono de 4,3 kHz a −6 dBFS, empujado fuerte (18 dB de drive; 12 dB en el Clipper duro), a 48 kHz. Se mide lo que no es fundamental ni armónico: aliasing y otros productos.

| Estilo | Sin oversampling | Con 8x | Umbral del test a 8x |
|---|---:|---:|---:|
| Cinta saturada | −19 dB | −99 dB | −80 dB |
| Válvula cálida | −36 dB | −66 dB | −55 dB |
| Transformador grueso | −28 dB | −108 dB | −80 dB |
| Suave sutil | −40 dB | −121 dB | −80 dB |
| Suave fuerte | −26 dB | −90 dB | −80 dB |
| Clipper suave | −24 dB | −82 dB | −75 dB |
| Clipper duro (12 dB) | −31 dB | −72 dB | −65 dB |
| Amp crunch | −19 dB | −63 dB | −55 dB |

El test exige además que el oversampling 8x lo mejore en al menos 25 dB.

**Por qué las curvas asimétricas quedan peor.** Válvula y Amp mezclan el tono con las imágenes que deja el filtro de sobremuestreo (a unos −90 dB) por debajo de la frecuencia de muestreo. Con una curva asimétrica, algunos de esos productos caen dentro de la banda audible. Están muy por debajo de lo audible con un tono tan exigente, y aún más con música.

## 10. CPU

Medido en el Xeon de 2,1 GHz de la sesión de desarrollo. El plugin completo, estéreo, 48 kHz y bloques de 512; el resto de módulos con sus valores por defecto. La tabla de cada ejecución del CI tiene los valores de su máquina.

| Caso | % de un núcleo |
|---|---:|
| Plugin con los valores por defecto (saturación neutra) | 1,5 |
| 1 banda (Cinta) con drive, a 2x | ≈ 3 |
| 3 bandas a 24 dB/oct con drive, a 2x | ≈ 4 |
| 6 bandas a 48 dB/oct con drive, feedback, dynamics y tono, a 2x | ≈ 10 |
| Lo mismo con el oversampling propio a 8x | ≈ 38 |

**Dónde se va el tiempo.** Con 6 bandas a 48 dB/oct, la red de crossovers calcula 55 secciones por canal y muestra. Lo demás es el bucle de cada banda: estilo, tono y feedback. La tanh rápida y el drive a ritmo de control redujeron el caso de 6 bandas del 14 % al 10 %. Una optimización posible, sin hacer: un árbol de crossovers (dividir primero por la mitad) necesita 6 pasa-todo en lugar de 10 con 6 bandas.

## 11. Referencias

- S. H. Linkwitz, "Active Crossover Networks for Noncoincident Drivers", *JAES* 24(1), 1976 (crossovers Linkwitz-Riley).
- S. P. Lipshitz, J. Vanderkooy, "In-Phase Crossover Network Design", *JAES* 34(11), 1986 (suma pasa-todo y compensación de fase entre bandas).
- A. Simper, "Linear Trapezoidal Integrated State Variable Filter", Cytomic, 2013 (SVF TPT, también en el EQ).
- V. Zavalishin, *The Art of VA Filter Design*, Native Instruments, 2018 (filtros TPT y su resolución implícita).
- U. Zölzer (ed.), *DAFX: Digital Audio Effects*, 2.ª ed., Wiley, 2011, cap. 4 (distorsión, curvas de saturación y énfasis).
- J. Pakarinen, D. T. Yeh, "A Review of Digital Techniques for Modeling Vacuum-Tube Guitar Amplifiers", *Computer Music Journal* 33(2), 2009 (curvas asimétricas y armónicos pares).
- G. A. Baker, P. Graves-Morris, *Padé Approximants*, Cambridge University Press, 1996 (aproximante de la tanh).
- Manual de FabFilter Saturn 2: solo el comportamiento (bandas, estilos, feedback, dynamics), regla 8.

## 12. Descripción para el usuario

Texto para el futuro botón de información del módulo (§13, 2026-11-12).

- **Bandas:** de 1 a 6. «+ Banda» divide la banda seleccionada por la mitad, y un doble clic en la pantalla divide la banda justo ahí (a 1/3 de octava como mínimo de sus bordes); en los dos casos la nueva copia sus ajustes. Para quitar una, usa la × de su mini panel o la tecla Supr; la vecina ocupa su hueco. Con varias bandas a drive 0 el sonido no cambia.
- **Mini panel de banda:** arriba de la banda bajo el cursor (o de la seleccionada), donde estaba su nombre, como el del EQ. Lleva el estilo (abre la rejilla), y a su derecha el solo (un clic lo deja puesto, mantenerlo lo hace momentáneo) y el bypass; al final, la ×. Debajo, el drive y el nivel: doble clic para escribirlos. La rueda sobre él cambia el drive, como sobre la banda.
- **Crossovers:** se arrastran por su línea o por su frecuencia; con doble clic en ellos se escribe la frecuencia. Siempre quedan al menos a 1/3 de octava. Cada uno tiene su pendiente (6, 12, 24 o 48 dB/oct) en el botón de mitad de su línea: un clic las muestra y la rueda las recorre. La pendiente marca cuánto se solapan las dos bandas vecinas. Con cualquier pendiente, las bandas sin procesar suman la señal original.
- **Estilo:** cada banda tiene uno de 15, en 6 familias:
  - *Cinta:* redondea los picos y quita algo de agudos al apretar.
  - *Válvula:* añade armónicos pares, cálidos.
  - *Transformador:* satura más los graves y da cuerpo.
  - *Suave:* saturación neutra, sin color.
  - *Clipper:* recorta los picos, con la esquina redondeada o seca.
  - *Amp:* un preamplificador con más medios.

  Con drive 0, ningún estilo cambia el sonido.
- **Drive:** cuánto se empuja la banda contra la curva. El volumen se compensa solo, así que subirlo cambia sobre todo el carácter. También se cambia arrastrando arriba o abajo dentro de la banda o con la rueda (con Mayús, en pasos finos).
- **Mix:** mezcla la banda saturada con la limpia.
- **Feedback y Frec. FB:** devuelven la salida de la banda a su entrada por un filtro que resuena en Frec. FB. Al 100 % puede sostener un pitido mientras suena la música; al parar, se apaga en menos de un segundo.
- **Dynamics:** el drive sigue al nivel de la banda. En positivo, los golpes saturan más; en negativo, salen más limpios.
- **Tono:** graves, medios, agudos y presencia, después de saturar.
- **Nivel:** volumen de salida de la banda. También se cambia arrastrando el punto de su línea en la pantalla.
- **Solo y Bypass:** el solo deja oír solo esa banda (puede haber varias). Un clic lo deja activado; mantenerlo pulsado lo activa solo mientras lo pulsas. No se guarda. El bypass deja la banda sin procesar; se guarda y se puede automatizar.
- **Oversampling:** procesa la saturación a 2, 4 u 8 veces la frecuencia de muestreo para reducir el aliasing. Si la calidad global es mayor, manda la global. La latencia del plugin no cambia.
