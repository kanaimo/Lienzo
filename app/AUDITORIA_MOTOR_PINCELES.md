# Auditoría técnica exhaustiva del motor de pinceles de **Lienzo**

> **Alcance y estado**: Auditoría estrictamente de **solo lectura**. No se ha modificado, refactorizado ni sustituido ningún archivo. Todas las afirmaciones se sustentan en el código fuente real actualmente en disco bajo `app/`.

---

## 1. Mapa de arquitectura actual

El proyecto separa un núcleo **C++20 puro sin dependencias de Qt** (`studio_core` en `app/CMakeLists.txt`) de una interfaz **Qt 6.7+ / QML / QRhi** (`art_studio`).

| Etapa | Archivos responsables | Funciones / clases clave |
|---|---|---|
| **Importación y decodificadores externos** | `app/modules/brush/BrushImporter.hpp`<br>`app/modules/brush/BrushImporter.cpp` | `importTplBytes` (`.tpl` / `8BTP`), `parseAbrSampBlock` (`tpbd` / `8BIMsamp`), `parseTplPatternBlock` (`tppa`), `importAbrBytes` (`.abr`), `importKppBytes` / `importKritaBundleFile` (`.kpp` / `.bundle`), `importSutFile` (`.sut`), `importMyPaintJsonString` (`.myb`), `importGimpGbrFile` (`.gbr`), `decodePngToAlpha`, `downsampleMaskMax` |
| **Representación interna** | `app/modules/brush/BrushPreset.hpp` | `BrushPreset`, `ResponseCurve`, `TipKind`, `BrushFamily`, `GrainMode`, `TextureBlendMode`, `DualBrushMode`, `BrushCompatibilityReport` |
| **Persistencia de presets de usuario** | `app/modules/render/CanvasViewportItem.cpp` | `presetToJson` / `presetFromJson` (`lines ~210–380`), `loadUserPresetsFromDisk` (`line 1244`), `encodeAlphaToBase64` / `decodeAlphaFromBase64` |
| **Entrada de lápiz / tableta** | `app/modules/platform/Win32StylusFeeder.cpp`<br>`app/modules/render/CanvasViewportItem.cpp`<br>`app/modules/input/InputNormalizer.cpp`<br>`app/modules/input/InputTypes.hpp` | `Win32StylusFeeder` (`WM_POINTER` + `GetPointerPenInfoHistory`), `QTabletEvent` fallback (`CanvasViewportItem.cpp:3131`), `InputNormalizer` |
| **Motor generador de trazos** | `app/modules/brush/BrushEngine.hpp`<br>`app/modules/brush/BrushEngine.cpp` | `setPreset`, `beginStrokeMulti` (`line 1176`), `continueStrokeMulti` (`line 1245`), `endStroke`, `stampDab` (`line 1399`), `stampColorDabIndirect` (`line 1412`), `stampSmudgeDab` (`line 1561`), `stampDualDabToMask` (`line 971`), `combineDualMask` (`line 1137`) |
| **Puntas bitmap y procedurales** | `app/modules/brush/BrushEngine.cpp` | `bakeTipBitmaps` (`line 59`), `buildMipPyramid` (`line 106`), `rebuildCustomTipMips` (`line 202`), `sampleMipPyramid` (`line 143`), `rebuildRadialLut` (`line 226`), `sampleRadialLut` (`line 678`), `sampleBitmapTip` (`line 689`) |
| **Texturas, papel y patrones** | `app/modules/brush/BrushEngine.cpp`<br>`app/modules/surface/SurfaceSystem.{hpp,cpp}` | `sampleIntrinsicBrushGrain` (`line 711`), `sampleGrainAtDoc` (`line 825`), `SurfaceSystem::applySubtlePaperGrain` |
| **Almacenamiento por tiles y mezcla** | `app/modules/tiles/TiledLayerSurface.{hpp,cpp}`<br>`app/modules/document/CanvasDocument.cpp` | `TiledLayerSurface` (`RGBA8` CoW), `sampleAverageColor` (`line 172`), `beginStroke` / `continueStroke` / `endStroke` (`lines 825–881`), `blendLayerIntoTile` (`line 995`), `recompositeTile` (`line 1113`), `syncComposite` (`line 1194`) |
| **Renderizado y vista previa** | `app/modules/render/CanvasViewportItem.cpp`<br>`app/modules/render/BrushPreviewItem.cpp`<br>`app/modules/render/MixingPadItem.cpp`<br>`app/modules/ui/shaders/canvas.{vert,frag}` | `CanvasRenderNode` (QRhi, textura `RGBA8` con mipmaps), `BrushPreviewItem` (`QQuickPaintedItem`, CPU `QImage`), `MixingPadItem` (`QQuickPaintedItem` independiente, `lines 1–140`) |
| **UI, control y herramientas de prueba** | `app/modules/ui/Main.qml`<br>`app/tests/core_tests.cpp` | Controles de editor (`updateActiveBrushParam`, `selectPreset`, `applyCurrentPreset`), 8 presets de fábrica en `BrushEngine::defaultPresets()`, suite de pruebas (`Tests #1–#17`) |

---

## 2. Reconstrucción del recorrido completo de un pincel

