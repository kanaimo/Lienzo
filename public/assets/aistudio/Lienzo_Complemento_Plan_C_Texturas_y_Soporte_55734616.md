# LIENZO — Complemento del Plan C: sistema de texturas y soporte del canvas

## Propósito

Esta instrucción complementa el Plan C y la secuencia de soporte global/interfaz. No es una arquitectura independiente ni una solicitud para reescribir lo que ya funciona. Inspecciona el estado actual del Plan C e implementa únicamente las carencias reales.

## 1. Decisión aprobada: soporte global

Cada documento tendrá un único soporte físico principal compartido por todas sus capas.

- Se configura al crear el documento.
- Se puede modificar mientras el documento está vacío.
- Cuando existen trazos rasterizados, se bloquean los cambios que alteren el comportamiento físico de los trazos.
- Crear o duplicar capas no desbloquea el soporte.
- Los pinceles pueden ignorarlo o interactuar con él según su configuración.
- La apariencia visual del papel se mantiene separada de su comportamiento físico.

La decisión debe reflejarse en el modelo de datos y en la persistencia `.canvas`. No implementar soportes físicos independientes por capa.

## 2. Diferenciar las texturas

### A. Textura visual

La textura que se percibe al mirar el papel o lienzo: fibra, grano, relieve visual, variaciones sutiles de luminosidad y aspecto de papel liso, prensado, rugoso, algodón o lienzo.

Debe poder modificarse sin alterar los trazos existentes cuando el cambio sea exclusivamente visual.

### B. Textura de interacción

Información que utiliza el motor para modificar la deposición del material: cobertura, interrupciones en bordes, distribución del pigmento, absorción, densidad e influencia del relieve sobre el contacto del pincel.

No debe ser una simple imagen superpuesta al resultado final. Debe intervenir en la generación del trazo cuando el perfil del pincel lo permita.

### C. Relación entre ambas

Pueden compartir recursos o derivar mapas de una misma fuente, pero no deben estar acopladas de forma que cambiar el aspecto visual altere accidentalmente los resultados físicos.

El usuario debe poder mostrar un papel visualmente rugoso sin que todos los pinceles respondan necesariamente a esa rugosidad. También debe poder utilizar una superficie de interacción aunque su representación visual sea discreta.

## 3. Recursos de superficie

Inspeccionar qué mapas y recursos introdujo realmente el Plan C. La arquitectura debe poder representar, cuando sean necesarios:

- **Grain:** grano o irregularidad.
- **Height:** altura o relieve.
- **Normal:** orientación superficial derivada del relieve.
- **Roughness:** rugosidad.
- **Porosity:** porosidad.
- **Absorption:** absorción.
- **Color:** variación cromática visual.

No todos los soportes necesitan todos los mapas. Evitar mapas redundantes y configuraciones complejas para superficies sencillas. Permitir reutilizar recursos entre documentos sin duplicar innecesariamente datos en memoria.

## 4. Configuración del soporte

Permitir configurar tipo de soporte, textura/recurso personalizado, escala, rotación, intensidad, contraste, inversión, desplazamiento, anclaje al documento, visibilidad de textura visual y comportamiento de interacción.

La escala y el desplazamiento deben ser coherentes al hacer zoom, desplazarse por el canvas o dibujar en distintas zonas. La textura no debe quedar anclada accidentalmente a la pantalla.

Distinguir coordenadas de pantalla, documento y recurso de textura.

## 5. Interacción con los pinceles

Como mínimo, admitir:

1. Ignorar el soporte.
2. Modificar los bordes del trazo.
3. Modificar la deposición del material.
4. Modificar bordes y deposición.

La influencia debe ser configurable y no exagerada por defecto. No todos los pinceles deben adquirir automáticamente una apariencia granulada.

Comportamientos objetivo:
- Tinta: bordes relativamente limpios, con posible interacción de absorción.
- Grafito: grano que produce cobertura irregular.
- Tiza/pastel: pequeñas zonas sin cubrir que revelan el soporte.
- Pincel digital suave: puede ignorar el soporte.

Son objetivos de comportamiento, no una obligación de implementar simulaciones físicas completas.

## 6. Texturas personalizadas

Permitir importar imágenes como recursos de superficie. Considerar:

- Imágenes tileables y no perfectamente repetibles.
- Escala y rotación.
- Repetición y continuidad.
- Costuras y bordes.
- Mipmaps u otra solución contra aliasing.
- Diferentes resoluciones.
- Recursos compartidos entre documentos.

Evitar que una textura de alta resolución obligue a mantener múltiples copias innecesarias en RAM y GPU.

No asumir que una imagen importada contiene mapas físicos completos. Una imagen RGB puede utilizarse como textura visual y, opcionalmente, como fuente de una representación aproximada de grano, indicando que es una aproximación.

## 7. Continuidad espacial y canvas infinito

La textura debe permanecer estable en el espacio del documento.

Al desplazarse o hacer zoom:
- No debe moverse con la pantalla.
- No debe reiniciarse en cada tile.
- No debe presentar costuras visibles entre tiles.
- No debe cambiar arbitrariamente de escala.
- Los trazos deben consultar la misma superficie global.

Probar límites entre tiles y zonas alejadas del origen. Si las coordenadas pueden perder precisión a grandes distancias, documentar y corregir el problema.

## 8. Rendimiento

La interacción con la superficie no debe convertirse en una operación costosa por dab. Priorizar muestreo eficiente, caché, mipmaps, reutilización, procesamiento incremental y ausencia de cálculos redundantes.

Tener en cuenta GPU integrada y Android. Medir el coste de pinceles con y sin interacción con el soporte. No sacrificar la respuesta del stylus por efectos secundarios.

## 9. Persistencia

Comprobar que `.canvas` conserva:

- Identidad del soporte.
- Configuración física.
- Recursos asociados o referencias.
- Parámetros de textura.
- Configuración visual.
- Anclaje espacial.
- Compatibilidad de versión.

Los recursos externos no deben depender silenciosamente de rutas locales que puedan desaparecer. Determinar si conviene incrustarlos en el documento o usar recursos compartidos con empaquetado. No romper la compatibilidad con documentos anteriores.

## 10. Pruebas visuales

Entregar comparaciones reales producidas por el motor:

- Papel liso frente a rugoso.
- Grafito con y sin interacción de grano.
- Tiza/pastel con y sin interacción.
- Tinta con absorción.
- Pincel que ignora el soporte.
- Cambio de apariencia visual sin modificar trazos.
- Continuidad entre tiles.
- Guardado y reapertura del documento.

No bastan pruebas matemáticas aisladas.

## 11. Entregables

Antes de implementar, identificar qué elementos del Plan C ya cubren estas necesidades y qué falta.

Después:
1. Presentar los cambios arquitectónicos necesarios.
2. Implementar únicamente lo que falte.
3. Añadir pruebas funcionales y de rendimiento.
4. Entregar capturas y comparaciones visuales.
5. Documentar aproximaciones y limitaciones.

No avanzar todavía con el Plan D de importación avanzada de pinceles. No introducir simulación completa de fluidos, pigmentos o física del papel sin una justificación clara de calidad y rendimiento.

**Objetivo final:** que el soporte sea una parte coherente del documento y que su textura pueda influir de manera real, configurable y eficiente en los pinceles, sin convertirse en una simple capa decorativa ni imponer efectos innecesarios a todos los trazos.
