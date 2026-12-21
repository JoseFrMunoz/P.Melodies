# Referencias visuales de P.Melodies

Diseño base de la interfaz (v1). La funcionalidad, los controles y las interacciones son obligatorios. Los colores son los de la paleta de marca **«Obsidiana y oro»** (decidida el 2026-11-07, especificación §12); el resto del estilo visual es provisional.

| Pantalla | PNG | HTML |
|---|---|---|
| Vista general + EQ | `png/01-vista-general-eq.png` | `html/01-vista-general-eq.html` |
| Compresor | `png/02-compresor.png` | `html/02-compresor.html` |
| Saturación multibanda | `png/03-saturacion-multibanda.png` | `html/03-saturacion-multibanda.html` |
| Saturación con el menú de estilos abierto | `png/03b-saturacion-menu-estilos-abierto.png` | `html/03b-saturacion-menu-estilos-abierto.html` |
| Distorsión | `png/04-distorsion.png` | `html/04-distorsion.html` |
| Presets y ajustes | `png/05-presets-y-ajustes.png` | `html/05-presets-y-ajustes.html` |
| Componentes e interacciones | `png/06-componentes-e-interacciones.png` | `html/06-componentes-e-interacciones.html` |
| Plantillas de aspecto | `png/07-plantillas-de-aspecto.png` | `html/07-plantillas-de-aspecto.html` |
| Modulación 1 · Por defecto: ninguna modulación | `png/08-modulacion-01-ninguna.png` | `html/08-saturacion-modulacion.html` |
| Modulación 2 · Añadir: se elige cuál | `png/08-modulacion-02-anadir.png` | `html/08-saturacion-modulacion.html` |
| Modulación 3 · Recién añadida | `png/08-modulacion-03-recien-anadida.png` | `html/08-saturacion-modulacion.html` |
| Modulación 4 · Con modulaciones conectadas | `png/08-modulacion-04-conectadas.png` | `html/08-saturacion-modulacion.html` |
| Modulación 5 · Seguidor de envolvente abierto | `png/08-modulacion-05-seguidor.png` | `html/08-saturacion-modulacion.html` |
| Modulación 6 · Generador de envolvente abierto | `png/08-modulacion-06-generador.png` | `html/08-saturacion-modulacion.html` |
| Modulación 7 · Conectar arrastrando | `png/08-modulacion-07-conectar-arrastrando.png` | `html/08-saturacion-modulacion.html` |
| Modulación 8 · Ranuras de un mando | `png/08-modulacion-08-ranuras.png` | `html/08-saturacion-modulacion.html` |
| Modulación 9 · Clic derecho en un mando | `png/08-modulacion-09-clic-derecho.png` | `html/08-saturacion-modulacion.html` |
| Modulación 10 · Añadir otra | `png/08-modulacion-10-anadir-otra.png` | `html/08-saturacion-modulacion.html` |

- Las capturas están a 2x (2000×1280) de una ventana base de 1000×640 px.
- Los HTML son estáticos: ábrelos en un navegador o léelos para sacar colores, tamaños y tipografías exactos. Cargan las fuentes desde Google Fonts.
- Los valores que aparecen (400 Hz, −18 dB…) son de ejemplo.
- La pantalla 07 muestra el tema Oscuro con la paleta de marca. Claro, Neón y Vintage conservan sus colores anteriores hasta la fase 5.
- Los PNG se generan desde los HTML con Chromium (Playwright), a 2x, con las fuentes de `assets/fonts/`.
- **Pantalla 06, fila «Arrastrando»:** la línea de destino se sustituyó el 2026-11-11 por el reordenado en vivo (especificación §8.1 y §12). Al arrastrar, los demás módulos se apartan deslizándose, un hueco punteado en oro marca dónde quedará el módulo y, al soltar, se desliza a ese hueco. La pantalla conserva la línea; manda la especificación.
- **Pantallas 08, modulación de la saturación** (maqueta aprobada por P.P. el 2026-12-21, especificación §12, fila «Saturación: modulación»):
  - Están dibujadas sobre una captura real de la página de saturación con la ventana de 1000×512 (`html/08-modulacion-base.png`), así que las capturas son de 2000×1024.
  - La captura base tiene la pantalla de bandas ya reducida a 162 px, como pide la maqueta.
  - El HTML dibuja las diez pantallas en una sola página y carga las fuentes de `assets/fonts/`.
  - Manda el comportamiento descrito en la especificación; los valores de ejemplo (frecuencias, tiempos, cantidades) no cuentan.