`Archivo importado → Lectura binaria → Extracción de recursos → Interpretación de parámetros → BrushPreset (+ JSON en disco) → Configuración de BrushEngine → Generación de estampas (dabs) → Composición de capa y documento → Renderizado QRhi`

| Etapa | Recibe | Produce | Conserva | Transforma | Pierde / ignora | Origen de diferencias frente al original |
|---|---|---|---|---|---|---|
| **1. Archivo → Lectura binaria** | Bytes `.tpl` / `.abr` / `.kpp` / `.sut` / `.myb` / `.gbr` | Secciones (`8BIM`, ZIP/XML, SQLite, JSON) | Cabeceras conocidas (`tpbd`, `tppa`, `tptp`, `8BIMsamp`, `8BIMdesc`) | Nombres UTF-16 convertidos a ASCII en `readUtf16` (`BrushImporter.cpp:1632`) | Secciones `tpsh`, `tpst`, `8BIMpatt`, `brushes/` y `patterns/` en `.bundle`, caracteres no-ASCII (`→ '?'`), bloques cifrados `.c2f` | Recursos auxiliares faltantes o nombres colisionados/truncados |
| **2. Extracción de recursos** | Bloques raw de puntas y patrones | `std::vector<float>` 1 canal (`customTipAlpha`, `dualTipAlpha`, `customGrainAlpha`) | Forma monocroma en rango `[0..1]` | **Puntas `tpbd` capadas a `maxDim = 256`** (`BrushImporter.cpp:576`). Patrones `tppa` capados a `1024 px` vía `downsampleMaskMax` (`line 156`). RGB promediado a gris | Información cromática RGBA en `.gbr`/`.kpp`/`.tpl`, resolución > 256 px en puntas `.tpl`, prefijo exacto de descriptor en `tpbd` | Pérdida de nitidez/detalle en puntas grandes y aliasing en reducción de patrones grandes |
| **3. Interpretación de parámetros** | ActionDescriptor v16 / XML / JSON | `BrushPreset` + `BrushCompatibilityReport` | Diámetro, espaciado, dureza, ángulo, redondez, jitter básico, textura/dual básicos | Clamps agresivos: `baseSizePx ≤ 240`, `opacity/flow ≥ 0.05`, `minDiameterRatio ∈ [0.08, 0.85]`, `tipGrainScale ∈ [0.25, 4.0]`, `tipGrainStrength = clamp(depth*0.75, 0.25, 0.95)` | `Color Dynamics`, `Transfer` completo, `Wet Edges`, `Build-up`, `Noise`, `Smoothing`, `Brush Pose`, `Fade`, `Wheel`, `Rotation`, `Initial Direction`, `prVr.jitter`, `dual.flipY` y dinámicas del dual | Sustitución de ausentes por valores por defecto (`canvasAbsorption=0.90`, `softTexturing=true`) y distorsión de curvas/rangos |
| **4. Persistencia de usuario** | `BrushPreset` | `user_presets.json` | La mayoría de escalares y flags | Máscaras `float` **cuantizadas a `uint8_t`** en Base64 (`encodeAlphaToBase64`/`decodeAlphaFromBase64`) | **`tiltToSize`, `velocityToSize`, `seed`** no se serializan ni deserializan en `CanvasViewportItem.cpp` | Tras reiniciar, el pincel pierde dinámicas de inclinación/velocidad, semilla y precisión > 8 bits en puntas |
| **5. Configuración en UI → Engine** | `m_presets[idx]` + sliders rápidos (`CanvasViewportItem.cpp:1192`) | `m_brushEngine.setPreset(p)` | Referencia de `BrushPreset` con overrides de tamaño, opacidad, flujo, dureza, color y borrador | `setBrushOpacity`/`setBrushFlow` limitan a `[0.05, 1.0]` (`lines 1084, 1092`); `setBrushSize` limita a `[1.0, 240.0]` (`line 1076`) | No permite flujos del 1–4% (veladuras/aerógrafo) ni tamaños > 240 px | Acoplamiento entre mecánica del pincel y propiedades de pigmento (`opacity`, `flow`, `color`, `isEraser`) |
| **6. Entrada del lápiz** | `WM_POINTER` (Win) o `QTabletEvent` (Linux/Android/fallback) | `NormalizedInputSample` | Posición, presión, tilt X/Y, tiempo, velocidad | En `InputNormalizer.cpp:83`, `atan2(tiltX, tiltY)`; en `BrushEngine.cpp:594`, se recalcula `atan2(tiltY, tiltX)` | `QTabletEvent` (`CanvasViewportItem.cpp:3131`) **no lee `rotation()` (twist)** y fuerza `hasPressure = hasTiltX = hasTiltY = true` incluso sin hardware | Convención de azimut invertida; falta historial coalescido en Linux/Android |
| **7. Generación de estampas** | Segmentos lineales entre muestras | Máscara local y llamadas a `stampColorDabIndirect` / `stampSmudgeDab` / `stampDualDabToMask` | Espaciado por carry (`distanceCarryPx`), pirámide mip para puntas | Interpolación **lineal** con tope duro **`dabsInSeg < 512`** (`BrushEngine.cpp:1296`). Smoothstep en vez de curva gaussiana/potencia para `hardness` (`line 226`) | Resto del segmento si se superan 512 dabs; ausencia de spline Catmull-Rom/estabilizador real; `dual` avanza por `step` primario | Trazos rápidos con espaciado bajo se truncan; dirección suavizada dependiente de la frecuencia de muestreo |
| **8. Composición por píxel** | Máscara de estampa + grano + máscara dual | Escritura en `TiledLayerSurface` (`RGBA8`) | Acumulación indirecta (`accumAlpha`) en trazos de color | Todo en **sRGB no lineal de 8 bits**; `canvas.frag` / `blendLayerIntoTile` solo soportan `Normal`, `Multiply` y `Add` (`CanvasDocument.cpp:1095–1103`) | Precisión lineal / 16 bits / float; actualización retroactiva real para `SmudgeMix` | Banding en flujos bajos, oscurecimiento artificial en mezclas sRGB y artefactos con `Dual Brush` |
| **9. Renderizado final** | `m_composite` (tiles `RGBA8`) | Textura GPU `QRhi` con mipmaps | Imagen final del documento | `dst[off + 3] = 255` en `blendLayerIntoTile` (`line 1108`) | Vista previa (`BrushPreviewItem`) renderiza por CPU en `QImage` separada del pipeline GPU | Posibles discrepancias sutiles entre la vista previa y el lienzo |

