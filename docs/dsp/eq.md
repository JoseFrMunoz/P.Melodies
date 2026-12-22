# EQ: diseño de los filtros

Código: `src/dsp/eq/EqFilterDesign.*` (diseño) y `src/dsp/eq/SvfCascade.h` (proceso). Tests: `tests/EqDesignTests.cpp`.

La especificación (§4) pide un EQ de **latencia cero** cuya curva sea **fiel a la analógica también cerca de Nyquist**, sin el «encogimiento» de los agudos, y que aguante automatizaciones rápidas. El diseño tiene tres pasos:

1. Cada banda parte de un **prototipo analógico**: la curva que tendría un EQ analógico ideal.
2. Cada sección del prototipo se convierte en una **sección digital** cuya magnitud se parece lo más posible a la analógica hasta Nyquist.
3. Cada sección digital se ejecuta como un **filtro de variables de estado TPT** (SVF), estable aunque sus coeficientes cambien muestra a muestra.

## 1. Prototipos analógicos

En las fórmulas, *s* está normalizada a la frecuencia de la banda (s = j es la frecuencia de la banda), *G* es la ganancia en dB y A = 10^(G/40).

| Tipo | H(s) | Notas |
|---|---|---|
| Campana | (s² + s·A/Q + 1) / (s² + s/(A·Q) + 1) | Simétrica: un corte es el inverso exacto del realce. |
| Shelf grave | A·(s² + (√A/Qs)·s + A) / (A·s² + (√A/Qs)·s + 1) | G en DC, G/2 en su frecuencia, 0 dB en agudos. |
| Shelf agudo | A·(A·s² + (√A/Qs)·s + 1) / (s² + (√A/Qs)·s + A) | Lo mismo, al revés. |
| Tilt shelf | 10^(−G/20) × shelf agudo de 2G | −G en graves, +G en agudos y 0 dB en su frecuencia (§12). |
| Notch | (s² + 1) / (s² + s/Q + 1) | Cero exacto en su frecuencia. |
| Pasa-banda | (s/Q) / (s² + s/Q + 1) | 0 dB en su frecuencia. |
| Corte de graves / agudos | Butterworth de orden n = pendiente / 6 | 6 a 96 dB/oct: secciones de 2.º orden más una de 1.º si n es impar. |

**Convenio de la Q** (como en Pro-Q, Q = 1 es la forma por defecto de cada tipo):
- Campana, notch y pasa-banda: la Q es la del prototipo.
- Shelves y tilt: Qs = Q / √2. Con Q = 1 la transición es suave, sin rebote; con más Q aparece un rebote resonante a cada lado.
- Cortes: Q = 1 es la respuesta máximamente plana (Butterworth, −3 dB en la frecuencia de corte). La Q multiplica la de la sección que ya es más resonante. Un corte de 6 dB/oct no tiene Q.

## 2. De analógico a digital

Una sección digital de 2.º orden tiene cinco coeficientes. Su respuesta se repite y se pliega en Nyquist, así que no puede seguir a la analógica hasta arriba del todo: la transformación bilineal clásica (Robert Bristow-Johnson) la obliga a valer lo mismo que en DC justo en Nyquist, y por eso las campanas agudas se estrechan y caen. Para evitarlo, el diseño **ajusta la magnitud** (no la fase) a la del prototipo, con estas herramientas:

- **Base phi (Vicanek 2016):** el cuadrado de la magnitud de un polinomio de 2.º orden en z⁻¹ es lineal en tres coeficientes, |N|² = P0·cos²(w/2) + P1·sin²(w/2) + P2·sin²(w). Igualar |H|² en una frecuencia da una ecuación lineal.
- **Ajuste de tres puntos (Vicanek):** polos por **invarianza al impulso** (z = e^(sT)) y numerador de fase mínima con la magnitud exacta en DC, en la frecuencia de la banda y en Nyquist.
- **Ajuste de cinco puntos:** polos y ceros a la vez. La magnitud es exacta en DC, en Nyquist, en la frecuencia de la banda y en los dos bordes de su pico (las frecuencias a media ganancia en dB). Son tres ecuaciones lineales en (Q0, P2, Q2), que luego se factorizan en un biquad estable y de fase mínima.
- **Mínimos cuadrados ponderados:** el mismo planteamiento con diez frecuencias repartidas hasta casi Nyquist, más la de la banda con mucho peso. El error se divide por la magnitud esperada, de modo que se minimiza el error relativo. Hace dos pasadas al estilo Steiglitz-McBride, empezando por los polos de la invarianza al impulso.
- **Inversión:** una campana o un shelf que cortan mucho no tienen solución de tres puntos con esos polos, pero su realce simétrico sí. Como el corte analógico es exactamente el inverso del realce, se diseña el realce y se invierte: los ceros pasan a ser polos.
- **Casos con forma fija:**
  - Pasa-altos: doble cero en DC, para que la pendiente sea exacta en la banda eliminada.
  - Notch: par de ceros exactamente sobre la circunferencia unidad, en su frecuencia, para que la muesca sea completa.
  - Secciones de 1.º orden: un polo por invarianza al impulso, exactas en DC y en Nyquist.

**Elección:** cada sección prueba los métodos que le corresponden y se queda con el que menos se desvía en dB del prototipo, medido en 12 frecuencias de control: de dos octavas por debajo de la banda hasta casi Nyquist, más la de la banda y sus bordes. Por debajo de −40 dB cuenta como −40 dB, porque en una banda eliminada solo importa la forma.

**Coste:** la elección completa cuesta unos 6 µs por campana y unos 45 µs por corte de 96 dB/oct. Se hace solo cuando cambia el destino de un parámetro. Mientras el parámetro se desliza hacia ese destino, se reutiliza el método elegido para cada sección (`DesignChoices`): 0,9 µs por campana y 7 µs por corte de 96 dB/oct.

## 3. Proceso: SVF con mezcla de salidas

Cada sección digital se ejecuta como un **SVF TPT** con la forma de Simper (2013), que integra con la regla trapezoidal. Su estado son las dos «corrientes» de los integradores, que no saltan cuando cambian los coeficientes. Por eso se pueden poner coeficientes nuevos cada pocas muestras mientras un parámetro se desliza, sin clics ni inestabilidad.

- **Cualquier biquad estable** se puede escribir así:
  - g y k se obtienen de A = 1 + a1 + a2, B = 1 − a1 + a2 y C = 1 − a2: g = √(A/B) y k = 2C/(B·g).
  - La salida mezcla las tres del SVF: grave × ganancia en DC + agudo × ganancia en Nyquist + banda × un tercer coeficiente, que se deduce de b0.
- **Estabilidad:** el filtro es estable si g > 0 y k > 0. Un test lo comprueba en todas las combinaciones extremas.
- **Precisión:** el diseño se calcula en doble precisión y el proceso en `float`. A, B y C se calculan sin cancelaciones (con `expm1`), así que una banda de 10 Hz a 192 kHz sigue siendo exacta.

## 4. Carácter por banda (Clean, Subtle, Warm)

Desde la revisión de P.P. del 2026-12-22, cada banda tiene su carácter (antes era uno global, a la salida de todo el EQ). Está en `src/dsp/eq/EqCharacter.h`.

