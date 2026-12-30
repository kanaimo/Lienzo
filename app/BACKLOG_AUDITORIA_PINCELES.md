# Backlog de tareas — Auditoría del motor de pinceles de **Lienzo**

> **Estado**: En pausa por prioridad de otra tarea.  
> **Referencia completa**: `app/AUDITORIA_MOTOR_PINCELES.md`  
> **Nota**: Al retomar estas tareas, revisar y responder primero el **Cuestionario de decisiones pendientes** al final de este documento antes de modificar código.

---

## Cuestionario de decisiones pendientes (preguntar al retomar)

1. **Separación Pincel vs Pigmento (`opacity`, `flow`, `color`)**  
   Al cambiar de pincel, ¿confirmas que `opacity` y `flow` **no** se sobrescriban (salvo perfil explícito) y pasen a vivir en `PaintState`?
2. **Precisión de lienzo**  
   ¿Mantener capas en `RGBA8` y usar un **buffer de acumulación `float`/lineal solo durante el trazo**, o pasar el almacenamiento completo de capas a **16 bits (`RGBA16` / `RGBA16F`)** (2×–4× más RAM)?
3. **Compatibilidad de presets guardados**  
   Al corregir `tpbd > 256 px`, el suelo `0.45f` de textura, el papel `FineBristol` fantasma y `Dual Brush`, los trazos `.tpl` existentes cambiarán (más fieles a Photoshop). ¿Validamos el cambio directo o mantenemos un modo legado temporal?
4. **Rango de tamaño y memoria**  
   ¿Cuál es el diámetro máximo objetivo (`512 px`, `1000 px`, `2000 px`) y la resolución máxima de puntas/patrones importados (`1024 px` o `2048 px`) pensando en bajo consumo y futuro Android?
5. **Prioridad de formatos externos**  
   Además de `.tpl` (`8BTP`), ¿qué formato priorizar en segundo lugar (`.abr` v6+, `.kpp`/`.bundle`, `.myb` o `.gbr`/`.gih`)?
6. **Alcance de mezcla avanzada y modos de capa**  
   ¿Incluir modos de mezcla estándar de capa (`Screen`, `Overlay`, `Soft Light`, `Color Dodge`, `Darken`, etc.) y `Color Dynamics` en esta tanda, o cerrar primero la fidelidad monocroma de pinceles secos/texturizados (tiza/carbón/tinta)?

---

## Fase 1 — Corrección de bugs críticos y fidelidad inmediata

- [ ] **Puntas `.tpl` sin truncar a 256 px**: elevar `maxDim` en `parseAbrSampBlock` (`app/modules/brush/BrushImporter.cpp:576`) según el límite acordado.
- [ ] **Eliminar suelo forzado de textura `0.45f`**: quitar `std::max(ownStr, 0.45f)` en `BrushEngine::sampleIntrinsicBrushGrain` (`app/modules/brush/BrushEngine.cpp:821`).
- [ ] **Eliminar papel `FineBristol` fantasma**: no sustituir `PaperSurfaceType::None` en `BrushEngine::sampleGrainAtDoc` (`app/modules/brush/BrushEngine.cpp:846`).
- [ ] **Corregir persistencia `user_presets.json`**: serializar/deserializar `tiltToSize`, `velocityToSize` y `seed` en `presetToJson`/`presetFromJson` (`app/modules/render/CanvasViewportItem.cpp`); evitar pérdida innecesaria de precisión al guardar máscaras.
- [ ] **Corregir rotación espuria en Dual Brush**: quitar el `±0.35 rad` aleatorio cuando `dualAngleJitter <= 0.001` (`app/modules/brush/BrushEngine.cpp:1016`).
- [ ] **Corregir `LinearBurn` y acumulación en Dual Brush**: revisar acumulación puramente aditiva (`line 1084`) y el suelo `p * d * 0.45f` en `combineDualMask` (`line 1147`), el latch de `strokeOpacity`, el `endStroke` dual incondicional y la falta de retroactividad en `SmudgeMix`.
- [ ] **Corregir recorte y bounding box de `stampSmudgeDab`**: expandir bounding box para puntas `CustomBitmap` rotadas y evitar recorte circular unitario (`app/modules/brush/BrushEngine.cpp:1612, 1665–1670`).
- [ ] **Eliminar tope silencioso de 512 dabs/segmento**: en `continueStrokeMulti` (`app/modules/brush/BrushEngine.cpp:1296, 1340`).
- [ ] **Unificar convención de azimut**: corregir `atan2(tiltX, tiltY)` (`app/modules/input/InputNormalizer.cpp:83`) vs `atan2(tiltY, tiltX)` (`app/modules/brush/BrushEngine.cpp:594`).
- [ ] **Revisar clamps restrictivos**: `opacity`/`flow` mínimo `0.05` (`CanvasViewportItem.cpp:1084, 1092`), `baseSizePx` máximo `240.0` (`line 1076`), `minDiameterRatio` mínimo `0.08` (`BrushImporter.cpp:2067`), `tipGrainScale ∈ [0.25, 4.0]` (`BrushImporter.cpp:2127`).