---

## 3. Inventario de funcionalidades reales (verificadas en ejecución)

> Criterio: solo se marca como implementada una capacidad si **realmente altera los píxeles del trazo** en `BrushEngine.cpp`.

| Capacidad | Estado real | Evidencia concreta en código |
|---|---|---|
| **Puntas bitmap en escala de grises / alpha** | **Parcial (con pérdida)** | Soportadas con `TipMipPyramid` (`BrushEngine.cpp:106–202`). Limitación: `tpbd` truncado a 256 px y serialización JSON cuantizada a 8 bits. |
| **Puntas multicanal / coloreadas (RGBA)** | **No implementada** | `customTipAlpha`, `dualTipAlpha`, `customGrainAlpha` son `std::vector<float>` de 1 canal; el RGB se descarta/promedia al importar. |
| **Puntas procedurales** | **Parcial** | Solo radial circular/elíptica con LUT de 1024 entradas basada en *smoothstep* (`rebuildRadialLut:226`). No hay puntas bristle/erodible/computadas ni perfil de dureza equivalente a Photoshop. |
| **Espaciado variable** | **Parcial** | `spacingRatio` funciona (`continueStrokeMulti:1296`), pero `step` se recalcula dentro del bucle usando `refDiam` instantáneo (saltos bruscos al variar presión) y se corta a 512 dabs/segmento. |
| **Rotación y orientación** | **Parcial (con bugs)** | Soporta `angleDeg`, `rotationJitter`, `followStrokeDirection`. Bug: `atan2` con ejes intercambiados entre `InputNormalizer:83` y `BrushEngine:594`; `twist`/rotación de lápiz no leído en `QTabletEvent`; `stampDualDabToMask:1016` inventa rotación `±0.35 rad` si `dualScatterRatio > 0.01` aunque `dualAngleJitter == 0`. |
| **Dispersión en ambos ejes (Scatter)** | **Parcial** | `scatterRatio`, `scatterCount`, `scatterBothAxes` actúan sobre la punta principal. En `Dual Brush`, solo se evalúa cuando `c == 0` (no se correlaciona con `scatterCount > 1`). |
| **Dinámicas de presión** | **Parcial** | `pressureToSize`, `pressureToOpacity`, `pressureToFlow` y `texturePressureDepth` operan en `BrushEngine.cpp:587–673`. No hay editor de curva multipunto por dinámica ni soporte para `Fade`. |
| **Dinámicas de inclinación (Tilt)** | **Parcial (roto en persistencia)** | `tiltToSize`, `tiltToAspect`, `tiltToAngle` operan en `BrushEngine.cpp:596–598`, pero **`tiltToSize` no se guarda en `user_presets.json`**. En `QTabletEvent` se asume hardware con tilt siempre. |
| **Dinámicas de velocidad** | **Parcial (roto en persistencia)** | `velocityToSize` opera en `BrushEngine.cpp:600–601`, pero **no se serializa en `user_presets.json`**. No hay dinámicas de velocidad para opacidad, flujo, rotación o dispersión. |
| **Variaciones de tamaño, opacidad y flujo** | **Parcial** | `opacity` y `flow` tienen suelo forzado de `0.05` en UI/JSON (`CanvasViewportItem.cpp:1084, 1092`). `BrushPreset` carece de `flowJitter` separado al importar `prVr`. |
| **Texturas y patrones** | **Parcial (con defectos severos)** | `sampleIntrinsicBrushGrain` (`BrushEngine.cpp:711–824`) **no tiene mipmaps** para `customGrainAlpha` (aliasing fuerte al escalar hacia abajo), fuerza un **mínimo de `0.45f` de intensidad** cuando existe textura personalizada (`line 821`), y `GrainMode::Rolling` usa offset aleatorio por estampa en vez de rodado continuo. Además `sampleGrainAtDoc:846` sustituye silenciosamente `PaperSurfaceType::None` por `FineBristol`. |
| **Dual Brush (doble punta)** | **Parcial (con bugs críticos)** | `stampDualDabToMask` (`line 971`) aplica máscara retroactiva en trazos de color, pero: acumula siempre de forma aditiva (`prevD + d*(1-prevD)` en `line 1084`), `LinearBurn` (`line 1147`) nunca recorta a 0 limpio (`std::max(lb, p*d*0.45f)`), `strokeOpacity` retiene `max` por píxel (latch), en `SmudgeMix` no es retroactivo (`line 1665`), y `endStroke` estampa siempre un dab dual aunque el lápiz no se haya movido. |
| **Color Dynamics** | **No implementada** | Sin jitter de tono/saturación/brillo/pureza ni mezcla FG/BG. `m_preset.color` es un único `ColorRGBA8` constante por trazo. |
| **Acumulación de pintura y modos de mezcla** | **Muy limitada** | Hardcodeado a *Wash* (acumulación indirecta) para color y *Build-up* directo para `SmudgeMix`. Solo 3 modos de mezcla de capa (`Normal`, `Multiply`, `Add` en `CanvasDocument.cpp:1095–1103`). Todo en `RGBA8` sRGB no lineal. |
| **Bordes húmedos, ruido y superficie** | **No implementada / superficial** | `wetDilution` solo aplica un multiplicador simple (`BrushEngine.cpp:880`: `edgeHalo`). Sin *Wet Edges* reales, sin *Noise* por estampa, sin *Airbrush* temporal, sin física de acuarela/óleo. |

