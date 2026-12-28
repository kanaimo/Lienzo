# 05 — SISTEMA DE SUPERFICIES Y MATERIALES

## 1. Objetivo

Crear superficies que no sean solo una textura decorativa final. El material debe poder influir en la cobertura, los bordes y el depósito del pincel, manteniendo niveles de coste controlables.

## 2. Modelo de cuatro elementos

1. **Soporte/superficie:** papel, lienzo, grano, porosidad, relieve.
2. **Pincel:** punta, cerdas, irregularidades y textura propia.
3. **Pintura/pigmento:** color, cobertura, depósito, mezcla.
4. **Interacción:** reglas que describen cómo se afectan.

No mezclar estos conceptos en un único mapa o parámetro.

## 3. Mapas posibles

- Color/albedo.
- Height.
- Normal.
- Roughness.
- Porosity.
- Grain.

No todos son obligatorios en todos los materiales. Cada mapa debe tener formato, resolución, espacio de coordenadas y coste documentados.

## 4. Anclaje

Modos previstos:
- documento (predeterminado);
- capa;
- trazo.

El muestreo de superficie debe usar coordenadas coherentes y estables. Si el lienzo se desplaza o rota en pantalla, el material no debe desplazarse con la vista.

## 5. Niveles de interacción

### Ligero
Textura visual y modulación eficiente de cobertura/opacity. Adecuado para Android y trabajo cotidiano.

### Intermedio
Interacción adicional con grano, bordes, depósito y porosidad simplificada.

### Avanzado
Simulaciones más costosas de absorción, difusión o mezcla. Opcionales y no necesarias para el MVP.

## 6. Rendimiento

- Muestreo por tiles.
- Mapas precalculados cuando sea conveniente.
- Caché.
- Procesamiento GPU cuando el coste de transferencia no lo invalide.
- No simular toda la superficie si el trazo solo afecta una región.
- Calidad adaptable al hardware.

## 7. Creación de materiales

Permitir importar o crear materiales desde escaneos/fotografías. Proporcionar herramientas de ajuste para eliminar iluminación desigual, repetición visible y costuras, sin prometer reconstrucción física perfecta.

## 8. Criterios de aceptación

- El material permanece anclado al documento.
- La misma trayectoria produce resultados consistentes con semilla fija.
- El nivel ligero no genera una caída desproporcionada de rendimiento.
- Se puede desactivar la interacción avanzada sin alterar el documento base.
- Los mapas y recursos quedan guardados y versionados.
