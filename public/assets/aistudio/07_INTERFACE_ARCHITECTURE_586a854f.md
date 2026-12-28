# 07 — ARQUITECTURA DE INTERFAZ

## 1. Filosofía

Interfaz minimalista, con el canvas como protagonista. MyPaint es una referencia de simplicidad. El objetivo no es copiar su interfaz, sino preservar su bajo ruido visual.

## 2. Concepto de pestañas

Hay dos niveles conceptuales:
1. pestañas de documentos;
2. pestañas de capas del documento activo.

El nombre de capa es la prioridad visual. La miniatura es secundaria. Cambiar de pestaña de capa cambia el destino del dibujo, no la visibilidad de las demás capas.

## 3. Modelo y presentación

La barra de pestañas es una vista del árbol de capas, no el modelo de datos. Debe preservar grupos, orden y jerarquía.

### Documentos sencillos
Puede mostrarse una barra de pestañas de capas directa.

### Documentos complejos
Para grupos anidados, máscaras, recortes y decenas de capas, evaluar:
- pestañas del nivel actual;
- breadcrumb de grupo;
- buscador rápido;
- panel desplegable del árbol completo;
- filtros de visibles, bloqueadas o animadas.

No ocultar capas de forma implícita ni perder la ruta de navegación.

## 4. Interacciones

- doble clic o acción directa para renombrar en línea;
- mostrar/ocultar;
- bloquear/desbloquear;
- duplicar;
- eliminar con protección razonable;
- reordenar;
- propiedades;
- acceso a timeline para capas animadas.

Las acciones destructivas deben ser recuperables mediante undo cuando sea viable.

## 5. Paneles y herramientas

- paneles ocultables;
- controles contextuales;
- atajos configurables;
- barras compactas;
- canvas sin obstáculos;
- minimizar controles permanentes.

## 6. Personalización y skins

Separar:
- tema visual;
- layout;
- atajos;
- configuración de herramientas;
- lógica funcional.

Una skin no debe poder alterar la semántica del documento ni del motor.

## 7. Android

Diseñar interacción táctil y stylus propia:
- objetivos táctiles adecuados;
- paneles reordenados;
- controles contextuales;
- evitar depender de hover;
- conservar capacidades profesionales;
- adaptar barras y pestañas al espacio disponible.

## 8. Criterios de aceptación

- El nombre de la capa activa se identifica rápidamente.
- Cambiar capa no altera la visibilidad de otras.
- La jerarquía completa sigue accesible con muchas capas.
- La UI puede ocultar paneles sin cambiar el estado del documento.
- La misma lógica se adapta a escritorio y Android.