---

## 4. Lista de limitaciones y errores concretos identificados

### Errores críticos (impactan fidelidad directamente)
1. **Truncamiento silencioso de puntas `.tpl` a 256 px** (`BrushImporter.cpp:576`): `parseAbrSampBlock` usa `maxDim = 256` por defecto incluso cuando el patrón (`tppa`) ya soporta 1024 px.
2. **Fuerza mínima de textura del 45% hardcodeada** (`BrushEngine.cpp:821`): `const float effStr = hasCustomTex ? std::max(ownStr, 0.45f) : ownStr;` impide bajar la fuerza de una textura importada por debajo del 45%.
3. **Inyección fantasma de papel `FineBristol`** (`BrushEngine.cpp:846`): aunque el documento tenga papel `None`, si `hasPaperGrain` es `true` y `tipGrainStrength <= 0.01`, el motor aplica `FineBristol` sin permiso del usuario.
4. **Pérdida de datos en `user_presets.json`** (`CanvasViewportItem.cpp`): `tiltToSize`, `velocityToSize` y `seed` no se serializan; las máscaras de puntas y patrones se degradan de `float` a `uint8_t`.
5. **Rotación inventada en Dual Brush** (`BrushEngine.cpp:1016`): cuando `dualAngleJitter <= 0.001` y hay dispersión dual, suma un ángulo aleatorio `±0.35 rad`.
6. **Bug de `LinearBurn` y acumulación en Dual Brush** (`BrushEngine.cpp:1084, 1147`): la máscara dual acumula siempre aditivamente y `LinearBurn` retiene `p * d * 0.45f`, evitando recortes nítidos (una causa directa de trazos "demasiado llenos/planos" frente a Photoshop).
7. **Recorte circular erróneo en `stampSmudgeDab`** (`BrushEngine.cpp:1612, 1665–1670`): a diferencia de `stampColorDabIndirect`, no expande el bounding box para puntas `CustomBitmap` rotadas y recorta a círculo unitario.
8. **Límite de 512 dabs por segmento** (`BrushEngine.cpp:1296, 1340`): en trazos rápidos con espaciado pequeño se descarta silenciosamente el resto del segmento (`distanceCarryPx = 0.0`).
9. **Convención de azimut incoherente**: `InputNormalizer.cpp:83` usa `atan2(tiltX, tiltY)` mientras `BrushEngine.cpp:594` recalcula `atan2(tiltY, tiltX)`.
10. **Rangos capados que alteran pinceles reales**: `opacity`/`flow` mínimos en `0.05` (`CanvasViewportItem.cpp:1084, 1092`), `baseSizePx` máximo en `240.0` (`line 1076`), `minDiameterRatio` mínimo en `0.08` (`BrushImporter.cpp:2067`).

### Limitaciones estructurales de calidad
- **Sin mipmaps para texturas de pincel (`customGrainAlpha`)**: al reducir `tipGrainScale`, aparece moiré y ruido de muestreo.
- **Todo el pipeline de píxeles en 8 bits sRGB no lineal**: impide veladuras sutiles, mezclas cromáticamente fieles y causa *banding*.
- **Sin paralelismo ni SIMD** en `BrushEngine` y sin `QTabletEvent` coalescido fuera de Windows.
- **Deduplicación insegura en `.tpl`** (`BrushImporter.cpp:2008`): descarta variantes distintas si comparten `toolClass + "|" + nombre visible`.
- **`MixingPadItem`** (`app/modules/render/MixingPadItem.cpp`) está aislado como `QQuickPaintedItem` con `QPainter` y no comparte motor de mezcla con el lienzo.
- **`sampleAverageColor`** (`TiledLayerSurface.cpp:172–216`) muestrea una rejilla fija de `5×5` en una sola capa sin usar la máscara de punta ni luz lineal.