- **Zona:** un SVF TPT de una sección (Simper) sobre la **salida** de la banda saca la parte del espectro que la banda toca: pasa-banda en su frecuencia y con su Q (campana, notch, pasa-banda), pasa-bajos o pasa-altos de 2.º orden (shelves; en el tilt, el lado que sube) y pasa-banda en el borde con la resonancia del corte (cortes). Al salir de la banda, un realce le da más nivel y un notch o un corte dejan poco que saturar.
- **Residuo:** solo se suma la distorsión de la zona, `y = banda + cantidad · DC-block(DE(sat(d) − d))`, con `d = PE(zona)`. El resto del espectro no cambia y Clean es, bit a bit, la banda sin carácter.
- **Curvas:** polinomios de orden bajo con límites suaves (pendiente 0 en los extremos). *Subtle*: cúbica (armónicos impares) con los graves +6 dB antes de la curva. *Warm*: asimétrica (sobre todo el 2.º armónico y algo del 3.º).
- **Énfasis:** antes de la curva, un shelf de primer orden baja los agudos desde 2 kHz hasta −18 dB, y después se deshace. Los armónicos que caerían por encima de Nyquist (aliasing) nacen mucho más bajos, sin oversampling, así que el EQ sigue con latencia cero.
- **Cantidad:** crece con el realce: 0 a 0 dB (o bajando), 1 a +6 dB o más; como la zona tiene más nivel con más realce, la saturación sigue creciendo por encima de +6 dB. Cortes, notch y pasa-banda: 0,5 fijo. La gráfica usa el mismo valor para teñir de rojo el relleno de la banda.
- **Cambios suaves:** cambiar de carácter hace un fundido de 20 ms entre residuos; la zona y la cantidad se mueven en rampas lineales (en un cambio de forma, al ritmo del fundido entre formas).

Medido (tests `[character]`, 48 kHz): con una campana de +6 dB, Q 1, a 1 kHz y un tono a −12 dBFS, Subtle da ≈ 1,0 % de THD (casi todo 3.º armónico) y Warm ≈ 3,0 % (sobre todo 2.º). Con +3 dB y +12 dB, menos y más. Un tono en la zona de otra banda con carácter apenas se colorea (más de 20 dB menos). Un tono de 10 kHz a −18 dBFS con +6 dB deja el aliasing más de 75 dB por debajo.

## Precisión medida (tests)

Diferencia con el prototipo analógico, con bandas hasta fs/8 (6 kHz a 48 kHz) y las Q habituales de cada tipo. Es la misma a 44,1, 48, 96 y 192 kHz:

| Tipo | Hasta fs/4 | De fs/4 a 0,45·fs |
|---|---|---|
| Campana (Q 0,3–10, ±18 dB) | ≤ 0,25 dB | ≤ 0,65 dB |
| Shelves y tilt (Q 0,5–2) | ≤ 0,30 dB | ≤ 0,48 dB |
| Corte de graves (6–96 dB/oct, Q 0,5–2) | ≤ 0,27 dB | ≤ 0,33 dB |
| Corte de agudos | ≤ 0,67 dB | ≤ 1,6 dB (banda eliminada, 30–40 dB por debajo) |
| Pasa-banda | ≤ 0,56 dB | ≤ 0,93 dB |
| Notch | cero exacto en su frecuencia (< −170 dB); error lineal ≤ 0,03 |

- **Ganancias exactas:** la campana da exactamente su ganancia en su frecuencia y los shelves en DC.
- **Frente al bilineal:** una campana de +12 dB a 10 kHz, Q 1, a 44,1 kHz se desvía menos de 0,6 dB de la analógica entre 14 y 20 kHz. La bilineal clásica se desvía más de 2 dB (test «near Nyquist the curve does not cramp»).
- **Bandas muy cerca de Nyquist:** la frecuencia se limita a 0,475·fs (§4). Allí ningún filtro de 2.º orden sigue del todo a la analógica.

## Descripción para el usuario

Es el texto de la tarjeta «i» del módulo (respuesta 8 de la fase 5). `tools/module_help.py` lo convierte en `src/ui/ModuleHelp.cpp`: el primer párrafo es la entrada; cada viñeta `- **Nombre:** texto` es un apartado, y las viñetas sangradas `- *Nombre:* texto`, sus opciones.

