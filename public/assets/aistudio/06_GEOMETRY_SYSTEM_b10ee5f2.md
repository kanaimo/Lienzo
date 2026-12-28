# 06 — SISTEMA DE REGLAS Y GEOMETRÍA

## 1. Objetivo

Diseñar una arquitectura modular de reglas de dibujo que pueda crecer desde ayudas simples hasta sistemas de perspectiva y proyección 360°.

## 2. Separación conceptual

Distinguir:
- geometría matemática;
- proyección/transformación;
- representación visual de guías;
- interacción y ajuste (*snapping*);
- integración con el motor de trazos.

Las reglas no deben estar implementadas directamente dentro de QML ni depender de la apariencia de sus controles.

## 3. Tipos previstos

### Básicos
- regla lineal;
- paralelas;
- elipse;
- simetría;
- guías y cuadrículas.

### Perspectiva
- uno, dos y tres puntos;
- puntos de fuga;
- perspectiva curvilínea;
- cilíndrica;
- cónica.

### Proyección y 360°
- proyección equirectangular;
- guías de esfera;
- meridianos y paralelos;
- referencias para horizonte y polos;
- herramientas de orientación espacial.

## 4. Modelo extensible

Cada regla debe declarar:
- tipo y versión;
- parámetros;
- sistema de coordenadas;
- transformaciones;
- comportamiento de snapping;
- representación;
- restricciones;
- serialización.

El motor de dibujo consulta una interfaz geométrica para obtener restricciones o trayectorias sugeridas. No debe conocer detalles visuales del widget.

## 5. Coordenadas

Distinguir coordenadas de pantalla, viewport y documento. Para equirectangular, definir explícitamente la relación entre píxeles, longitud y latitud, convenciones de orientación y tratamiento de polos. No asumir que una regla lineal en pantalla equivale a una línea recta sobre la esfera.

## 6. Desarrollo por etapas

MVP:
- regla lineal;
- paralelas;
- elipse;
- simetría simple.

Etapa posterior:
- puntos de fuga y perspectivas convencionales.

Etapa avanzada:
- curvilínea, cilíndrica, cónica y equirectangular/360°.

## 7. Pruebas

- pruebas matemáticas independientes de la UI;
- snapping con tolerancias configurables;
- transformaciones zoom/pan/rotación;
- serialización y reapertura;
- casos límite cerca de polos y discontinuidad de la costura equirectangular.
