# Arquitectura de P.Melodies

Estado: **Fase 4** (distorsión). Los cuatro módulos procesan el audio con su latencia y su oversampling definitivos: el EQ (fase 1), el compresor (fase 2), la saturación (fase 3) y la distorsión (fase 4).

## Organización del código

```
src/
  PluginProcessor.*      AudioProcessor de JUCE: buses, parámetros, estado guardado
  PluginEditor.*         Ventana del plugin
  core/                  Motor de audio independiente de JUCE AudioProcessor
    Module.h               Interfaz común de los módulos
    ModuleBase.*           Latencia constante, bypass sin clics, oversampling
    ModuleChain.*          Cadena reordenable con fundido cruzado
    ChainOrder.*           Orden de la cadena: lista de módulos ↔ texto del estado y palabra atómica
    AudioEngine.*          Recorrido completo de la señal (sección global incluida)
    Parameters.*           IDs, rangos y lectura sin bloqueos de los parámetros
    ModuleParameters.h     Instantánea de los ajustes de cada módulo (EQ, compresor, saturación y distorsión)
    SatModulationStore.*   Modulación de la saturación en el estado, y su paso al hilo de audio
  dsp/                   Piezas DSP reutilizables (retardo, clipper, medidores…)
    AnalyzerTap.h          Muestras de un módulo hacia el analizador de la interfaz
    TripleBuffer.h         Un valor de un hilo a otro sin locks: siempre el último completo
    eq/                    Diseño de filtros del EQ, cascada SVF y carácter (docs/dsp/eq.md)
    comp/                  Curva, detector y estilos del compresor, y sus medidores (docs/dsp/compresor.md)
    sat/                   Crossovers, curvas de saturación y estilos (docs/dsp/saturacion.md)
    mod/                   Fuentes de modulación: seguidor y generador de envolvente (saturacion.md §13)
    dist/                  Curvas de la distorsión, retención de muestras y datos de su forma de onda (docs/dsp/distorsion.md)
  modules/               Implementación de cada módulo
    eq/                    EQ: bandas con suavizado, solo, carácter (fase 1)
    comp/                  Compresor: sidechain y su EQ, lookahead, mix, escuchar (fase 2)
    sat/                   Saturación: bandas con drive, dynamics, feedback y tono; solo; modulación (fase 3)
    dist/                  Distorsión: seis modos, filtros previos, tono, mix y salida, espera bit a bit (fase 4)
    PlaceholderModules.h   Fábrica de módulos (el marcador de la fase 0 queda para módulos futuros)
  ui/                    Interfaz: tema, componentes y paneles
    eq/                    Página del EQ: gráfica, mini panel de la banda, editor de banda y analizador
    comp/                  Página del compresor: gráfico de niveles, curva y EQ del sidechain
    sat/                   Página de la saturación: pantalla de bandas, rejilla de estilos, editor de banda y modulación (fila de fuentes, editores, conexiones arrastrando o con clic derecho, ranuras)
    dist/                  Página de la distorsión: tarjetas de modo, curva de transferencia y forma de onda
tests/                   Tests Catch2 (se ejecutan en local y en CI)
```

`AudioEngine` no depende de `juce::AudioProcessor`, así que los tests lo usan directamente con módulos de prueba. El procesador solo traduce los parámetros a una instantánea (`EngineParameters`) en cada bloque.

**Ajustes de cada módulo:** la instantánea incluye `ModuleParameters`, con una parte por módulo. La cadena la entrega a los módulos de sus dos juegos (`ModuleBase::setParameters`) y cada uno lee la suya. Así el juego de reserva está listo cuando empieza un reordenado.

## Recorrido de la señal

```
entrada ─► ganancia IN ─► medidor IN ─┬─► cadena (4 módulos) ─────────────── procesada ─┐
                                      └─► retardo (latencia de la cadena) ── seca ──────┴─► mix
mix ─► ganancia OUT ─► comparar a igual volumen ─► clipper de seguridad ─► bypass del host ─► medidor OUT ─► salida
```

- La señal **original** (antes de la ganancia de entrada, retrasada por la latencia) alimenta la comparación a igual volumen y el bypass del host.
- Todas las ganancias se suavizan durante 20 ms. Todos los interruptores (comparar, clipper, bypass) hacen un fundido de 20 ms.

## Latencia

La latencia que se comunica a FL Studio es **constante**, y la máxima posible (decisión §12 de la especificación):