**EQ** quita o realza zonas de frecuencia con hasta 8 bandas. Sin bandas no cambia nada, y no añade latencia.

- **Crear una banda:** doble clic en un hueco de la gráfica. Nace en ese punto: campana en el centro, shelf o corte cerca de los extremos y notch si haces clic abajo del todo.
- **Mover una banda:** arrastra su punto: a los lados cambia la frecuencia y arriba o abajo, la ganancia. Con Ctrl, en pasos finos. La rueda cambia la Q (en los cortes, la pendiente; con Ctrl, la Q; con Mayús, en pasos finos).
- **Mini panel:** al pasar el ratón por una banda aparece encima, con su forma, su carácter, el solo, el bypass y la ×. Doble clic en el punto para escribir los valores. Abajo, el editor de la banda seleccionada tiene los mismos controles con knobs.
- **Formas:**
  - *Campana:* sube o baja una zona alrededor de la frecuencia; la Q marca lo ancha que es.
  - *Shelf grave y Shelf agudo:* sube o baja todo lo que queda por debajo o por encima.
  - *Corte de graves y Corte de agudos:* quitan lo que queda por debajo o por encima. La pendiente va de 6 a 96 dB/oct y la Q es la resonancia del borde.
  - *Notch:* quita una franja muy estrecha (un zumbido, una resonancia).
  - *Pasa-banda:* deja solo la zona de alrededor.
  - *Tilt shelf:* inclina todo el espectro: más agudos y menos graves, o al revés.
- **Solo:** escuchas solo la zona que toca la banda (en los cortes, lo que quitan). En el mini panel, mantenlo pulsado y arrastra a los lados para buscar por el espectro; al soltar, se apaga.
- **Bypass y eliminar:** el bypass deja la banda sin efecto sin borrarla (también Alt+clic en su punto). La × o la tecla Supr la quitan.
- **Carácter:** cada banda tiene el suyo; un clic en su botón pasa de *Clean* a *Subtle* y a *Warm*. Una banda nueva nace en Clean. *Clean* es transparente; *Subtle* satura la zona de la banda con suavidad, tipo transformador, y *Warm*, más marcado, tipo válvula. Satura más cuanto más realza la banda (a 0 dB, nada); los cortes y el notch, solo un poco en su borde. El resto del espectro queda limpio. En la gráfica, la zona que satura se tiñe de rojo: suave en Subtle, intenso en Warm.
- **Analizador:** muestra el espectro de la entrada (Pre) o de la salida (Post) del EQ, o nada.
- **Escala:** ±6, ±12 o ±30 dB en la gráfica. Si llevas una banda más allá, pasa sola a la siguiente.

## Referencias

- M. Vicanek, *Matched Second Order Digital Filters*, 2016 (base phi, ajuste de tres puntos con polos por invarianza al impulso, inversión del realce).
- A. Simper, *Linear Trapezoidal Integrated State Variable Filter* y *Solving the continuous SVF equations using trapezoidal integration and equivalent currents*, Cytomic, 2013 (SVF TPT y mezcla de salidas).
- V. Zavalishin, *The Art of VA Filter Design*, rev. 2.1, 2018 (integración trapezoidal, TPT).
- R. Bristow-Johnson, *Cookbook formulae for audio EQ biquad filter coefficients* (prototipos analógicos de campana y shelves, y diseño bilineal de comparación).
- S. J. Orfanidis, "Digital Parametric Equalizer Design With Prescribed Nyquist-Frequency Gain", *J. Audio Eng. Soc.* 45(6), 1997 (el problema del encogimiento cerca de Nyquist).
- K. Steiglitz, L. E. McBride, "A technique for the identification of linear systems", *IEEE Trans. Automatic Control* 10(4), 1965 (reponderación iterativa del error de ecuación).
- S. Butterworth, "On the Theory of Filter Amplifiers", *Wireless Engineer* 7, 1930 (Q de las secciones de los cortes).
