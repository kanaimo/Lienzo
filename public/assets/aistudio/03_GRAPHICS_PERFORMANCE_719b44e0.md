# 03 — RENDERIZADO, CANVAS Y RENDIMIENTO

## 1. Objetivo

Renderizar documentos grandes con navegación fluida, actualizaciones parciales y uso de memoria controlado en escritorio y Android.

## 2. Decisión pendiente: QRhi frente a Skia

La hipótesis inicial es validar Qt Quick Scene Graph/QRhi antes de introducir Skia.

La auditoría indica que QRhi permite integración con Qt Quick, pero algunas vías de acceso pueden depender de APIs privadas (`GuiPrivate`) cuya estabilidad entre versiones menores no está garantizada. Debe comprobarse la API exacta de la versión seleccionada.

Skia tiene licencia BSD 3-Clause y capacidades 2D, pero su integración junto a Qt puede introducir complejidad de contexto GPU, sincronización y tamaño de binario. No incorporarlo por defecto.

El prototipo P1 debe comparar:
- integración;
- estabilidad API;
- subida parcial de texturas;
- backend real por plataforma;
- tamaño del paquete;
- rendimiento;
- fallback.

## 3. Canvas por tiles

Usar un espacio de documento lógico potencialmente infinito. El contenido se divide en tiles dispersos; los tiles vacíos no consumen almacenamiento equivalente a una imagen completa.

Tamaño inicial para experimentar: 256×256 y 512×512 píxeles. No fijar uno hasta medir.

Cada tile puede tener:
- coordenadas;
- nivel/mipmap;
- estado limpio/sucio;
- versión;
- formato de píxel;
- almacenamiento RAM/GPU/disco;
- referencia compartida si se usa deduplicación.

## 4. Gestión de memoria

Diseñar:
- caché LRU o política equivalente;
- tiles residentes en RAM bajo demanda;
- respaldo en disco;
- límites de memoria configurables;
- deduplicación para undo/redo y cels idénticos;
- descarga de recursos GPU no visibles;
- compresión según coste de CPU y tamaño;
- recuperación tras cierre abrupto.

No conservar simultáneamente copias completas innecesarias de cada estado.

## 5. Actualización incremental

El motor debe marcar regiones modificadas (*dirty regions*). Agrupar cambios antes de subirlos a GPU. Evitar subir tiles completos si solo cambió una zona y la API permite actualización regional eficiente.

Medir el coste de:
- rasterizar;
- copiar;
- comprimir;
- subir textura;
- componer;
- presentar.

## 6. Viewport

Debe admitir:
- paneo;
- zoom;
- rotación de lienzo;
- niveles de detalle;
- mipmaps/representaciones de baja resolución para navegación;
- carga selectiva de regiones.

La navegación no debe requerir recalcular el contenido original de todas las capas.

## 7. Android

Medir memoria, batería, temperatura y estabilidad térmica. Considerar GPUs Mali/Adreno y diferentes drivers. El rendimiento inicial no debe medirse solo en un dispositivo de gama alta.

## 8. Profundidad de color

Decisión abierta. Comparar:
- 8 bits/canal sRGB;
- 16 bits/canal;
- coma flotante lineal u otra representación de alta precisión.

No confundir profundidad de almacenamiento con espacio de trabajo de mezcla. Evaluar calidad de degradados, mezcla, memoria, ancho de banda y compatibilidad de exportación.

## 9. Criterios de aceptación

- Navegación fluida en una escena de prueba escalable.
- Actualización parcial de tiles demostrada.
- Memoria medida al aumentar área, capas y niveles de caché.
- El documento puede superar la memoria disponible para tiles residentes sin fallo, usando respaldo y recuperación.
- Se documentan backend gráfico y fallback por plataforma.
- Se mide el rendimiento en dispositivos de referencia.
