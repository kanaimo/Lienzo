# Preparación Android (Sin validación física)

**Estado actual:** Estructura preparatoria redactada. **No compilada con Android NDK ni probada en tablet Android con stylus activo.**

> Nota: El teléfono Motorola (Android 17) disponible actualmente no cuenta con confirmación de stylus activo ni sustituye a una tablet Android con digitalizador real, por lo que **todas las métricas de entrada Android permanecen en estado `Requiere hardware Android`**.

## Procedimiento futuro cuando exista tablet Android con stylus real

1. Compilar `p2_stylus_probe` para Android (`arm64-v8a`) usando Qt 6.8 para Android + NDK.
2. Registrar en una misma sesión de prueba (trazos rápidos circulares y en zigzag):
   - **Modo A (`Android_Qt`):** Eventos recibidos directamente por `QtStylusProbeItem` vía `QTabletEvent`/`QPointerEvent`.
   - **Modo B (`Android_JNI_MotionEvent`):** Eventos capturados por `AndroidStylusCaptureView.kt` desempaquetando `getHistorySize()` / `getHistorical*()` y enviados por `AndroidJniBridge.cpp`.
3. Comparar en el CSV/JSON generado:
   - Muestras totales y muestras históricas recuperadas (`historical_samples`).
   - Frecuencia efectiva (Hz) frente a la frecuencia del digitalizador.
   - Comportamiento real de `AXIS_TILT`, `AXIS_ORIENTATION`, `AXIS_DISTANCE` y eventos `ACTION_HOVER_ENTER`/`EXIT`.
   - Rechazo de palma cuando un dedo toca la pantalla simultáneamente (`TOOL_TYPE_FINGER` vs `TOOL_TYPE_STYLUS`).
   - Diferencia de coordenadas por `devicePixelRatio` (píxeles físicos Android vs píxeles lógicos QML).

## Capacidades que deberán verificarse obligatoriamente en hardware Android real
- Presión (`AXIS_PRESSURE`) y resolución real de niveles.
- Inclinación (`AXIS_TILT`) y orientación (`AXIS_ORIENTATION`).
- Proximidad / hover (`ACTION_HOVER_*` y `AXIS_DISTANCE`).
- Botones laterales del lápiz (`BUTTON_STYLUS_PRIMARY` / `SECONDARY`) y extremo borrador (`TOOL_TYPE_ERASER`).
- Latencia de presentación normal vs necesidad de `androidx.graphics.lowlatency` (*front-buffer rendering*).
