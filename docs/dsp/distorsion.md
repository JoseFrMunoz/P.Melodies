# Distorsión: diseño del DSP

Código: `src/dsp/dist/` (curvas de los modos, retención de muestras y datos de la pantalla de forma de onda) y `src/modules/dist/` (parámetros y módulo). Tests: `tests/DistDspTests.cpp` y `tests/DistModuleTests.cpp`.

La especificación (§7) pide una distorsión de banda completa con seis modos. Las respuestas de P.P. a las diez preguntas de la fase 4 (§12, 2026-12-22) fijan cómo suena cada parte. Este documento explica cómo está hecho. Referencias de comportamiento (regla 8: ni su código, ni sus nombres, ni su interfaz): Distructor de FL Studio, con Fruity Fast Dist, Fruity WaveShaper y Saturn 2 como apoyo.

```
x ─ pre HP ─ pre LP ─ p ─┬─ × drive ─ curva del modo ─ (retención) ─ − p ─ quitar DC ─ + p ─ tono ─┐
                         └──────────────────────────────────────────────────────────────────────────┤
x ───────────────────────────────────────────────────────────────── × (1 − mix) ──── + × mix ───────┴─ × salida
```

Todo el módulo funciona a la frecuencia de oversampling: su selector (Off, 2x, 4x u 8x) o la calidad global, la mayor de las dos. No tiene latencia propia: la del plugin no cambia.

## 1. Modos (`DistortionCurves.h`)

Cada curva recibe la muestra con el drive aplicado, *u = p · drive*, y devuelve un valor entre −1 y +1. Por eso, antes del tono y la salida, el módulo nunca pasa de 0 dBFS (respuesta 2: sin compensación automática del drive). La excepción son unas décimas de dB por el quitado de DC (§3).

| Modo | Curva | Con drive 0 |
|---|---|---|
| **Hard clip** | `clamp(u, −1, 1)` | Solo actúa por encima de 0 dBFS. |
| **Foldback** | Lo que pasa de ±1 se refleja hacia dentro: una onda triangular de periodo 4 (1 → 1, 2 → 0, 3 → −1, 4 → 0…). Dentro de ±1 es la identidad exacta. | Solo actúa por encima de 0 dBFS. |
| **Rectificador** | Onda completa con recorte suave: `tanh(|u|)`. El `|u|` dobla la frecuencia (una octava arriba) y solo deja armónicos pares; la `tanh` redondea la parte alta. | Actúa siempre: se dosifica con Mix. |
| **Fuzz** | `tanh` desplazada: `(tanh(2(u + 0,15)) − tanh(0,3)) / (1 + tanh(0,3))`. Pasa por 0, es monótona y las dos mitades saturan a niveles distintos (armónicos pares e impares). Con mucho drive es casi cuadrada. | Colorea un poco: unos +3 dB de ganancia en señales pequeñas. |
| **Bitcrusher** | Recorte a ±1 y cuantizador *mid-tread* con paso 2^(1 − bits). El cero es un nivel, así que el silencio sigue en silencio; con 1 bit quedan tres niveles (−1, 0, +1) y con 16 bits el error es como mucho media unidad del bit menos significativo (−96 dBFS). Bits continuos (respuesta 6): 8,5 bits es un paso intermedio entre 8 y 9. Sin dither. | Actúa según los Bits. |
| **Downsample** | Recorte a ±1 y retención de muestras (§2). | Actúa según la Frecuencia. |

Las curvas son funciones puras: la pantalla de la curva de transferencia usa el mismo código que el audio.

## 2. Retención de muestras (Downsample)

- **Acumulador de fase.** Cada muestra avanza *Frecuencia / frecuencia de proceso*. Al pasar de 1, la salida toma la entrada actual y la retiene hasta el siguiente paso. Funciona con cualquier relación, también no entera.
- **Sin filtro previo** (respuesta 7). Lo que hay por encima de la mitad de la Frecuencia se pliega: es el efecto.
- **A la frecuencia del proyecto o más,** el modo no retiene nada.
- **Con oversampling** (respuesta 8), la retención funciona a la frecuencia interna. Las imágenes que produce por debajo de la Nyquist del proyecto son las mismas que sin oversampling, porque dependen solo de la Frecuencia; lo que se quita es el aliasing extra contra la frecuencia del proyecto (las imágenes por encima de su Nyquist, que sin oversampling se pliegan otra vez). El test lo mide con un seno al 15 % de la Frecuencia: su imagen en *Frecuencia − f* sale a −15 dB (la ponderación *sinc* de la retención) con y sin oversampling. Con el selector en **Off** se oye la versión más cruda.

## 3. Quitar la componente continua