---

## 5. Diagnóstico específico del importador Photoshop `.tpl`

> **Nota explícita**: `.tpl` (`8BTP`) y `.abr` **no son formatos equivalentes**. Un `.abr` v1/v2 carece de descriptores; un `.abr` v6+ contiene `8BIMsamp` + `8BIMdesc` (+ `8BIMpatt` que hoy ignoramos) sin estado completo de herramienta (`tptp`). Un `.tpl` empaqueta herramientas completas (`PbTl`, `PcTl`, `ErTl`, `SmTl`, `MixB`) con sus descriptores `tptp`, puntas `tpbd` y patrones `tppa`.

- **Contenedor/versión admitida**: cabecera mágica `"8BTP"` (no valida estrictamente el byte de versión); solo parsea ActionDescriptor **v16** en `tptp`.
- **Secciones leídas**: `tpbd` (puntas, vía heurística de offset de `parseAbrSampBlock` con `minorVer=1` fijo y `maxDim=256`), `tppa` (patrones v1, RGB promediado a gris, `maxDim=1024`), `tptp` (descriptores de herramienta).
- **Secciones ignoradas**: `tpsh` (shapes), `tpst` (styles) y cualquier otra sección `8BIM`.
- **Clases de herramienta**: `PbTl`, `PcTl` (sin modo pixelado de 1 px), `ErTl`, `SmTl`, `MixB` (aproximado como `SmudgeMix` con valores fijos `smudgeLength=0.72, colorRate=0.30, wetDilution=0.30`).

| Categoría | Leído del binario | Interpretado en `BrushPreset` | Realmente reproducido en `BrushEngine` |
|---|---|---|---|
| **Punta básica** | `Dmtr`, `Spcn`, `Hrdn`, `Angl`, `Rndn`, `flipX/Y`, `sampledData` | Sí, con clamps (`Dmtr ≤ 240`, `Rndn ≥ 0.12`, `tpbd ≤ 256 px`) | Aproximado (`smoothstep` ≠ curva de dureza de PS) |
| **Dinámicas de forma** | `szVr` (`bVTy==2`, `Mnm `, `jitter`), `angleDynamics` (`bVTy==6`, `jitter`), `roundnessDynamics` (`Mnm `, `jitter`) | Sí, pero `minDiameterRatio` capado a `[0.08, 0.85]` (`line 2067`). `bVTy=3` (Tilt) se aplica globalmente sin saber a qué propiedad pertenecía | Parcial (faltan controles `1` Fade, `4` Wheel, `5` Rotation, `7` Initial Direction) |
| **Transfer (Opacidad / Flujo)** | `Opct`, `flow`, `opVr` (`bVTy==2`, `Mnm `, `jitter`), `prVr` (`bVTy==2`, `Mnm `) | `prVr` **no parsea `jitter`**. `opacity`/`flow` capados a `[0.05, 1.0]` | Parcial; no reproduce curvas ni *minimum* independiente de control |
| **Scatter** | `useScatter`, `scatter`, `bothAxes`, `Cnt ` | Sí | Sí en punta principal; incompleto en `Dual Brush` |
| **Texture / Pattern** | `useTexture`, `Txtr`, `InvT`, `TxtC`, `textureBlendMode`, `textureScale`, `textureDepth`, `minimumDepth`, `textureDepthDynamics`, `textureContrast`, `textureBrightness`, `protectTexture` | Distorsiones: `tipGrainStrength = clamp(depth*0.75, 0.25, 0.95)` (`line 2110`), `tipGrainScale` capado `[0.25, 4.0]` (`line 2127`), `softTexturing = true` forzado (`line 2116`). Si `useTexture==false`, igual fuerza `canvasAbsorption = 0.90` (`line 2141`) | **Parcial/distorsionado**: `protectTexture` jamás se usa; falta mipmapping de patrón; `effStr` mínimo `0.45f` (`BrushEngine.cpp:821`) |
| **Dual Brush** | `useDualBrush`, `BlnM`, `Cnt `, `Spcn`, `bothAxes`, `Flip`, `useScatter`, `dualScatter.jitter`, `dualBrsh` (`Dmtr`, `Spcn`, `Hrdn`, `Angl`, `Rndn`, `flipX`, `sampledData`) | Ignora `dual.flipY`, `angleDynamics`, `sizeDynamics`, `countDynamics`, `minimumRoundness`; `dualSizeRatio` capado `[0.20, 5.0]` (`line 2148`) | **Aproximado con bugs** (acumulación aditiva, `LinearBurn` alterado, `±0.35 rad` aleatorio) |
| **Omitidos completamente** | Saltados con `skipObjectBody`/`skipValue` | `Color Dynamics` (`clVr`), `Wet Edges` (`Wtdg`), `Build-up` (`Rpt`), `Noise` (`Nose`), `Smoothing`, `Brush Pose`, puntas bristle/erodible, parámetros reales de `Mixer Brush` (`wet`, `load`, `mix`, `cleanBrush`, `sampleAllLayers`) | **No reproducidos** |
| **Codificación de texto** | Strings UTF-16BE | `readUtf16` (`line 1632`) sustituye `>= 128` por `'?'` | Pérdida de acentos/CJK y posibles colisiones al deduplicar |