1. Cada módulo declara `latencia = latencia propia máxima (p. ej. lookahead) + latencia del oversampling a 16x`.
2. Su ruta procesada se rellena con un retardo hasta esa latencia, con el factor de oversampling que esté usando.
3. Su ruta seca (para el bypass) se retrasa exactamente esa latencia.
4. La cadena suma las latencias de los módulos, que no dependen del orden. La ruta seca del mix global se retrasa esa suma.

La latencia de cada factor de oversampling se lleva a un número **entero** de muestras con un pequeño retardo a la frecuencia interna más alta. Así todas las alineaciones son retardos enteros exactos, y el test de impulso lo comprueba muestra a muestra.

El EQ no tiene latencia (v1, sin oversampling) y los otros tres módulos reservan la del oversampling a 16x. Desde la fase 2, el compresor suma además los 20 ms de su lookahead máximo, aunque el lookahead esté a 0. La saturación (fase 3) no añade latencia propia: sus crossovers son de fase mínima. El total es de unos 24,2 ms a 48 kHz, y no cambia al mover ningún control.

## Módulos: estados del procesado

`ModuleBase` decide en cada bloque si la ruta procesada debe sonar:

- **Apagado o neutro** (los ajustes actuales no cambian nada): la ruta procesada no se calcula y la salida es la entrada retrasada, idéntica bit a bit. Así un preset neutro no altera el audio y no gasta CPU.
- **En espera** (desde el cierre de la fase 2): el módulo solo actúa en momentos raros y ahora no viene ninguno (el compresor a 0 dB mientras nada se acerca a 0 dBFS, `isCoreIdle`). La ruta procesada se sigue calculando, para ver venir lo siguiente, pero la salida es la entrada retrasada, idéntica bit a bit. Si el núcleo deja de estar en espera, la ruta procesada entra desde el principio de ese bloque con un fundido de 1 ms; como sigue caliente, sin *pre-roll*. Para volver a la espera hay un fundido de 10 ms.
- **Encender:** se reinician los filtros, se procesa en silencio durante un *pre-roll* que los rellena y después hay un fundido de entrada de 10 ms.
- **Apagar:** fundido de salida de 10 ms hasta la ruta seca alineada.
- **Cambiar el factor de oversampling:** fundido de salida, cambio, *pre-roll* y fundido de entrada, todo sin clics.
- **Reconstruir el núcleo** (desde la fase 3, `needsCoreRestart`): la saturación lo pide cuando cambian el número de bandas o la pendiente de un crossover en uso, porque cambia la estructura de sus filtros. Sigue la misma secuencia que un cambio de oversampling.

**Sidechain:** un módulo que lee el sidechain externo (el compresor; la saturación, para sus fuentes de modulación) lo recibe a su frecuencia de oversampling. `ModuleBase` lo sobremuestrea con los mismos filtros que el audio, así que las dos señales llegan alineadas. Un módulo puede decir en cada bloque que ahora no lo necesita (`wantsSidechain`), y entonces no se sobremuestrea: la saturación solo lo pide si alguna fuente escucha el sidechain.

**Medidores:** al final de cada bloque, el módulo del juego que se oye recibe su entrada alineada, su salida, el sidechain y si la ruta procesada se oye en ese bloque (`ModuleBase::observe`). El compresor los usa para su gráfico de niveles: un punto cada 5 ms por la cola sin bloqueos de la fase 0, más la reducción actual en un atómico.

## Reordenado sin clics

`ModuleChain` tiene dos juegos completos de módulos. Al cambiar el orden:

1. El juego de reserva copia el estado del activo (retardos, envolventes, filtros propios), sin reservar memoria.
2. Procesa el nuevo orden en silencio durante un *pre-roll* (2 × latencia + 64 muestras) que rellena los filtros de oversampling.
3. La salida hace un fundido cruzado lineal de 20 ms del orden antiguo al nuevo. Las dos señales están alineadas y correlacionadas, así que un fundido de ganancia constante no cambia el nivel.

Las peticiones que llegan durante el *pre-roll* reinician el cambio con el orden más reciente. Las que llegan durante el fundido esperan a que termine.

## Hilos

