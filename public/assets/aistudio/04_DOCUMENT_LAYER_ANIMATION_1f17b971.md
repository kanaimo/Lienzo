# 04 — DOCUMENTOS, CAPAS Y ANIMACIÓN

## 1. Objetivo

Unificar ilustración y animación en un único modelo de documento, con almacenamiento incremental y capas que conservan identidad visual.

## 2. Modelo lógico

Documento:
- metadatos;
- perfil/espacio de color;
- dimensiones o extensión lógica;
- árbol de capas;
- recursos;
- materiales;
- configuración de timeline;
- historial/estado de recuperación.

Capa:
- ID estable;
- nombre;
- tipo;
- visibilidad;
- bloqueo;
- opacidad/modo de composición;
- hijos si es grupo;
- contenido raster/vectorial según alcance futuro;
- máscara/recorte si está soportado;
- pista temporal opcional.

La UI no es el modelo. El árbol debe poder representarse de varias maneras.

## 3. Capas y pestañas

La experiencia principal puede mostrar pestañas de capas:
- nombre prioritario;
- miniatura secundaria;
- cambio de capa como cambio de pestaña;
- edición de nombre en línea;
- estado visible/bloqueado reconocible;
- controles contextuales.

Para documentos complejos:
- grupos anidados;
- máscaras;
- clipping;
- más de 30–40 capas;
- búsqueda rápida;
- filtro por estado;
- panel de árbol completo opcional.

No aplanar grupos para simplificar la barra de pestañas. La barra puede representar el nivel actual o un subconjunto navegable, pero debe mantener una ruta clara a toda la jerarquía.

## 4. Animación integrada

Una capa animada mantiene su ID, nombre, orden y propiedades. Su contenido temporal se representa mediante cels/exposiciones.

Debe contemplar:
- timeline;
- duración/exposición;
- tasa de fotogramas;
- cels;
- onion skin;
- caché de fotogramas compuestos;
- reproducción;
- capas estáticas junto a animadas.

La animación no debe implementarse antes de validar el modelo de documento y la caché de composición.

## 5. Formato nativo `.canvas`

Nombre provisional. Requisitos:
- lectura selectiva;
- escritura incremental;
- transacciones o mecanismo robusto equivalente;
- recuperación tras fallo;
- versionado;
- migración;
- almacenamiento de recursos;
- integridad verificable.

### Alternativas de contenedor
1. ZIP: fácil de inspeccionar e intercambiar, pero puede requerir reempaquetado costoso para actualizaciones pequeñas.
2. SQLite: transacciones, lectura selectiva y archivo único; requiere medir tamaño, fragmentación, rendimiento y estrategia de blobs.
3. Directorio de trabajo: acceso directo por bloque, pero más difícil de compartir y manejar en Android.

La auditoría recomienda investigar SQLite frente a un espacio temporal + empaquetado. **No se considera una decisión cerrada.**

Evaluar SQLite con tiles comprimidos (LZ4/Zstandard como candidatos) y almacenamiento Android mediante Storage Access Framework. Probar recuperación y compactación.

## 6. Undo/redo

Evaluar historial basado en referencias/versiones de tiles y operaciones semánticas. Evitar duplicar tiles completos cuando no cambian. Debe ser posible limitar memoria y conservar una experiencia de undo predecible.

## 7. Intercambio

Prioridad inicial:
- PNG/JPEG;
- OpenRaster básico.

Después:
- PSD/PSB y otros formatos, con soporte por características y limitaciones documentadas.

No prometer preservar efectos, máscaras o modos de fusión que no estén implementados.

## 8. Criterios de aceptación

- Guardar/abrir conserva el árbol y el contenido.
- Una modificación localizada no reescribe innecesariamente todo el documento.
- Recuperación ante cierre simulado.
- Capa estática y capa temporal coexisten en el mismo documento.
- La interfaz no altera la jerarquía real.