- El rectificador y el fuzz generan DC. Cualquier recorte de una onda asimétrica también (un bombo, por ejemplo).
- Solo el **residuo** de la distorsión (*curva − p*) pasa por el filtro de DC, un pasa-altos de un polo a 5 Hz (*y = x − x₋₁ + R·y₋₁*). La salida es *p + DC(curva − p)*. Si la curva no cambia nada (Hard clip o Foldback dentro de ±1), el residuo es 0 y lo procesado es exactamente *p*.
- **Coste:** por debajo de 5 Hz, lo que no se distorsiona pasa entero. Con graves muy recortados, esa pequeña parte del residuo hace que los picos pasen un poco de 0 dBFS (medido: +0,35 dB con un seno de 110 Hz recortado 48 dB; el test admite hasta +0,5 dB). El clipper de seguridad del final de la cadena lo recoge.
- A 5 Hz y no a 10 Hz como en la saturación: la mitad de ese exceso, y la DC sigue desapareciendo en unos 30 ms.

## 4. Filtros y tono

- **Pre HP y Pre LP** (respuesta 5): Butterworth de 12 dB/oct, con el diseño de filtros del EQ (`dsp/eq`) en secciones TPT. Solo filtran lo que se distorsiona: la parte seca del Mix es la entrada tal cual.
- **Tono** (respuesta 4): el tilt del EQ, girando en 1 kHz, después de la curva. Con +6, los agudos suben 6 dB y los graves bajan 6 dB.
- **En los extremos** (20 Hz, 20 kHz y tono 0) no hay filtro. Al encenderse, el filtro arranca como identidad (los mismos polos, con la salida igual a la entrada) y se desliza hasta su diseño en 20 ms. Al apagarse hace lo contrario y después se detiene. Así, encenderlo o apagarlo no da clic.

## 5. Mezcla, salida y suavizado

- **Mix:** *seco + mix · (procesado − seco)*. La parte seca es la entrada del módulo.
- **Salida** después del Mix (respuesta 3): con Mix a 0 % es un control de volumen.
- **Suavizado:**
  - drive y salida: multiplicativo, 20 ms;
  - mix y bits: lineal, 20 ms;
  - los filtros se deslizan entre diseños;
  - un cambio de modo cruza las dos curvas en 20 ms.

## 6. Cuándo es idéntico a la entrada

- **Neutro** (no se calcula nada): Mix a 0 % y Salida a 0 dB.
- **En espera**, como el compresor en su umbral de 0 dB. Se cumplen todas estas condiciones:
  - el modo es Hard clip o Foldback;
  - el drive está a 0 dB;
  - los filtros están abiertos, el tono plano y la salida a 0 dB;
  - nada ha pasado de ±1 en los últimos 50 ms;
  - el filtro de DC se ha vaciado (menos de −80 dB).

  Entonces la salida es la entrada bit a bit, aunque la calidad global encienda el oversampling, cuyos filtros cambiarían la señal un poco. El núcleo sigue calculando y ve la entrada una latencia del módulo antes de que llegue a la salida. Cuando algo pasa de 0 dBFS, la ruta procesada entra en 1 ms y ya está activa cuando llega el pico.
- Por eso los **valores por defecto** (respuesta 10) no tocan una señal por debajo de 0 dBFS y solo recortan lo que pasa. Los tests lo comprueban con ruido a −8 dBFS (sus picos entre muestras tampoco llegan a 0 dBFS) a todas las calidades.

## 7. Pantallas (`src/ui/dist/`)

**Curva de transferencia.** Usa las mismas funciones que el audio, con el drive y los bits del momento. El eje horizontal es la muestra de entrada de −1 a +1 (0 dBFS); la línea discontinua es la señal sin tocar. Se dibuja con cuatro puntos por píxel, para que los escalones del Bitcrusher salgan nítidos. Downsample dibuja el recorte que hace antes de retener (una recta con drive 0) y una nota: «Actúa en el tiempo: mira la forma de onda».

**Forma de onda.**
- El módulo que se oye envía, por la cola sin bloqueos de la fase 0 (`DistortionScope`), cada muestra de su entrada y de su salida, en mono (media de los canales) y alineadas en el tiempo.
- La interfaz guarda el último cuarto de segundo y busca el disparo: el cruce más reciente de la entrada por cero hacia arriba que aún tenga 20 ms detrás. Con histéresis: solo cuenta tras haber bajado del −5 % de su pico, así el ruido alrededor de cero no mueve la imagen.
- Una sola escala para las dos, con un 10 % de margen sobre el pico: se abre al momento y se cierra poco a poco.
- **Congelada** mientras la entrada esté por debajo de −60 dBFS: la imagen termina en la última muestra con sonido. Lo que el módulo aún deja salir sin entrada (la cola del filtro de DC, por ejemplo) no se dibuja.
- La entrada es la del módulo, antes de los filtros previos: con el Pre HP cerca de la frecuencia de la nota, la salida se ve adelantada respecto a la entrada. Es el desfase real del filtro.
- Con otra página a la vista, las muestras se descartan.