- **Audio:** `processBlock` → `AudioEngine::process`. Sin reservas de memoria, locks, I/O ni logs; hay un test que cuenta las reservas. Los bloques más grandes que el tamaño preparado se dividen internamente.
- **Interfaz:** lee los medidores con atómicos en un temporizador a 30 Hz. Los cambios de parámetros van por los adjuntos de JUCE (`ParameterAttachment`), que agrupan cada arrastre en un gesto.
- **Audio → interfaz con más datos** (muestras para el analizador, historiales de nivel de las pantallas de los módulos): `dsp::LockFreeFifo`, una cola de un productor y un consumidor sin bloqueos ni reservas de memoria. Si está llena, el audio escribe lo que cabe y sigue: nunca espera a la interfaz.
- **Analizador del EQ:** `dsp::AnalyzerTap` mete en esa cola la mezcla mono de la entrada (Pre) o la salida (Post) del EQ. Solo empuja el juego de módulos que se oye, así que durante un reordenado la cola sigue teniendo un único productor. La interfaz calcula la FFT a 30 Hz (`ui::SpectrumAnalyser`).
- **Espectro de la saturación:** otro `dsp::AnalyzerTap`, siempre en la salida del módulo, alimenta el espectro tenue del fondo de su pantalla.
- **Estado de la interfaz que no es parámetro** (módulo abierto, analizador y escala del EQ en dB: 6, 12 o 30): propiedades del `ValueTree` del estado; se guardan con el proyecto. El solo de banda del EQ es un atómico del procesador y no se guarda; el de la saturación también, como máscara de bits (varias bandas a la vez), y se quita al cerrar la ventana. El solo mantenido del mini panel (`EqGraph::beginSolo/endSolo`) devuelve al soltar el solo que hubiera antes.
- **Teclado:** solo la gráfica del EQ y la pantalla de bandas de la saturación toman el foco (para Supr y Esc); los botones del mini panel no lo toman, para que la barra espaciadora siga llegando a FL Studio.
- **Estado:** XML con número de versión (`stateVersion`, ahora 3). `migrateState()` completa los parámetros que falten con su valor por defecto y migra los formatos antiguos:
  - versión 1 → 2: el orden de la cadena pasa del parámetro `chainOrder` a la propiedad `chainOrder`;
  - versión 3: añade la modulación de la saturación (un estado anterior se carga sin ella).

  Además de los parámetros, el estado guarda el orden de la cadena (lista de módulos, §12), el módulo seleccionado y la modulación de la saturación.
- **Modulación de la saturación** (fase 3): no son parámetros, sino un hijo `SatModulation` del árbol del estado (`SatModulationStore`).
  - La interfaz la edita en el hilo de mensajes.
  - Cada cambio, también un proyecto cargado por el host, se convierte en una estructura fija y llega al audio por un `dsp::TripleBuffer`, sin locks ni reservas.
  - De vuelta, el juego de módulos que se oye publica en atómicos (`sat::mod::Monitor`) el valor de cada fuente, su historia y dónde está cada destino modulado. La interfaz los lee a 30 Hz.
  - «Escuchar» (qué fuente se oye) es un atómico del procesador, como el solo: no se guarda.

## Sonido, deshacer y rehacer (fase 5)

- Un **sonido** (`core/SoundState`) es lo que guarda un preset y cada ranura A/B: todos los parámetros de los módulos, entrada, salida y mix global, el orden de la cadena y la modulación de la saturación. No incluye la calidad global, el clipper ni su techo ni el bypass del plugin (son del proyecto), ni el estado de la interfaz. Se guarda como XML legible con valores reales (`<Param id="compThreshold" value="-24"/>`); al aplicarlo, lo que falta vuelve a su valor por defecto, lo que se sale del rango se recorta y lo desconocido se ignora.
- **Deshacer** (`core/UndoHistory`, una por instancia, en el procesador): hasta 100 pasos; no se guarda con el proyecto y se vacía al cargar uno. Un paso es todo lo que pasa entre pulsar y soltar el ratón (un arrastre, un clic que crea una banda y toca varios parámetros), un valor escrito, un reordenado, una edición de la modulación, una carga de preset o una copia A→B. Solo se comparan los parámetros que la interfaz ha tocado con un gesto, así que la automatización del host nunca se graba ni se deshace. Cada paso guarda solo lo que cambió (valor anterior y nuevo).
- **Tarjetas de información** (`ui/layout/InfoCard`, `ui/ModuleHelp`): el texto de cada módulo sale de la sección «Descripción para el usuario» de su documento de `docs/dsp/`. `tools/module_help.py` lo convierte en `ModuleHelp.cpp` (con los acentos escapados, porque MSVC no lee los fuentes como UTF-8) y el test «Module help cards match docs/dsp» falla si los dos se separan.
- **Presets** (`presets/`): un archivo `.pmpreset` es XML legible con `formatVersion`, nombre, categoría y el sonido. Los de usuario van en `Documentos/P.Melodies/Presets`, uno por archivo; los 17 de fábrica están en el código (`FactoryPresets.cpp`, solo lo que difiere de los valores por defecto) y no se pueden sobrescribir: guardar con su nombre crea una copia del usuario. El preset actual (clave, nombre y categoría) se guarda con el proyecto; el asterisco sale comparando el sonido actual con el que cargó el preset. Los favoritos son una preferencia común a todas las instancias.
- **A/B:** la ranura activa es el estado vivo del plugin; la otra se guarda como un sonido dentro del estado (`ABSlots`, con `activeSlot`), así que las dos viajan con el proyecto y al reabrir está activa la última usada. Mientras la otra no se ha tocado nunca, es una copia de la activa. Cambiar de ranura no es un paso de deshacer; copiar la activa en la otra sí. Un paso recuerda en qué ranura se hizo y deshacerlo vuelve a esa ranura.

