# Prototipos de Validación Tecnológica — Fase 1 (P1–P4)

Este directorio contiene los prototipos independientes de la **Fase 1** para validar renderizado (`P1`), entrada de stylus en Windows (`P2`), motor de pincel propio (`P3`) y formato incremental `.canvas` (`P4`), además de la estructura preparatoria para Android (`android_input_prep`).

> **Importante:** Estos prototipos son herramientas experimentales aisladas.

## Contenido

- `scripts/collect_windows_hw.ps1`: Identifica automáticamente hardware Windows 11 y tableta **UGEE 1600**.
- `p1_render_bench/`: Prototipo **P1** (Qt 6 + QRhi: `QQuickRhiItem` vs `QSGRenderNode`, `RGBA8` vs `RGBA16F`, subidas parciales de *tiles* de 256×256).
- `p2_stylus_probe/`: Prototipo **P2** (`WM_POINTER` con muestras históricas, capacidades reales sin `0.0` falsos, latencia interna).
- `p3_brush_bench/`: Prototipo **P3** (motor C++20 propio con 4 familias estándar sobre *tiles* 256×256 en `QSGRenderNode`, rotación/zoom/paneo y cola nativa deduplicada).
- `p4_canvas_bench/`: Prototipo **P4** (formato `.canvas` en SQLite 3.55.0 WAL + LZ4 1.10.0, caché LRU acotada, exportación atómica `VACUUM INTO`, comparativa 256 vs 512 y 10 cierres abruptos reales).
- `android_input_prep/`: Estructura preparatoria de código Kotlin + JNI para captura de `MotionEvent` histórico en Android (**no compilado ni validado** por ausencia de tablet Android con stylus).

## Orden de ejecución en Windows 11

1. Conectar la tableta **UGEE 1600** con su controlador instalado.
2. `0_comprobar_instalacion.bat` (comprobación rápida de Qt y compilador).
3. `2_compilar_y_ejecutar_p1.bat`, `3_compilar_y_ejecutar_p2.bat` y `4_compilar_y_ejecutar_p3.bat` (ya validados en Intel Iris Xe + UGEE 1600).
4. `5_compilar_y_ejecutar_p4.bat` para ejecutar el **Prototipo P4** y generar `prototypes/results/p4_summary.json` + `p4_suite.csv`.

