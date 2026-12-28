# P2 — Prototipo de Entrada de Stylus en Windows (`WM_POINTER` vs `Wintab`)

## Dependencias
- CMake >= 3.21
- Compilador C++20 (MSVC 2022 o MinGW-w64)
- Qt 6.8 LTS (`Core`, `Gui`, `Quick`)
- En Windows: `user32.lib` (`GetPointerPenInfo`, `GetPointerPenInfoHistory`), y carga dinámica de `Wintab32.dll` si el controlador UGEE la instala.

## Compilación en Windows 11

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="C:\Qt\6.8.x\msvc2022_64"
cmake --build build --config Release
```

## Cómo comparar ambas rutas en la tableta UGEE 1600

### Ruta A — Windows Ink / `WM_POINTER` (predeterminado en Qt 6)
```powershell
.\build\Release\p2_stylus_probe.exe --out ..\results
```
Registra simultáneamente:
- `Qt_WM_POINTER` (lo que entrega Qt 6 al `QQuickItem`).
- `Win32_Raw_WM_POINTER` (lo que entrega Windows directamente vía `WM_POINTER*` y `GetPointerPenInfoHistory`, revelando cuántas muestras históricas agrupa Windows).

### Ruta B — Wintab (si el controlador UGEE dispone de `Wintab32.dll`)
```powershell
.\build\Release\p2_stylus_probe.exe -platform windows:nowmpointer --wintab --out ..\results
```
Registra simultáneamente:
- `Qt_Wintab` (lo que entrega Qt 6 cuando se fuerza `nowmpointer`).
- `Win32_Raw_Wintab` (paquetes directos leídos vía `WTPacket` de `Wintab32.dll`).

## Secuencia de pruebas recomendada en la UI
Para cada ruta (`wm_pointer` y `wintab`), selecciona en el desplegable y ejecuta:
1. `slow` — 3 trazos lentos largos.
2. `fast` — 5 trazos rápidos cruzando la pantalla.
3. `zigzag` — cambios bruscos de dirección.
4. `circle` — círculos continuos rápidos.
5. `pressure_ramp` — presión desde contacto mínimo hasta máximo y vuelta a 0.
6. `tilt_twist` — inclinar el lápiz en varios ángulos y girar el cuerpo del lápiz.
7. `hover_buttons` — mover el lápiz sobre la superficie sin tocar y pulsar botones laterales / borrador.

Al terminar cada ruta, pulsa **Exportar CSV/JSON**.

## Limitaciones conocidas
- `presented_ts_us` corresponde al momento en que `QQuickWindow::frameSwapped` termina en software (**latencia interna del pipeline**), **no** a la latencia física completa lápiz-fotón de pantalla.
- Los ejes que el dispositivo/controlador no soporte se exportan como `N/A` en CSV (o `false` en capacidades del JSON), nunca convertidos a `0.0`.