## Interfaz

- `ui::Theme` contiene todos los colores, fuentes y medidas. Ningún componente tiene colores fijos: los lee del tema a través de `ui::LookAndFeel`, así que el tema se puede cambiar en caliente. Hay cuatro (fase 5): Oscuro (por defecto), Claro, Neón y Vintage. Los paneles que guardan un color de acento lo vuelven a leer en `lookAndFeelChanged()`, y un componente que aún no está dentro de la ventana usa el tema elegido por el usuario.
- `ui::Preferences` guarda las preferencias del usuario, comunes a todas las instancias y fuera del proyecto: tema, tamaño de ventana (75, 100, 125 o 150 % de 1000 × 512) y tooltips. Es un XML en la carpeta de datos de aplicación (`P.Melodies/preferences.xml`) que se escribe en cada cambio; al cambiar el tema en una ventana, las demás ventanas abiertas cambian a la vez. Los tests usan un archivo temporal.
- El editor coloca toda la interfaz en un componente raíz de 1000 × 512 y lo escala entero con una transformación: el diseño no cambia con el tamaño de ventana. Las burbujas de valor de los mandos se añaden a esa raíz (propiedad `pmOverlayHost`) para escalar con ella.
- Fuentes embebidas: Inter (interfaz), JetBrains Mono (valores) y Space Grotesk (títulos). Sus licencias están en `licenses/`.

## Tests y CI

- `tests/` usa Catch2. Los tests de interfaz llaman a las mismas funciones que los gestos del ratón, así que se ejecutan sin pantalla.
- `tests/Measurement.h` reúne las herramientas de medida para los tests de los módulos: respuesta en frecuencia exacta a partir de la respuesta al impulso, ajuste de seno, armónicos y aliasing, tiempos de respuesta y detector de clics. Cada herramienta se comprueba con señales de resultado conocido (`MeasurementTests.cpp`); los métodos están en `docs/dsp/README.md`.
- La etiqueta `[.snapshot]` genera capturas PNG si se define `PM_SNAPSHOT_DIR`.
- La etiqueta `[.cpu]` mide el uso de CPU de una instancia (48 kHz, bloques de 512): el plugin con los ajustes por defecto, con el EQ a plena carga (8 bandas, dos cortes de 96 dB/oct y Warm; también con todas las frecuencias automatizadas), el compresor en varios estilos, la saturación con 1, 3 y 6 bandas (también con todo modulado), y cuatro módulos activos con oversampling a 2x, 8x y 16x. Por ahora solo informa; en la fase 6 se compara con el presupuesto.
- GitHub Actions:
  - **Windows:** build Release con Ninja y MSVC, tests, uso de CPU (tabla en el resumen de la ejecución), pluginval al nivel 10 y el `.vst3` como artefacto. Además genera el instalador (`installer/PMelodies.iss`, Inno Setup) y lo prueba en el propio runner con `installer/test-installer.ps1`: instalación silenciosa, ficheros idénticos al build, reinstalación encima y desinstalación limpia.
  - **Linux:** build y tests.
  - **Caché de compilación:** los dos jobs guardan ccache entre ejecuciones, así que cada push solo recompila lo que ha cambiado (JUCE y Catch2 salen de la caché). Linux guarda también los paquetes `.deb`. Un push nuevo a la misma rama cancela la ejecución anterior.
  - Cada tag `v*` publica una release.
