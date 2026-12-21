# Referencia: la modulación de FabFilter Saturn 2 (seguidor y generador de envolvente)

Investigación pedida por P.P. el 2026-12-21, al validar los cambios de la revisión de la fase 3 (§12). P.P. quiere modulaciones «como en Saturn 2» y le interesan **sobre todo el seguidor de envolvente y el generador de envolvente**. **Aquí no se decide nada:** el diseño de P.Melodies sale de las preguntas del final (§10). **P.P. las respondió el 2026-12-21:** las decisiones están en la especificación, §12, fila «Saturación: modulación».

- **Regla 8:** emulamos el *comportamiento*, nunca el código, los nombres, los logos ni la interfaz de Saturn 2.
- **Regla 7 de los acuerdos:** el material de FabFilter no se sube al repositorio. Sus capturas se **enlazan** desde fabfilter.com: se ven aquí, pero no están copiadas.
- **Gráficos propios:** los de [`img/saturn-2-modulacion/`](img/saturn-2-modulacion/) son nuestros. Están calculados con modelos propios sobre una señal sintética y explican los conceptos; no son medidas de Saturn 2.

Para no mezclar fuentes, cada apartado separa:

- **Lo que dice FabFilter:** manual, ayuda en línea y página del producto.
- **Lo que se ve en sus capturas.**
- **Cómo se hace normalmente en DSP:** lo que proponemos nosotros, marcado como propuesta o inferencia.

---

## 1. Resumen

1. En Saturn 2 casi cualquier parámetro se puede modular; a esos parámetros los llama *destinos*. Las *fuentes* son:
   - LFO por pasos;
   - **generador de envolvente (EG)**;
   - **seguidor de envolvente (EF)**;
   - MIDI;
   - controlador XY o deslizador.
2. Una fuente se conecta arrastrando su botón hasta el mando que se quiere mover. Cada conexión es una **ranura** (*slot*) con su propia cantidad (nivel), su signo (+/−) y un interruptor. Hay hasta **50 ranuras**.
3. El **EF escucha** una señal y la convierte en una curva suave de 0 a 1:
   - La señal puede ser la entrada, el sidechain externo o una de las bandas.
   - Se ajustan solo dos tiempos: attack y release.
   - Tiene un modo **transitorio**, que solo responde a golpes cortos.
4. El **EG dibuja su propia curva** cada vez que la señal pasa de un **umbral** (o con una nota MIDI):
   - Etapas: delay, attack, decay, sustain, hold y release.
   - Las tres curvas (attack, decay y release) tienen su propia **pendiente** (lineal, «log», «exp»).
   - Tiene dos **rangos**: 0…1, o «sustain neutro», en el que el sustain da 0.
5. Todo se ve en tiempo real:
   - un anillo alrededor de cada mando modulado, del color de la fuente;
   - puntos indicadores junto a cada mando modulado;
   - una «nube» de actividad encima de las fuentes.
6. **No están publicados en ningún sitio** los rangos de los tiempos, el rango del umbral, si el EF mide picos o RMS, ni cómo funciona el modo transitorio por dentro. En §9 propongo cómo averiguarlo.

---

## 2. Fuentes consultadas

Todas se leyeron el 2026-12-21. El SHA-256 (16 primeros caracteres) identifica la edición de cada PDF.