**Otros importadores (resumen rápido)**:
- `.abr` (`importAbrBytes`): ignora `8BIMpatt`, `Dual Brush`, `angleDynamics`, `scatterDynamics`, y mezcla `pressureOpacity` con `pressureToFlow`.
- `.kpp` / `.bundle`: ignora Masked Brush (Dual), sensores distintos a presión, y subcarpetas `brushes/`/`patterns/` en `.bundle`.
- `.sut`: lee escalares y PNG embebidos; descarta BLOBs de curvas/dinámicas y reporta correctamente bloques cifrados `.c2f`/`CFSF`.
- `.myb`: mapea `opaque.inputs.pressure` a `pressureToFlow` (no opacidad) e ignora sensores `speed`, `direction`, `tilt`, `random`.
- `.gbr`: 1 canal (descarta RGB en RGBA 4-bpp), capado a 256 px, sin `.gih`.

---

## 6. Evaluación de la representación interna (`BrushPreset`) y del generador (`BrushEngine`)

### Representación interna (`BrushPreset.hpp`)
- **Aciertos**: estructura plana, sin Qt, determinista (incluye `seed`), permite pruebas headless (`tests/core_tests.cpp`).
- **Problemas clave**:
  1. **Mezcla de responsabilidades**: `opacity`, `flow`, `color` e `isEraser` viven dentro de `BrushPreset` junto a la geometría física del pincel (contradiciendo la separación conceptual pincel vs pigmento/pintura).
  2. **Modelo rígido de dinámicas**: usa campos ad-hoc (`pressureToSize`, `tiltToAspect`, etc.) en vez de una matriz genérica `Sensor → Target` con curva editable (lookup/bezier) y modo de combinación.
  3. **Sin metadatos de fidelidad ni curva real**: `BrushCompatibilityReport` no distingue sistemáticamente entre parámetros leídos fielmente, aproximados y rellenados con defaults.
  4. **Precisión de máscaras no preservada**: aunque en RAM son `float`, en disco (`user_presets.json`) se degradan a `uint8_t`.

### Generador de trazos (`BrushEngine.cpp`)
- **Aciertos**: arquitectura tile-aware con `DirtyRect`, pirámide mip para puntas (`TipMipPyramid`), RNG determinista por trazo, separación entre simulación y QRhi.
- **Problemas clave**:
  1. **Falta de determinismo independiente de hardware**: suavizado de dirección dependiente del ritmo de muestreo (60 Hz vs 240 Hz), `dabsInSeg < 512` truncando trazos rápidos.
  2. **Sobre-asignación de scratch buffers**: `ensureTileScratch` dimensiona vectores para todos los tiles del documento (`cols * rows`) aunque el trazo toque solo 2 tiles; `dualMask` y `strokeOpacity` no se liberan en trazos no-duales posteriores.
  3. **Acoplamiento en `stampDualDabToMask`**: relee `m_preset.color`/`isEraser` directamente y duplica lógica de composición de píxel.
  4. **Sin backend intercambiable / single-threaded**: difícil aprovechar SIMD o hilos por tile en pinceles grandes (> 300 px) en Windows/Linux/Android.

---

## 7. Comparación funcional con motores profesionales (Photoshop, Krita, Clip Studio Paint)

| Clasificación | Capacidades | Situación en Lienzo |
|---|---|---|
| **Reproducibles directamente** (evolución incremental) | Puntas bitmap 16-bit/float sin límite de 256 px, curvas multipunto por dinámica (`Size`/`Opacity`/`Flow`/`Angle`/`Roundness`/`Scatter`/`Depth`), `Wash` vs `Build-up` conmutables, `Dual Brush` fiel (modos exactos, sin rotación espuria, `flipY` y dinámicas propias), `Transfer` (`opVr`/`prVr` completos), rangos reales (`flow/opacity` desde `0.005`, `size` hasta `1000+ px`), `Texture` con mipmaps y sin mínimo forzado del 45%, UTF-8 real en `readUtf16`, `Protect Texture`, `Color Dynamics` (HSB/Purity/FG-BG) | Corregible sobre la arquitectura C++20 actual sin reescritura |
| **Requieren aproximación** | Perfil de dureza exacto de Photoshop, modos de textura compuestos (`Height`, `Linear Height`, `Subtract` en PS), *Mixer Brush* (`wet/load/mix`), *Smoothing* / estabilizador Lazy-Nezumi / Catmull-Rom, `Wet Edges` basados en máscara de acumulación y borde de trazo | Aproximaciones matemáticas documentadas y testeadas visualmente contra referencias |
| **Necesitan implementación nueva** | Puntas RGBA/coloreadas y pinceles de manguera (`.gih`/multi-tip), composición de capa y mezcla en **espacio lineal y/o 16 bits/float (`RGBA16F` o `U16`)**, **Noise** por estampa, **Airbrush** por temporizador, modos de mezcla completos de capa (Multiply, Screen, Overlay, Soft Light, Color Dodge, etc.), backend de entrada coalescida para **Linux (Wayland/X11) y Android (`MotionEvent.getHistorical*`)**, paralelismo por tiles / SIMD | Requieren módulos nuevos limpios en `studio_core` y `platform` |
| **Incompatibles con el modelo actual** | Pinceles 3D/físicos con cerdas simuladas (`Bristle Tip` real, `Erodible Tip`, acuarela Navier-Stokes/Rebelle), archivos cifrados propietarios (`.c2f` de Clip Studio), renderizado exacto sin pérdida en `RGBA8` sRGB | Fuera de alcance para `RGBA8` + stamping 2D actual; exigirían un subsistema paralelo (p. ej. motor físico o pipeline HDR) |

