# 02 — SISTEMA DE ENTRADA DE TABLETAS Y STYLUS

## 1. Objetivo

Capturar datos de lápiz de forma fiable en Windows, Linux y Android, normalizarlos y entregarlos al motor de dibujo sin que QML procese cada muestra.

## 2. Arquitectura

`Platform Adapter` → `RawInputSample` → `InputNormalizer` → `InputQueue` → `Brush Engine`

El adaptador específico de plataforma conserva la información original. El normalizador añade unidades y convenciones comunes sin destruir los valores crudos.

## 3. Modelo de muestra

Campos propuestos:
- posición X/Y en coordenadas de dispositivo y documento cuando corresponda;
- timestamp monotónico;
- presión;
- tilt X/Y;
- azimuth;
- twist/rotación axial;
- presión tangencial;
- distancia de hover;
- tipo de herramienta (lápiz/borrador/otro);
- botones;
- identificador de dispositivo;
- capacidades declaradas/detectadas;
- flags de disponibilidad y validez para cada eje.

**Regla:** `unavailable` no equivale a `0`. Un eje que no existe debe quedar marcado como no disponible.

## 4. Datos crudos y normalizados

Conservar ambos:
- `RawInputSample`: datos tal como llegan desde la API.
- `NormalizedInputSample`: unidades y convenciones internas.

La normalización debe documentar:
- rangos;
- orientación de ejes;
- sistema de coordenadas;
- timestamp;
- conversiones;
- filtrado aplicado.

No aplicar suavizado irreversible en el adaptador. El filtrado debe ser configurable y medible.

## 5. Adaptadores por plataforma

### Windows
Investigar Windows Ink/WM_POINTER y Wintab como posible alternativa. Comprobar interacción con gestos del sistema, presión, tilt, hover, botones y latencia. No asumir que todos los fabricantes se comportan igual.

### Linux
Probar X11/XInput2 y Wayland/libinput/tablet protocol. Registrar diferencias por compositor, servidor gráfico y dispositivo. No afirmar que una capacidad está soportada en Linux en general sin indicar el entorno probado.

### Android
Comparar QTabletEvent con captura nativa MotionEvent. Verificar:
- muestras históricas;
- pressure;
- AXIS_TILT;
- AXIS_ORIENTATION;
- hover/distance;
- tool type;
- frecuencia de eventos.

Si Qt pierde datos necesarios, evaluar un puente JNI/Kotlin limitado a captura y conversión de eventos. Investigar por separado si Android Low-Latency Graphics puede convivir con Qt; no asumir que CanvasFrontBufferedRenderer se integra sin conflicto.

## 6. Diagnóstico de dispositivo

La aplicación debe poder mostrar:
- ejes disponibles;
- rango observado;
- frecuencia de eventos;
- muestras por evento;
- datos de hover;
- presión mínima/máxima observada;
- dispositivo y plataforma;
- advertencias de controlador.

No guardar identificadores personales o datos innecesarios.

## 7. Latencia

Medir por etapas:
1. evento recibido;
2. normalización completada;
3. actualización de trazo;
4. datos enviados a render;
5. frame presentado, cuando sea medible.

Separar latencia de software de latencia física lápiz-pantalla. Si no se puede medir la latencia física directamente, decirlo y usar una metodología aproximada documentada.

## 8. Criterios de aceptación P2

- No confundir eje ausente con cero.
- Registrar timestamps monotónicos.
- Capturar muestras históricas cuando la API las exponga.
- Diagnóstico muestra capacidades reales.
- Trazos rápidos no presentan huecos atribuibles al descarte de muestras en pruebas controladas.
- Se generan mediciones comparables entre plataformas.
- La UI no bloquea la ruta de entrada.

## 9. Hardware de prueba

Pendiente de inventario del usuario. No asumir modelo de UGEE ni especificaciones de Android hasta confirmación.