| Fuente | Qué aporta |
|---|---|
| [Manual de Saturn 2](https://www.fabfilter.com/downloads/pdf/help/ffsaturn2-manual.pdf) (48 págs., `59b2de152bc797dd`) | La fuente principal:<br>• pp. 13–17: modulación, ranuras, visualización.<br>• pp. 18–24: XLFO, EG, EF, MIDI, XY.<br>• pp. 3–4: novedades de la versión 2.<br>• p. 35: presets por sección.<br>• pp. 43–44: sidechain externo. |
| Ayuda en línea: [EG](https://www.fabfilter.com/help/saturn/using/eg), [EF](https://www.fabfilter.com/help/saturn/using/ef), [modulación](https://www.fabfilter.com/help/saturn/using/modulation), [ranuras](https://www.fabfilter.com/help/saturn/using/modulationslots), [visualización](https://www.fabfilter.com/help/saturn/using/modulationvisualization), [vista general](https://www.fabfilter.com/help/saturn/using/overview) | El mismo texto que el manual, **con las capturas** (enlazadas en §4–§7). |
| [Página del producto](https://www.fabfilter.com/products/saturn-2-multiband-distortion-saturation-plug-in) | Datos que no están en el manual:<br>• matriz de **50 ranuras**;<br>• XLFO de 16 pasos;<br>• «curva en los EG y detección de transitorios en los EF»;<br>• *Smart Parameter Interpolation* (cambios de parámetros suaves). |
| Manuales de [Twin 3](https://www.fabfilter.com/downloads/pdf/help/fftwin3-manual.pdf) (`0aec8b904bc45f9f`), [Volcano 3](https://www.fabfilter.com/downloads/pdf/help/ffvolcano3-manual.pdf) (`865073f73004ffeb`) y [Timeless 3](https://www.fabfilter.com/downloads/pdf/help/fftimeless3-manual.pdf) (`81fc3f7f735cec9f`) | Usan el **mismo sistema de modulación**; el texto de EG y EF es casi idéntico. Twin 3 añade dos cosas que el manual de Saturn 2 **no menciona**:<br>• un *Source Level* de −200 % a 200 % por fuente;<br>• 100 ranuras.<br>En Twin 3 se **acortaron los tiempos mínimos** del EG; en Saturn 2 no consta. |
| [Manual de Saturn 1](https://www.fabfilter.com/downloads/pdf/help/ffsaturn-manual.pdf) (`e5fbd7f470fe1df1`) | Versión anterior:<br>• el EF tenía attack y release para «suavizar los baches»;<br>• el botón del EG se ilumina por arriba mientras está disparado (etapas attack, decay y sustain). |
| FabFilter Learn, [«Modulation: Envelopes»](https://www.fabfilter.com/learn/synthesis-and-sound-design/modulation-envelopes/) (2024) | Diferencia entre generador y seguidor, y dos ejemplos de uso:<br>• EF → drive en Saturn 2, para que suene «más rico en armónicos cuanto más fuerte»;<br>• EF invertido → nivel de los ecos en Timeless 3 (*ducking*). |
| Reseñas y foros (Sound On Sound, KVR, Gearspace, Sage Audio) | **No se pudieron leer:** la red de este entorno solo permite fabfilter.com y repositorios de paquetes. Del buscador solo se ve, sin comprobar:<br>• Sound On Sound destaca el EF mejorado para «efectos dinámicos sutiles en los picos de batería»;<br>• en KVR elogian el modo transitorio para limpiar el «barro» de la saturación;<br>• Sage Audio usa envolventes cortas sobre el drive de cada banda para realzar los transitorios.<br>Ninguna fuente da tiempos ni rangos. |

---

## 3. El sistema de modulación de Saturn 2 (común a todas las fuentes)

### 3.1 Fuentes, destinos y ranuras

**Lo que dice FabFilter** (pp. 13–16):

- **Destinos:**
  - casi todos los parámetros;
  - todos los parámetros continuos de las bandas: drive, mix, feedback y su frecuencia, dynamics, tono y nivel;
  - **los crossovers** («arrastra una fuente hasta ellos»);
  - parámetros de **otras fuentes**: frecuencia, balance, glide y fase del XLFO; el **umbral** del EG; los **puntos del EG**, por ejemplo el hold.
- **Añadir una fuente:** botón «+» de la sección de modulación → nuevo XLFO, EG, EF, fuente MIDI, XY o deslizador.
  - Aparece como un **botón miniatura** que dibuja sus ajustes actuales.
  - Un clic lo **despliega** con todos sus controles.
  - Arrastrando el botón cambia su parámetro principal; en el XLFO, la frecuencia.
- **Cada fuente:**
  - tiene su **color**, que también se usa en los indicadores;
  - se puede **renombrar** con doble clic en su nombre, y el nombre se guarda;
  - tiene **presets propios** (p. 35), con un «Default» que se puede sobrescribir.
- **Botón de arrastre:** el **circulito de encima** de cada fuente.
  - Al soltarlo en un mando se crea una conexión.
  - Con un clic se abren las ranuras de esa fuente.
  - Si lleva un punto relleno, la fuente se está usando.
- **Ranuras:** la señal **siempre pasa por una ranura**, que decide cuánto modula. Desde la ranura se puede:
  - mover el **nivel**: Mayús para ajuste fino, Alt para mover todas las ranuras de la misma fuente, Ctrl+clic para volver al valor por defecto;
  - **invertir** la señal con el botón +/−;
  - **apagarla** con el interruptor que aparece al pasar el ratón;
  - cambiar su fuente o su destino desde un desplegable;
  - **borrarla**.

  El menú del panel permite además borrar, anular o invertir todas a la vez.
- **Ranuras que modulan ranuras:** una fuente puede modular el **nivel de otra ranura**. En el panel aparecen sangradas bajo la ranura que modulan.
  - Ejemplo de la captura: un deslizador «Input Drive» que controla cuánto modula un EF el drive.
- **Mostrar u ocultar:** un botón esconde las fuentes, salvo los XY y los deslizadores, que quedan como «mandos de macro» de los presets.
- **Límites:**
  - 50 ranuras (página del producto);
  - 6 XY o deslizadores (novedades, p. 4);
  - el número máximo de EF, EG y XLFO no se publica. Una reseña habla de «6 de cada tipo» (sin comprobar).

**Capturas oficiales (enlazadas):**

| Sección de modulación | Panel de ranuras | Vista general |
|---|---|---|
| ![Sección de modulación con un deslizador, un XLFO, un EG, un EF y una fuente MIDI](https://www.fabfilter.com/help_pages/saturn/images/modulation@2x.jpg) | ![Panel de ranuras del drive de la banda 2](https://www.fabfilter.com/help_pages/saturn/images/modulationslotpanel@2x.jpg) | ![Interfaz completa de Saturn 2](https://www.fabfilter.com/help_pages/saturn/images/overview@2x.jpg) |

**Lo que se ve:**

- **Sección de modulación:** una fila de fuentes bajo el panel de la banda, cada una con su miniatura (onda del LFO, forma del EG, «embudo» del EF, icono MIDI), su nombre y su circulito de arrastre de color. Encima, una nube de color hacia los mandos que modulan.
- **Panel de ranuras:** es una ventanita junto al mando. Cada ranura tiene +/−, una barra de nivel del color de la fuente, su nombre y una ×. La ranura sangrada modula el nivel de la de arriba.
- **Vista general:**
  - debajo de los mandos modulados, puntos de colores (uno por tipo de fuente);
  - arcos de color alrededor de los mandos;
  - en la pantalla de bandas, puntos junto a un crossover y sobre una banda, que indican que algo suyo está modulado.

### 3.2 Conectar arrastrando

**Lo que dice FabFilter** (p. 15):

1. Al pulsar el circulito de una fuente, la interfaz se oscurece y se **resaltan todos los destinos**.
2. Mientras se arrastra:
   - una línea une la fuente con el puntero y **se engancha** al destino más cercano;
   - las bandas de la pantalla se **activan** al pasar por encima, para poder llegar a sus mandos.
3. Al soltar se crea la ranura y se abre su panel junto al mando.

| 1. Coger | 2. Arrastrar | 3. Soltar |
|---|---|---|
| ![Coger el botón de la fuente](https://www.fabfilter.com/help_pages/saturn/images/dragdrop1@2x.jpg) | ![Arrastrar hacia un mando](https://www.fabfilter.com/help_pages/saturn/images/dragdrop2@2x.jpg) | ![Soltar en el drive](https://www.fabfilter.com/help_pages/saturn/images/dragdrop3@2x.jpg) |

### 3.3 Cómo se ve la modulación

**Lo que dice FabFilter** (p. 17). Hay tres formas de verla:

- **Indicador de nivel en el destino:**
  - es un arco alrededor del mando que **sale de la posición del mando** y muestra en tiempo real hasta dónde lo lleva la modulación;
  - es del color de la fuente, y **amarillo** si lo modulan fuentes de tipos distintos.
- **Flujo de las fuentes:** una nube difusa encima de las fuentes, hacia sus destinos. Sirve para ver la actividad general, no cada conexión, y se puede apagar.
- **Puntos indicadores:**
  - un punto de color junto a cada mando modulado, uno por tipo de fuente;
  - también en la pantalla de bandas y dentro del EG cuando algo suyo está modulado;
  - al hacer clic se abren sus ranuras.

| Anillo en el mando | Flujo de las fuentes | Puntos indicadores |
|---|---|---|
| ![Arco de modulación alrededor del drive](https://www.fabfilter.com/help_pages/saturn/images/targetlevel@2x.jpg) | ![Nube de actividad encima de las fuentes](https://www.fabfilter.com/help_pages/saturn/images/sourceflow@2x.jpg) | ![Puntos de color junto a un mando](https://www.fabfilter.com/help_pages/saturn/images/modulationindicator@2x.jpg) |

**Lo que se ve en la captura del anillo:** el arco amarillo va **hacia abajo** desde la posición del mando. Es una modulación invertida, o de varias fuentes a la vez.

### 3.4 Cómo se combinan (inferencia)

El manual no da la fórmula. Lo habitual en este tipo de sistemas, y lo que encaja con lo que se ve (el arco sale del mando y llega hasta donde lo lleva la modulación), es:

> valor real = limitar a [0, 1] ( posición del mando + Σ ( nivel de la ranura × signo × salida de la fuente ) ), todo en la escala 0…1 del mando.

En esta fórmula:

- Una fuente **unipolar** (0…1, como el EF o el EG normal) solo empuja hacia un lado desde el mando.
- Una fuente **bipolar** (−1…1, como el EG con «sustain neutro», el XY bipolar o un LFO) mueve el mando arriba y abajo.
- Una ranura que modula otra ranura **multiplica su nivel**.

Ver el diagrama de bloques de §6.

### 3.5 Las otras fuentes, en una línea

- **XLFO:**
  - LFO de hasta 16 pasos, cada uno con su valor, glide y curva de interpolación, y opción de valor aleatorio;
  - de 0,02 a 500 Hz, o sincronizado con el tempo (de 16 compases a 1/64);
  - tiene balance, desplazamiento de fase y modo arpegiador (*Snap*);
  - se reinicia con MIDI (*Retrigger* o *Legato*).
- **Fuente MIDI:** convierte velocidad, pitch bend, rueda de modulación o cualquier controlador en una señal, con curva de respuesta.
- **XY y deslizador:** «macros» que se mueven con el ratón, de una o dos dimensiones, bipolares o unipolares.

---

## 4. Seguidor de envolvente (EF)

### 4.1 Lo que dice FabFilter

Manual, p. 22; ayuda en línea, [EF](https://www.fabfilter.com/help/saturn/using/ef):

- **Qué hace:** produce una señal de **envolvente o de transitorios** a partir del nivel de un audio.
  - No inventa su forma, como el EG: **sigue** la de la señal y la suaviza.
- **Entrada** (botón de la izquierda): la señal que escucha puede ser:
  - la entrada principal (por defecto);
  - el **sidechain externo**;
  - una de las **entradas de banda** (novedad de la versión 2).
- **Escuchar** (*audition*): aparece con el sidechain o una banda como entrada. Mantenerlo pulsado deja oír la señal que está escuchando el EF.
- **Attack y release:** se ajustan arrastrando los **dos puntos** del gráfico. Deciden **cuánto se suaviza** la señal.
- **Modo:** *Envelope* (por defecto) o **Transient**. En modo transitorio, el EF **solo da salida con ráfagas cortas de energía**, como los golpes de batería.
- **Ayuda contextual** de Saturn 2, vista en una captura de FabFilter Learn: «la entrada elige el audio con el que se genera la envolvente; por defecto, la entrada normal, pero también el sidechain externo o una de las bandas».
- **Saturn 1:** el EF ya tenía attack y release para «suavizar los baches». El modo transitorio y las entradas de banda son nuevos en la versión 2.

**Lo que no tiene** (en ningún texto ni captura):

- ni umbral, ni ganancia de entrada, ni filtro propio;
- ni elección entre picos y RMS;
- ni control de estéreo.

| EF desplegado | Su miniatura | Ayuda contextual (FabFilter Learn) |
|---|---|---|
| ![EF desplegado: entrada, modo y la forma con los puntos de attack y release](https://www.fabfilter.com/help_pages/saturn/images/ef@2x.jpg) | ![Miniatura del EF](https://www.fabfilter.com/help_pages/saturn/images/efbutton@2x.jpg) | ![Ayuda contextual del parámetro de entrada del EF](https://www.fabfilter.com/static/learn/media/images/Screenshot_2024-06-13_at_11.20.07.width-500.png) |

**Lo que se ve en el EF desplegado:**

- **A la izquierda, dos botones:** la entrada (icono de flecha hacia una caja) y el modo (icono de embudo).
- **Detrás, en gris,** la **forma de onda de la señal que escucha**, en espejo arriba y abajo.
- **Delante, la forma de la respuesta,** también simétrica respecto a una línea central marcada «0». De izquierda a derecha:
  - un punto en el centro (el inicio);
  - una curva que sube (**attack**) hasta el punto de arriba;
  - un tramo plano;
  - una curva que baja (**release**) hasta el punto de la derecha, sobre la línea «0».
- **Lectura del dibujo:** cuanto más a la derecha el punto de attack, más lento el attack; cuanto más a la derecha el del release, más largo el release.

### 4.2 Cómo funciona por dentro (DSP habitual; propuesta, no medido)

Ver la primera fila del diagrama de §6.

1. **Elegir la entrada:** principal, sidechain o banda. En estéreo, lo normal es tomar el canal más fuerte (o la media), para que la modulación sea la misma en los dos canales.
2. **Rectificar:** quedarse con el tamaño de la señal y no con su signo (|x|).
   - **Pico:** reacciona a cada golpe; es lo que hace nuestro *Dynamics* de la saturación.
   - **RMS:** la media de energía en una ventana de unos ms; más parecido a «lo fuerte que suena».
3. **Pasar a dB:** el oído y la música trabajan en dB. Si el seguidor suaviza en dB, un mismo release dura lo mismo baje la señal desde −6 o desde −30 dB.
4. **Suavizar con attack y release:** un filtro de un polo con dos velocidades. Sube con el coeficiente del attack cuando la señal crece y baja con el del release cuando decrece; es el detector *smooth branching*. Por convención:
   - el attack es el tiempo en recorrer el 63 % de un salto hacia arriba;
   - el release es el tiempo en recorrer el 63 % de un salto hacia abajo.

   Nuestro compresor ya mide así.
5. **Escalar a 0…1:** por ejemplo, de −60 dB a 0 dB lineal en dB. El manual no dice dónde pone Saturn el 0 y el 1, y la captura solo marca el «0».
6. **Modo transitorio:** la forma estándar es restar **dos envolventes**, una rápida (attack y release cortos) y otra lenta, y quedarse con lo positivo.
   - Un golpe hace que la rápida suba antes que la lenta: sale un pico.
   - Un sonido sostenido hace que las dos acaben iguales: la salida vuelve a 0.
   - Es la idea de los *transient designers*. El manual describe exactamente ese comportamiento («solo ráfagas cortas»), pero no el algoritmo.

![Seguidor de envolvente: la misma señal con dos ajustes, y el modo transitorio](img/saturn-2-modulacion/seguidor-envolvente.svg)

**Cómo leer el gráfico (modelo propio):**

- **Arriba:** la señal de prueba. Cuatro golpes de distinta fuerza y un sonido sostenido a −20 dB.
- **En medio:** el **modo envolvente** con dos ajustes.
  - Con attack de 1 ms y release de 60 ms (cobre), el EF sigue cada golpe y cae entre golpes.
  - Con 25 ms y 400 ms (azul), da una curva lenta que casi no distingue los golpes: es un «volumen medio».
  - El sonido sostenido deja la salida **alta y quieta**.
- **Abajo:** el **modo transitorio**.
  - Solo hay picos en los golpes; el sonido sostenido da **0**.
  - Los golpes más fuertes dan picos más altos, porque la salida sigue dependiendo del nivel.

### 4.3 Para qué se usa

- **EF → drive:**
  - Cuanto más fuerte toca el instrumento, más satura, como el hardware analógico. Es el ejemplo de FabFilter Learn para Saturn 2.
  - En modo transitorio, satura **solo los golpes** (más pegada) o, invertido, **los limpia** («quitar el barro» que deja la saturación en las baterías).
- **EF invertido → nivel o mix:** baja algo cuando la señal sube (*ducking*). Ejemplo: el EF escucha el bombo por el sidechain y baja el nivel de la banda de graves del bajo.
- **EF de una banda → otra banda:** por ejemplo, el nivel de la banda de graves modula el drive de la de agudos, para que los agudos se ensucien con cada bombo.
- **EF → crossover:** el corte se mueve con la dinámica, una especie de filtro que «respira».

---

## 5. Generador de envolvente (EG)

### 5.1 Lo que dice FabFilter

Manual, pp. 20–21; ayuda en línea, [EG](https://www.fabfilter.com/help/saturn/using/eg):

- **Qué hace:** genera una envolvente ADSR clásica, que dice cómo cambia un valor con el tiempo. Se **dispara** con MIDI o cuando un audio supera un umbral.
- **Entrada de disparo:** entrada principal, sidechain externo, **una de las bandas** o **notas MIDI**.
- **Escuchar:** como en el EF, aparece con el sidechain o una banda como entrada.
- **Umbral** (*threshold*):
  - el nivel con el que se dispara;
  - lleva **alrededor un medidor circular** del nivel que llega, para ayudar a ajustarlo;
  - se **puede modular** (novedad de la v2);
  - se oculta con disparo MIDI.
- **Rango:**
  - **Normal:** de 0 a 1.
  - **«Sustain neutro»:** la salida es 0 mientras está en el sustain. El attack va de un valor negativo a uno positivo y el release vuelve a negativo, centrado en 0, «útil para modular».
- **Etapas** (se ajustan arrastrando los puntos del gráfico):
  - **Delay:** espera desde el disparo hasta que empieza el attack.
  - **Attack:** tiempo hasta llegar al máximo.
  - **Decay:** tiempo de bajada del máximo al nivel de sustain.
  - **Sustain:** un **nivel**, no un tiempo. Se mantiene mientras la nota esté pulsada o **mientras la entrada siga por encima del umbral**.
  - **Hold:** al soltar la nota (o **al bajar la entrada del umbral**), la salida **se queda en el sustain** este tiempo.
  - **Release:** después del hold, baja hasta 0.
- **Pendiente de cada curva:**
  - Attack, decay y release tienen un **punto en el centro** que se arrastra arriba o abajo para hacer la curva **lineal, logarítmica o exponencial**.
  - Se pasa de curvas «muy rápidas y agresivas» a «suaves» (novedad de la v2).
- **Trucos:**
  - Mayús para ajuste fino de los puntos.
  - Pedal de sustain (MIDI CC 64) → hold, por medio de una fuente MIDI.
- **Saturn 1:** el botón del EG **se ilumina por arriba mientras está disparado** (etapas attack, decay y sustain).

**Una diferencia con lo habitual:** en Saturn el **hold va después de soltar**, no entre el attack y el decay como en los «AHDSR» de muchos sintetizadores.

| EG desplegado | Su miniatura |
|---|---|
| ![EG desplegado: entrada, rango, umbral con su medidor y la envolvente con sus puntos](https://www.fabfilter.com/help_pages/saturn/images/eg@2x.jpg) | ![Miniatura del EG](https://www.fabfilter.com/help_pages/saturn/images/egbutton@2x.jpg) |

**Lo que se ve en el EG desplegado:**

- **A la izquierda:** dos botones (entrada y rango) y el mando **Threshold** con su anillo-medidor.
- **A la derecha, la envolvente** sobre una escala de 0 a 1, con puntos blancos grandes (los tiempos y niveles) y pequeños (las pendientes, en mitad de cada curva):
  - un punto abajo a la izquierda (el inicio; el delay lo desplaza);
  - la subida curvada del attack hasta el máximo;
  - la bajada del decay hasta el sustain;
  - un tramo plano con **tres puntos al nivel del sustain**;
  - una **línea vertical** en el último de esos tres puntos, que marca el **momento de soltar**;
  - la curva del release hasta 0.
- El manual no dice qué controla exactamente cada uno de los tres puntos del sustain. Lo más probable es: final del decay y nivel de sustain, el instante de soltar de la vista previa, y el final del hold.

### 5.2 Cómo funciona por dentro (DSP habitual; propuesta, no medido)

Ver la segunda fila del diagrama de §6.

- **Máquina de estados:** reposo → delay → attack → decay → sustain → (se suelta) hold → release → reposo. Avanza una muestra cada vez, o cada pocas muestras (tasa de control).
- **Disparo por audio:** es una **puerta**.
  - Un detector de nivel (como el del EF, con un attack muy corto) se compara con el umbral.
  - Al **subir** del umbral empieza el delay; al **bajar**, empieza el hold.
  - Hace falta **histéresis**: bajar unos dB por debajo del umbral para cerrar. Sin ella, una señal que ronda el umbral dispararía muchas veces seguidas.
  - El manual no habla de histéresis; es una propuesta nuestra.
- **Redisparo:** si llega un golpe nuevo mientras está en release (o en mitad de la subida), lo normal es **empezar el attack desde el valor actual**, no desde 0, para no dar un salto que se oiría como un clic. El manual tampoco lo dice.
- **Si la entrada baja del umbral antes del sustain** (un golpe corto): lo más simple es pasar a hold y release **desde el valor que tenga**, como en el gráfico. Otra opción es terminar primero el attack.
- **Pendientes:** una familia de curvas que, con pendiente 0, es la recta, y que se curva hacia un lado o el otro. Por ejemplo:
  - y = (e^(k·u) − 1) / (e^k − 1), donde u va de 0 a 1 en la etapa y k es la pendiente;
  - k = 0 da la recta;
  - k < 0 da una curva rápida al principio («log»);
  - k > 0 da una curva lenta al principio («exp»).

![Generador de envolvente disparado por audio](img/saturn-2-modulacion/generador-envolvente.svg)

**Cómo leer el gráfico (modelo propio):**

- **Arriba:**
  - el nivel de la entrada: una nota larga a −10 dB y luego un golpe corto a −4 dB;
  - el umbral (−24 dB) y la histéresis (3 dB por debajo).
- **En medio:** cuándo la entrada está «por encima del umbral».
- **Abajo, la salida del EG:**
  - **Nota larga:** delay, attack, decay y **sustain mientras dura la nota**; al acabar, hold en el sustain y release.
  - **Golpe corto:** llega durante el release, y el attack arranca desde donde estaba. El golpe baja del umbral **antes del sustain**, así que el hold y el release salen de ese valor.

![Pendientes de las curvas](img/saturn-2-modulacion/generador-curvas.svg)

![Los dos rangos del generador](img/saturn-2-modulacion/generador-rango.svg)

**El rango «sustain neutro»** es la misma envolvente desplazada para que el sustain quede en 0.

- **Ejemplo:** con el EG en el drive, el drive **se queda donde está el mando** durante el sustain. Solo sube en el golpe y baja por debajo del mando en el release y en reposo.
- **En reposo:** la salida es −sustain, así que el mando queda «un poco por debajo».

### 5.3 Para qué se usa

- **EG → drive con disparo por audio:** cada golpe recibe **la misma forma**, sea fuerte o flojo (el EF, en cambio, depende del nivel). Sirve para dar a cada golpe un ataque saturado de duración fija (el preset de la captura se llama «Fast EG»).
- **EG → nivel o mix de una banda:** un *transient shaper* artesanal por banda.
  - Un attack corto, decay corto y sustain bajo realzan el golpe.
  - Invertido, lo suavizan.
- **EG → crossover o tono:** un «barrido» cada vez que entra un golpe, como el filtro de un sintetizador.
- **EG disparado por el sidechain:** el bombo de otra pista mueve el drive de esta pista con una forma fija.
- **Con notas MIDI:** el piano roll de FL Studio dispara la envolvente. **P.Melodies hoy no recibe MIDI** (§7).

---

## 6. Diagrama de bloques (propio)

![Bloques del seguidor, del generador y de la ranura](img/saturn-2-modulacion/flujo-modulacion.svg)

**Las cuatro piezas:**

1. **Seguidor:** entrada → rectificar → dB → attack/release → (modo transitorio) → 0…1.
2. **Generador:** entrada → nivel → ¿supera el umbral? → etapas con sus pendientes → rango.
3. **Ranura:** encendida, nivel y signo.
4. **Destino:** mando + suma de ranuras → limitar → valor real → DSP.

**El último bloque es importante.** Hoy los parámetros de las bandas de P.Melodies se deslizan en **20 ms** para evitar chasquidos. Si la modulación pasara por ese deslizamiento, un EF con attack de 1 ms se convertiría en uno de 20 ms.

Por eso:

- la modulación se suma **después** del suavizado del mando;
- se aplica a **tasa de control**: cada pocas muestras, como ya hacemos con el *Dynamics*, cada 4 muestras.

---

## 7. Qué tiene ya P.Melodies y qué choca

| Pieza | Qué hay | Qué supone para la modulación |
|---|---|---|
| Detector del compresor (`CompressorDynamics`) | Picos o RMS; attack y release *smooth branching* en dB (63 %); máximo deslizante. | Base del EF y de la puerta del EG. |
| Sidechain externo | Bus estéreo que FL Studio detecta; se sobremuestrea con el audio. | Entrada «sidechain» del EF y del EG, ya disponible. |
| «Escuchar» del compresor | Un clic lo alterna; mantenerlo pulsado lo hace momentáneo. | El mismo patrón sirve para el *audition* del EF y del EG. |
| *Dynamics* de cada banda | Un EF fijo dentro de la banda: picos, 1 ms / 60 ms, drive ±12 dB. | Ya es un «EF → drive» integrado. Con EF de verdad, sigue como atajo rápido. |
| Suavizado de 20 ms y tasa de control de 4 muestras | En la banda de saturación. | La modulación entra después del suavizado (§6). |
| Hilo de audio sin reservas ni locks | Regla del proyecto. | Fuentes y ranuras **reservadas de antemano** (un máximo fijo); se activan, no se crean. |
| Estado y presets | El orden de la cadena ya se guarda como lista en el estado (§12). | Fuentes y ranuras se guardan igual, como lista en el estado. |
| **Sin MIDI** (`NEEDS_MIDI_INPUT FALSE`) | El plugin no recibe notas. | El EG **solo se dispara con audio**, salvo que P.P. quiera abrir la entrada MIDI (cambia cómo lo ve FL Studio; §13). |
| Ventana de 1000×512 | Ya no sobra altura. | La fila de fuentes y el editor desplegado necesitan sitio: decisión de interfaz (§10). |

---

## 8. Glosario

- **Envolvente:** la curva que describe cómo cambia algo con el tiempo, normalmente el volumen.
- **Seguidor de envolvente (EF):** mide la envolvente de un audio que ya existe.
- **Generador de envolvente (EG):** dibuja una envolvente propia cuando se le dispara.
- **ADSR:** attack, decay, sustain y release. Saturn añade delay al principio y hold al soltar.
- **Destino y fuente:** el parámetro que se mueve, y lo que lo mueve.
- **Ranura (*slot*):** una conexión fuente → destino, con su cantidad, su signo y su interruptor.
- **Unipolar y bipolar:** una señal de 0 a 1 empuja hacia un solo lado del mando; una de −1 a 1 empuja hacia los dos.
- **Rectificar:** quedarse con el tamaño de la onda y no con su signo.
- **Pico y RMS:** el máximo instantáneo, o la energía media en una ventana corta.
- **Filtro de un polo (*one-pole*):** el suavizado más simple. Cada muestra se acerca una fracción fija al valor nuevo. Su «constante de tiempo» es lo que tarda en recorrer el 63 % de un salto.
- **Histéresis:** usar un umbral para abrir y otro algo más bajo para cerrar, y así evitar disparos repetidos.
- **Detector de transitorios:** responde a cambios rápidos de nivel (golpes) e ignora los sonidos sostenidos. Se hace restando una envolvente lenta de una rápida.
- **Tasa de control:** recalcular la modulación cada pocas muestras en vez de en cada muestra. Ahorra CPU y no se oye si el intervalo es corto.
- **Chasquido o *zipper noise*:** el ruido de escalones que se oye cuando un parámetro salta de golpe en lugar de deslizarse.

---

## 9. Lo que no sabemos y cómo averiguarlo

**No consta en ninguna fuente pública:**

- **Rangos:**
  - de los tiempos del EF (attack, release) y del EG (delay, attack, decay, hold, release);
  - del umbral;
  - del nivel de las ranuras (si es de 0 a 100 % o de −100 a 100 %).
- **El detector del EF:** si mide picos o RMS, cómo trata el estéreo, qué nivel da 0 y cuál da 1, y si el modo transitorio usa los mismos attack y release.
- **El EG:**
  - qué pasa si la entrada baja del umbral durante el attack;
  - cómo se comporta al redispararse;
  - si tiene histéresis.
- **Cómo se suman** varias ranuras en un mismo destino, y si la modulación se suaviza.
- **El número máximo** de EF, EG y XLFO.

**Cómo averiguarlo sin copiar nada (regla 8: medir el comportamiento está permitido):**

1. **Capturas de P.P.** Al arrastrar un punto, Saturn 2 enseña el valor; la ayuda contextual explica cada control. Bastaría con:
   - el EF y el EG con sus puntos al mínimo y al máximo;
   - el umbral en sus extremos;
   - una ranura al mínimo y al máximo.
2. **Audio de prueba procesado por Saturn 2.** Yo preparo unos WAV: escalones de −30, −18 y −6 dBFS, ráfagas de tono, golpes sintéticos y un sonido sostenido. Te paso también los ajustes exactos: una banda con estilo limpio y el EF o el EG modulando su nivel al 100 %. Tú los procesas en FL Studio y me devuelves los WAV. Con eso mido:
   - los tiempos reales y su definición;
   - la escala de salida;
   - el modo transitorio;
   - la histéresis.
3. **Reseñas y foros** (opcional; aportan poco): permitir en el entorno de Claude Code `www.soundonsound.com`, `www.kvraudio.com`, `gearspace.com` y `www.sageaudio.com`.

---

## 10. Decisiones para P.Melodies (preguntas a P.P., con mi recomendación)

Se responden antes de programar (acuerdo 2). Las recomendaciones dan una primera versión acotada que luego se puede ampliar.

> **Respondidas el 2026-12-21.** P.P. eligió solo el EF y el EG, aprobó la maqueta (pantallas 08 de `docs/design/`) y aceptó las demás recomendaciones. Lo que manda está en la especificación, §12, fila «Saturación: modulación». Cambios respecto a lo de abajo: los nombres son «Seguidor n» y «Generador n», y renombrarlos no entra.

1. **Fuentes en esta fase.**
   - *Recomiendo:* **EF y EG**.
   - El XLFO, los XY/deslizadores y la fuente MIDI irían a §13, para más adelante.
2. **Cuántas.**
   - *Recomiendo:* hasta **4 EF y 4 EG** y hasta **32 ranuras**, reservados de antemano para el hilo de audio.
   - Saturn 2 tiene 50 ranuras, pero en una saturación de 6 bandas 32 sobran.
3. **Destinos.**
   - *Recomiendo:*
     - todos los parámetros continuos de las bandas: drive, mix, feedback, frec. FB, dynamics, nivel y los 4 tonos;
     - los **crossovers**;
     - el **nivel de otra ranura**.
   - Los parámetros de las propias fuentes (por ejemplo, el umbral del EG) quedarían para más adelante.
4. **Entradas del EF y del EG.**
   - *Recomiendo:* principal, **sidechain externo** (ya lo tenemos) y **cada banda**, todas con su botón de escuchar.
5. **El EF.**
   - *Recomiendo:*
     - attack y release en dB, picos con el canal más fuerte;
     - modo envolvente y modo **transitorio**;
     - salida de 0 a 1, con −60 dB → 0 y 0 dB → 1, a afinar con las medidas de §9.
6. **El EG.**
   - *Recomiendo:*
     - delay, attack, decay, sustain, hold (al soltar, como en Saturn) y release;
     - pendiente en attack, decay y release;
     - umbral con medidor y 3 dB de histéresis;
     - redisparo desde el valor actual;
     - rangos normal y «sustain neutro».
   - Sin MIDI.
7. **¿Abrir la entrada MIDI?** Sirve para disparar el EG desde el piano roll.
   - *Recomiendo:* **no en esta fase**; anotarlo en §13. Cambia cómo ve FL Studio el plugin y habría que probarlo aparte.
8. **Conectar.**
   - *Recomiendo:*
     - **arrastrar** el botón de la fuente hasta un mando, una banda (su drive o su nivel) o un crossover, como en Saturn;
     - además, **clic derecho en un mando → «Modular con…»**, que es más fácil de descubrir;
     - el panel de ranuras como en Saturn: nivel, +/−, interruptor y ×.
9. **Ver la modulación.**
   - *Recomiendo:*
     - **anillo** alrededor de los mandos, del color de la fuente;
     - **puntos indicadores** junto a los mandos modulados y en la pantalla de bandas;
     - movimiento en tiempo real de las líneas de nivel y de los crossovers.
   - Sin la «nube» de flujo: es decorativa y cuesta espacio y CPU.
10. **Dónde va en la ventana** (con 512 px de alto, es la decisión más delicada).
    - *Recomiendo:*
      - una **fila de fuentes en miniatura** al pie de la página de saturación, donde hoy está el texto de ayuda;
      - la pantalla de bandas, unos 30 px más baja;
      - al hacer clic en una fuente, su **editor flotante** encima de la pantalla de bandas, como el mini panel.
    - **Antes de programar te enseño una maqueta** (captura) para que la apruebes.
11. **Automatización en FL Studio.**
    - *Recomiendo:* los ajustes de las fuentes y las ranuras se guardan con el proyecto y los presets, pero **no como parámetros automatizables** en esta fase.
    - Así la lista de FL no se llena con cientos de parámetros.
    - Si quieres automatizar alguno (por ejemplo, el nivel de una ranura), lo hacemos con un número fijo de «macros».
12. **Colores y nombres.**
    - *Recomiendo:* colores propios de P.Melodies (sin copiar los de Saturn).
    - Nombres «Seguidor 1» y «Envolvente 1», renombrables con doble clic.

---

## 11. Enlaces

- FabFilter, [manual de Saturn 2 (PDF)](https://www.fabfilter.com/downloads/pdf/help/ffsaturn2-manual.pdf) y [ayuda en línea](https://www.fabfilter.com/help/saturn).
- FabFilter, [página de Saturn 2](https://www.fabfilter.com/products/saturn-2-multiband-distortion-saturation-plug-in).
- FabFilter Learn, [Modulation: Envelopes](https://www.fabfilter.com/learn/synthesis-and-sound-design/modulation-envelopes/) y [Basic compressor controls](https://www.fabfilter.com/learn/compression/basic-compressor-controls/) (attack y release de un detector).
- Manuales con el mismo sistema de modulación: [Twin 3](https://www.fabfilter.com/downloads/pdf/help/fftwin3-manual.pdf), [Volcano 3](https://www.fabfilter.com/downloads/pdf/help/ffvolcano3-manual.pdf), [Timeless 3](https://www.fabfilter.com/downloads/pdf/help/fftimeless3-manual.pdf) y [Saturn 1](https://www.fabfilter.com/downloads/pdf/help/ffsaturn-manual.pdf).
- Detectores de nivel (attack y release, picos y RMS, *smooth branching*): D. Giannoulis, M. Massberg y J. D. Reiss, «Digital Dynamic Range Compressor Design — A Tutorial and Analysis», *Journal of the Audio Engineering Society* 60(6), 2012. Ya citado en `docs/dsp/` para el compresor.
- Nuestro resumen de Volcano 3, que comparte el sistema: [`volcano-3.md`](volcano-3.md).