---

## 8. Propuesta de arquitectura objetivo (evolución modular)

No hace falta reescribir el núcleo desde cero: **`studio_core` separado de Qt y basado en tiles CoW es una base sólida**. La evolución recomendada:

1. **Separar Definición de Herramienta vs Pigmento/Estado de Pintura**
   - `BrushTipDef` (punta primaria, opcional dual, textura intrínseca, con soporte `Grayscale/Alpha` y futuro `RGBA`, preservando `float` o `uint16_t`).
   - `BrushMechanics` (geometría, espaciado, dureza paramétrica, scatter, dual, dinámica de sensores, *Wash*/*Build-up*, *Wet Edges*, *Noise*, estabilizador).
   - `PaintState` / `PigmentState` (color FG/BG, `opacity`, `flow`, modo borrador, carga húmeda/mezcla).
2. **Modelo universal de dinámicas (`Sensor → Target`)**
   - Sensores uniformes: `Pressure`, `TiltMag`, `TiltX`, `TiltY`, `Azimuth`, `Rotation/Twist`, `Velocity`, `Direction`, `InitialDirection`, `Fade`, `Random/PerDab`, `Wheel`.
   - Cada enlace porta una `Curve1D` (tabla/spline de control), `minOut`, `maxOut` y `combineMode` (`Multiply`, `Add`, `Override`). Permite añadir dinámicas nuevas sin tocar el bucle interno del motor.
3. **Pipeline de trazo determinista en 3 etapas puras**
   - *Etapa A — Muestreo y suavizado*: `InputEvent → ArcLengthResampler + Stabilizer` (independiente de 60/120/240 Hz, sin cap de 512 dabs).
   - *Etapa B — Evaluador de estampas (`DabGenerator`)*: produce una lista/stream determinista de `DabSpec` (posición, radios, ángulo, alpha, color, semilla, dual/textura) a partir de `BrushMechanics + PaintState`.
   - *Etapa C — Rasterizador/Compositor (`StrokeRasterizer`)*: interfaz intercambiable con backend escalar/SIMD (CPU multi-tile por demanda, sin reservar `cols * rows` si no se tocan) y futuro backend lineal `16-bit`/`float` (o GPU compute).
4. **Serialización binaria o contenedor de presets sin pérdida**
   - JSON para metadatos + bloque binario (LZ4/PNG16 o float16) para máscaras de puntas/texturas, incluyendo todos los campos (`tiltToSize`, `velocityToSize`, `seed`, curvas).
5. **Importadores con AST intermedio fiel**
   - Cada decodificador (`.tpl`, `.abr`, `.kpp`, `.sut`) conserva primero un descriptor crudo (UTF-8 correcto, `maxDim` configurable ≥ 1024 px, sin defaults ocultos) y un `BrushMapper` explícito que rellena `BrushCompatibilityReport` con datos reales: *exacto / aproximado / ignorado / default aplicado*.

---

## 9. Hoja de ruta priorizada

| Fase | Problema que resuelve | Componentes afectados | Dependencias | Riesgos | Coste / Complejidad | Pruebas necesarias | Criterios objetivos de cierre |
|---|---|---|---|---|---|---|---|
| **1. Corrección de bugs críticos y fidelidad inmediata** | Corrige `maxDim=256` en `tpbd`, suelo `0.45f` en textura, papel `FineBristol` fantasma, rotación `±0.35` en dual, `LinearBurn`/acumulación dual, `Smudge` con rotación, límite de 512 dabs, `atan2` invertido, clamps `[0.05..1.0]` y pérdida en `user_presets.json` | `BrushImporter.cpp`, `BrushEngine.cpp`, `InputNormalizer.cpp`, `CanvasViewportItem.cpp` | Ninguna | Cambia el aspecto de presets ya guardados por el usuario | **Bajo / Rápido** | Regresión en `core_tests.cpp` + comparativa visual con el trazo naranja de Photoshop (`Basic_Chalk_Brushes_GS_534662d9.txt`) | 0 truncamientos de punta ≤ 1024 px; textura al 0% produce efecto 0; papel `None` no aplica grano; `tiltToSize`/`velocityToSize`/`seed` persisten idénticos tras round-trip JSON |
| **2. Texturas y puntas de alta fidelidad** | Mipmaps para `customGrainAlpha`, `GrainMode::Rolling` continuo real, curva de dureza equivalente (gaussiana/potencia), UTF-8 en `readUtf16`, deduplicación por UUID/índice en `.tpl`, soporte de `useTexture==false` sin `canvasAbsorption` forzado | `BrushEngine.cpp`, `BrushImporter.cpp`, `SurfaceSystem.cpp` | Fase 1 | Ligero aumento de RAM por mipmaps de patrón | **Medio** | Pruebas de aliasing a `tipGrainScale = 0.25, 0.5, 1.0`, nombres con acentos/CJK, parseo exacto de `tpbd` | Sin moiré al escalar patrones; 0 nombres con `'?'`; cada variante `.tpl` se importa sin colisiones |
| **3. Refactor de `BrushPreset` (Pincel vs Pigmento + Dinámicas universales)** | Separa `BrushMechanics` de `PaintState` (opacidad/flujo/color); matriz `Sensor → Target` con curvas; añade `Wash` vs `Build-up`, `Transfer` (`opVr`/`prVr.jitter`), `Fade`, `InitialDirection`, `Twist` en `QTabletEvent`, y `Dual Brush` con dinámicas completas | `BrushPreset.hpp`, `BrushEngine.{hpp,cpp}`, `CanvasViewportItem.cpp`, `Main.qml` | Fases 1–2 | Migración de `user_presets.json` (versionado de esquema) | **Medio-Alto** | Round-trip de presets v1→v2; pruebas deterministas de cada par sensor/target; comparativa `Wash` vs `Build-up` | Todas las dinámicas leídas de `.tpl` se ejecutan sin campos muertos; compatibilidad con `user_presets.json` antiguos |
| **4. Precisión cromática, color dinámico y mezcla real** | Composición interna en **espacio lineal y/o 16 bits/float** (tiles de trabajo durante el trazo o capas U16/F16), `Color Dynamics` (HSB/Purity/FG-BG), `Noise`, `Wet Edges` basados en máscara real, `Airbrush` temporal, más modos de mezcla de capa | `TiledLayerSurface`, `BrushEngine.cpp`, `CanvasDocument.cpp`, `MixingPadItem.cpp` | Fase 3 | Mayor consumo de memoria por tile (2×–4× si la capa sube de 8 a 16 bits) y coste de conversión sRGB↔lineal | **Alto** | Pruebas de gradiente sin banding con `flow = 0.01`, mezcla amarillo+azul en lineal vs sRGB, memoria en lienzo 4K | Veladuras al 1–2% continuas sin escalones visibles; `Color Dynamics` reproducible con `seed` |
| **5. Interpolar, estabilizar y escalar multiplataforma** | Remuestreo por longitud de arco (Catmull-Rom + estabilizador), scratch buffers solo para tiles tocados, SIMD / hilos por tile, puntas RGBA, backend de entrada coalescida para Linux y Android (`MotionEvent`) | `BrushEngine.cpp`, `InputNormalizer.cpp`, `platform/*`, `CanvasViewportItem.cpp` | Fases 3–4 | Condiciones de carrera en rasterizado multi-hilo si no se particiona estrictamente por tile | **Alto** | Benchmarks de latencia (< 8 ms/frame en pincel 200 px 4K), paridad de trazo entre 60 Hz y 240 Hz | Mismo hash de píxeles a distintas frecuencias de entrada; RAM de scratch proporcional al área pintada |

---

## 10. Decisiones que requieren tu aprobación antes de implementar

1. **Separación Pincel vs Pigmento (`opacity`, `flow`, `color`)**: ¿confirmas que al cambiar de pincel quieres que `opacity` y `flow` **no** se sobrescriban (salvo que el pincel active un modo de herramienta/perfil explícito) y pasen a vivir en `PaintState`?
2. **Precisión de lienzo**: ¿prefieres mantener capas almacenadas en `RGBA8` en disco/RAM y usar un **buffer de acumulación en `float`/lineal solo durante el trazo**, o evolucionar el almacenamiento completo de capas a **16 bits (`RGBA16` / `RGBA16F`)** asumiendo 2×–4× más RAM?
3. **Compatibilidad de presets guardados**: al corregir `tpbd > 256 px`, `effStr` mínimo `0.45f`, `FineBristol` fantasma y `Dual Brush`, los trazos de pinceles `.tpl` existentes cambiarán (se parecerán más a Photoshop). ¿Validamos ese cambio directamente o mantenemos un modo legado temporal?
4. **Rango de tamaño y memoria**: ¿cuál es el diámetro máximo objetivo (p. ej., `512 px`, `1000 px`, `2000 px`) y la resolución máxima de puntas/patrones importados (p. ej., `1024 px` o `2048 px`) considerando el objetivo de bajo consumo y futuro soporte Android?
5. **Prioridad de formatos externos**: además de `.tpl` (`8BTP`), ¿qué formato quieres priorizar en segundo lugar (`.abr` v6+, `.kpp`/`.bundle`, `.myb` o `.gbr`/`.gih`)?
6. **Alcance de mezcla avanzada y modos de capa**: ¿incluimos en la hoja de ruta inmediata los modos de mezcla estándar de capa (`Screen`, `Overlay`, `Soft Light`, `Color Dodge`, `Darken`, etc.) y `Color Dynamics`, o cerramos primero la fidelidad monocroma de pinceles secos/texturizados (tiza/carbón/tinta)?
