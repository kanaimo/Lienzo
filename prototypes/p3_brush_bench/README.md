# Prototipo P3 — Motor de Pincel Propio + QSGRenderNode + 400 Hz WM_POINTER

Prototipo funcional de la **Fase 1** que integra:
- **Núcleo C++20 propio (clean-room, sin código GPL)**:
  - 4 familias estándar de dibujo: **Entintado**, **Lápiz texturizado 2B**, **Aerógrafo**, **Mezcla (Smudge)**.
  - Separación **Opacidad vs Flujo** por trazo mediante buffer temporal disperso por tile.
  - Puntas procedurales y puntas **bitmap 64×64** precalculadas (grafito y cerda) + **grano de papel en espacio de documento**.
  - Acumulador sub-píxel de espaciado + suavizado exponencial de velocidad.
  - Regla de ejes seguros: cualquier eje no disponible en hardware permanece `std::nullopt` (nunca `0.0` silencioso).
- **Renderizado (`QSGRenderNode` + `RGBA8`)**:
  - Superficie de **2048×1280 px** dividida en **8×5 tiles de 256×256 px** (~10 MB RAM/VRAM).
  - Subida GPU únicamente de las regiones sucias (`DirtyRect`) tocadas por cada paso del trazo.
  - Soporte de **paneo, zoom y rotación del lienzo**.
- **Entrada nativa Windows (`WM_POINTER` + `GetPointerPenInfoHistory`)**:
  - Lee muestras históricas a **~400 Hz** en la tableta **UGEE 1600** sin bloquear la UI de QML.

## Qué probar

1. Ejecuta `4_compilar_y_ejecutar_p3.bat` desde la carpeta raíz `prototypes`.
2. Al abrirse la ventana, la suite determinista automática de 7 pruebas ya habrá generado resultados base.
3. Prueba cada uno de los 4 botones superiores con tu lápiz **UGEE 1600**:
   - **Entintado**: trazos rápidos y lentos variando presión.
   - **Lápiz 2B**: trazos suaves y fuertes para comprobar grano de papel y punta bitmap.
   - **Aerógrafo**: veladuras suaves y control de flujo vs opacidad.
   - **Mezcla**: pinta sobre las franjas de colores de la derecha (o pulsa **Franjas**) para arrastrar y fundir pigmento.
4. Mueve el deslizador de **Rot** (rotación) o haz zoom con la rueda del ratón y dibuja encima para verificar que el trazo coincide bajo la punta del lápiz.
5. Pulsa **Exportar P3** (o cierra la ventana) y revisa `prototypes/results/p3_summary.json` y `p3_suite.csv`.
