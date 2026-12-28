# 00 — VISIÓN DEL PROYECTO

## 1. Propósito

Crear una aplicación de ilustración 2D multiplataforma centrada en una experiencia de dibujo fluida, una interfaz minimalista y un núcleo técnico eficiente. El programa debe ser útil para ilustración estática y permitir evolucionar hacia animación 2D sin separar el documento en sistemas incompatibles.

## 2. Plataformas

- Windows: objetivo inicial.
- Linux: objetivo inicial.
- Android: objetivo inicial, con capacidades completas y diseño adaptado a pantalla táctil.
- macOS: compatibilidad futura deseable.

No se considerará que Android está soportado solo porque compile. Debe probarse entrada de stylus, rendimiento, memoria, almacenamiento y experiencia de interfaz en dispositivos reales.

## 3. Principios de producto

### Rendimiento primero
La aplicación debe evitar bloqueos durante el dibujo, uso desproporcionado de memoria y trabajo innecesario por fotograma.

### Dibujo como actividad central
El canvas debe dominar la interfaz. Los paneles y controles secundarios deben ser contextuales u ocultables.

### Compatibilidad honesta
Importar un archivo no significa reproducirlo fielmente. Se deben comunicar las aproximaciones y pérdidas.

### Extensibilidad sin complejidad prematura
Los subsistemas deben admitir evolución, pero la primera versión debe ser pequeña y verificable.

### Documento unificado
Dibujo, capas y animación deben compartir una estructura de documento coherente.

## 4. Alcance funcional por etapas

### MVP de ilustración
- Canvas con paneo, zoom y rotación.
- Pincel raster básico.
- Entrada de presión donde esté disponible.
- Capas raster, visibilidad, bloqueo y orden.
- Deshacer/rehacer.
- Guardado y recuperación.
- PNG/JPEG y OpenRaster básico.
- Interfaz mínima con pestañas de capas.

### Etapas posteriores
- Importación avanzada de pinceles.
- Puntas bitmap y dinámicas extendidas.
- Superficies y materiales.
- Reglas avanzadas.
- Animación integrada.
- PSD/PSB y formatos adicionales.
- Skins y personalización profunda.

## 5. No objetivos iniciales

No intentar:
- reproducir toda la funcionalidad de Photoshop;
- garantizar equivalencia perfecta de pinceles propietarios;
- construir simulación física completa de pintura húmeda;
- implementar todos los formatos antes de tener el motor básico;
- implementar todas las reglas geométricas en el MVP;
- optimizar para hardware que no se haya identificado o medido.

## 6. Riesgos que condicionan el producto

1. Licencia y distribución de Qt.
2. Dependencia de Qt en el núcleo y uso de APIs privadas.
3. Calidad real de entrada de stylus por plataforma.
4. Integración de renderizado y actualización parcial de tiles.
5. Memoria de documentos con capas, animación y materiales.
6. Alcance real de importadores de formatos propietarios.

## 7. Indicadores de éxito

- Trazo estable sin pérdida de muestras observables en pruebas.
- Latencia medida y documentada.
- Navegación fluida en documentos de prueba crecientes.
- Consumo de memoria medido por escenario.
- Guardado y recuperación verificables.
- Importadores con informes de compatibilidad.
- Funciones principales disponibles en Windows, Linux y Android.
- Ninguna afirmación de compatibilidad sin prueba reproducible.