## 8. Oversampling y aliasing

- Los modos de curva (Hard clip, Foldback, Rectificador y Fuzz) generan armónicos por encima de la Nyquist; sin oversampling se pliegan.
- Test: un seno de unos 4,3 kHz a −6 dBFS, con drive de 18 dB. A 8x, lo que no es armónico queda al menos 15 dB por debajo que sin oversampling, en los cuatro modos.

## 9. Medido en los tests

- Mix 0 %: idéntico a la entrada bit a bit, en los seis modos y con oversampling Off, 2x y 8x (§9).
- Valores por defecto: idénticos bit a bit por debajo de 0 dBFS a cualquier calidad; tras cortar un pico vuelven a estar en espera.
- Cada modo da exactamente su curva: el módulo y la misma cuenta hecha en el test coinciden a menos de 10⁻⁵.
- Bitcrusher a 16 bits: error menor de −90 dBFS. A 4 bits, mayor de −30 dBFS.
- Downsample: un escalón por muestra retenida a la Frecuencia pedida (±3 %), a 44,1, 48 y 96 kHz.
- Sin NaN ni Inf en ningún modo, con los ajustes extremos, a las seis frecuencias de muestreo, con señales de +12 dBFS, silencio y valores subnormales.
- Picos: +0,35 dB sobre 0 dBFS como mucho antes del tono y la salida (límite del test: +0,5 dB), y media por debajo de 0,002.
- Filtros, tono, salida después del Mix y drive sin compensar, cada uno con su medida.
- Sin clics al cambiar modo, drive, mix, salida y tono, ni al encender y apagar los filtros.
- Sin reservas de memoria en el hilo de audio.

## 10. Referencias

- U. Zölzer (ed.), *DAFX: Digital Audio Effects*, 2.ª ed., Wiley, 2011: recorte, distorsión no lineal, reducción de bits y de frecuencia de muestreo.
- F. Esqueda, H. Pöntynen, J. D. Parker, S. Bilbao, «Virtual Analog Models of the Lockhart and Serge Wavefolders», *Applied Sciences* 7(12), 2017: plegado de onda (foldback).
- J. O. Smith III, *Introduction to Digital Filters with Audio Applications*, W3K Publishing, 2007: el filtro de DC de un polo y un cero.
- A. Simper, «Linear Trap Integrated SVF», Cytomic, 2013: los filtros TPT de estado variable (los del EQ).
- Manuales de Distructor, Fruity Fast Dist, Fruity WaveShaper, Fruity Blood Overdrive, Fruity Soft Clipper y Fruity Delay 3 (image-line.com) y de Saturn 2 (fabfilter.com): solo comportamiento, enlazados en `docs/referencias/README.md`.

## 11. Descripción para el usuario

Es el texto de la tarjeta «i» del módulo (respuesta 8 de la fase 5). `tools/module_help.py` lo convierte en `src/ui/ModuleHelp.cpp`: el primer párrafo es la entrada; cada viñeta `- **Nombre:** texto` es un apartado, y las viñetas sangradas `- *Nombre:* texto`, sus opciones.

**Distorsión** ensucia toda la señal con uno de seis modos. Elige el modo en las tarjetas, sube el **Drive** para empujar la señal contra él y dosifícalo con **Mix**.

- **Modos:**
  - *Hard clip:* recorta en seco lo que pasa de 0 dBFS. Con más drive, la onda se vuelve cuadrada: agresivo y con pegada.
  - *Foldback:* lo que pasa del techo se dobla hacia dentro. Da agudos metálicos y digitales que cambian mucho con el drive.
  - *Rectificador:* da la vuelta a la parte negativa de la onda. Suena una octava más arriba, áspero y con cuerpo. Actúa siempre, también sin drive.
  - *Fuzz:* saturación fuerte y asimétrica, como un pedal de transistor. Con mucho drive, casi cuadrada.
  - *Bitcrusher:* reduce los bits (knob Bits). Por debajo de unos 10 se oye grano; con 1 a 4, ruido roto.
  - *Downsample:* baja la frecuencia de muestreo (knob Rate). Quita agudos y añade tonos metálicos que no estaban.
- **Drive:** cuánto se empuja la señal contra el modo. La curva de la izquierda muestra la forma y la onda de la derecha, lo que sale.
- **Pre HP y Pre LP:** eligen qué parte del sonido se distorsiona: por ejemplo, una 808 sin su subgrave. La parte seca del Mix queda intacta.
- **Tono:** oscurece o abrillanta el resultado.
- **Mix:** mezcla la señal distorsionada con la original.
- **Salida:** ajusta el volumen final: subir el drive sube el volumen, y se compensa aquí.
- **Oversampling:** reduce los tonos falsos (aliasing) de los modos más duros; en Bitcrusher y Downsample, Off es la versión más cruda.
