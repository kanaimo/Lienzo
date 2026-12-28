# 01 — ARQUITECTURA DEL MOTOR DE PINCELES

## 1. Objetivo

Crear un motor extensible que represente pinceles mediante un formato interno propio y permita ejecutar sus parámetros mediante distintos backends. La importación debe reconstruir el comportamiento del pincel, no limitarse a extraer su imagen de punta.

## 2. Principios

- El formato de pincel no debe depender de un backend específico.
- Los datos de entrada del stylus se conservan antes de aplicar curvas.
- Los parámetros no soportados se informan; no se ignoran silenciosamente.
- La ruta de dibujo debe evitar asignaciones y copias innecesarias.
- El motor debe permitir aproximaciones eficientes en vez de perseguir fidelidad imposible a costa del rendimiento.

## 3. Arquitectura lógica propuesta

`BrushPreset` → `BrushInterpreter` → `BrushBackend` → `StrokeOutput`

Componentes:
- `BrushPreset`: definición serializable del pincel.
- `InputMapping`: asigna presión/tilt/velocidad/etc. a propiedades.
- `ResponseCurve`: curvas, umbrales, inversión y suavizado.
- `BrushBackend`: ejecuta la dinámica.
- `TipResource`: punta bitmap o procedural.
- `TextureResource`: textura del pincel.
- `StrokeState`: estado temporal del trazo.
- `StrokeOutput`: marcas, máscaras o segmentos listos para rasterizar.

## 4. Formato interno v1

Debe incluir, como mínimo:
- identificador y versión de esquema;
- nombre y metadatos;
- tipo de backend;
- tamaño base;
- opacidad y flujo;
- espaciado;
- rotación;
- punta procedural o referencia a recurso bitmap;
- textura opcional;
- dispersión;
- mapeos de entrada;
- curvas de respuesta;
- semilla aleatoria/reproducibilidad;
- capacidades requeridas;
- propiedades no soportadas por el backend.

No fijar todavía un JSON definitivo ni un esquema binario hasta probar un preset real y medir el coste de evaluación. El formato debe ser versionado y migrable.

## 5. Backends

### libmypaint
Candidato para primer backend procedural. La auditoría señala mantenimiento bajo/esporádico, compilación basada en Autotools y limitaciones con puntas bitmap y mapas físicos. Verificar la versión exacta, dependencias, licencia y compilación Android antes de adoptarlo.

### Backend propio
Debe cubrir gradualmente:
- puntas bitmap;
- rotación y espaciado;
- dispersión;
- dinámicas extendidas;
- interacción con materiales;
- optimizaciones específicas del formato interno.

No intentar reimplementar todo de golpe.

### Backend procedural especializado
Solo cuando un tipo de pincel justifique un motor distinto.

## 6. Importadores

Orden de exploración sugerido por auditoría:
1. `.myb`
2. `.gbr`
3. `.kpp`
4. `.sut`
5. `.abr`

Cada importador debe producir el mismo formato interno y un informe:
- exacto/conservado;
- aproximado;
- descartado;
- no interpretado;
- advertencias de versión.

No copiar código GPL de Krita/GIMP si se pretende mantener una licencia permisiva. Se puede estudiar comportamiento y documentación respetando licencias, pero la implementación debe tener procedencia compatible.

## 7. Laboratorio de compatibilidad

Crear pruebas reproducibles con:
- trayectorias conocidas;
- perfiles de presión;
- inclinación;
- velocidad;
- trazos lentos y rápidos;
- superposición;
- trazos circulares y diagonales;
- medición de cobertura y contorno.

Comparar imágenes mediante métricas y revisión visual. Documentar tolerancias. No declarar compatibilidad solo porque el archivo abre.

## 8. Pruebas de aceptación iniciales

- Un preset puede cargarse y serializarse sin pérdida de parámetros conocidos.
- La misma secuencia de entrada produce un resultado determinista cuando la semilla está fijada.
- La ausencia de un eje no se confunde con valor cero.
- El backend informa las propiedades que no soporta.
- El trazo puede ejecutarse sobre tiles sin requerir un bitmap de documento completo.
- Se mide CPU, memoria y latencia del trazo.

## 9. Preguntas abiertas

- ¿Qué propiedades forman parte del esquema v1 obligatorio?
- ¿Qué formatos se soportarán inicialmente?
- ¿Qué tolerancia visual será aceptable para cada familia de pinceles?
- ¿Cómo se empaquetarán y versionarán los recursos bitmap?