## Fase 2 — Texturas y puntas de alta fidelidad

- [ ] **Mipmaps para `customGrainAlpha`** (evitar aliasing/moiré al reducir `tipGrainScale`).
- [ ] **Corregir `GrainMode::Rolling`**: rodado continuo real en vez de offset aleatorio por estampa.
- [ ] **Curva de dureza equivalente**: sustituir *smoothstep* (`rebuildRadialLut:226`) por perfil gaussiano/potencia más fiel a Photoshop.
- [ ] **UTF-8 real en `readUtf16`** (`BrushImporter.cpp:1632`): dejar de reemplazar caracteres `>= 128` por `'?'`.
- [ ] **Deduplicación segura en `.tpl`** (`BrushImporter.cpp:2008`): usar UUID/índice en lugar de solo `toolClass + "|" + nombre`.
- [ ] **Respetar `useTexture == false` en `.tpl`**: no forzar `canvasAbsorption = 0.90` (`BrushImporter.cpp:2141`) ni `softTexturing = true` (`line 2116`) ni `depth * 0.75` sin sustento.
- [ ] **Parseo exacto del encabezado `tpbd`** (eliminar dependencia exclusiva del escaneo heurístico de offsets).

## Fase 3 — Refactor modular (`BrushMechanics` vs `PaintState` + Dinámicas universales)

- [ ] Separar `BrushTipDef` / `BrushMechanics` de `PaintState` (`color`, `opacity`, `flow`, `isEraser`).
- [ ] Matriz universal `Sensor → Target` con curvas editables (`Pressure`, `Tilt`, `Azimuth`, `Rotation/Twist`, `Velocity`, `Direction`, `InitialDirection`, `Fade`, `Random`, `Wheel`).
- [ ] Conmutador real `Wash` (indirecto) vs `Build-up` (directo).
- [ ] Completar `Transfer` (`opVr` y `prVr.jitter`), controles `bVTy` faltantes en `.tpl` y dinámicas completas de `Dual Brush` (`flipY`, ángulo, tamaño, count, minimumRoundness).
- [ ] Leer `QTabletEvent::rotation()` (twist) y detectar capacidades reales de hardware (no forzar `hasTilt = true`).
- [ ] Respetar `protectTexture` durante el trazo y versionar `user_presets.json` (migración v1 → v2) con almacenamiento sin pérdida para máscaras.
- [ ] Completar `BrushCompatibilityReport` real (exacto / aproximado / ignorado / default aplicado).

## Fase 4 — Precisión cromática, color dinámico y mezcla real

- [ ] Acumulación/composición en espacio **lineal** y/o **16 bits/float** (según decisión #2).
- [ ] `Color Dynamics` (HSB, Purity, FG/BG jitter por dab/trazo).
- [ ] `Noise` por estampa, `Wet Edges` reales sobre máscara de acumulación y `Airbrush` por temporizador.
- [ ] Modos de mezcla estándar de capa en `CanvasDocument::blendLayerIntoTile` (actualmente solo `Normal`, `Multiply`, `Add`).
- [ ] Mejorar `sampleAverageColor` (`TiledLayerSurface.cpp:172`) usando máscara de punta y luz lineal; evaluar unificación con `MixingPadItem`.

## Fase 5 — Interpolación, estabilización y rendimiento multiplataforma

- [ ] Remuestreo por longitud de arco + spline Catmull-Rom / estabilizador (independiente de 60/120/240 Hz).
- [ ] Scratch buffers asignados solo para tiles tocados (liberar `dualMask`/`strokeOpacity` cuando no se usen).
- [ ] Paralelismo por tile y/o SIMD; backend intercambiable `StrokeRasterizer`.
- [ ] Soporte de puntas **RGBA / coloreadas** y pinceles multi-tip (`.gih`, `8BIMpatt`, `brushes/`/`patterns/` de `.bundle`).
- [ ] Entrada coalescida de lápiz para **Linux** y **Android** (`MotionEvent.getHistorical*`).
