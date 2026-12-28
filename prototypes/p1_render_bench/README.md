# P1 — Prototipo de Renderizado y Composición de Tiles (`QQuickRhiItem` vs `QSGRenderNode`)

## Dependencias
- CMake >= 3.21
- Compilador C++20 (MSVC 2022 o MinGW-w64 en Windows 11)
- Qt 6.8 LTS (`Core`, `Gui`, `Quick`, `ShaderTools` solo en compilación)
- En Windows: `psapi.lib` y `dxgi.lib` (incluidas en el Windows SDK)

## Compilación en Windows 11 (PowerShell / x64 Native Tools)

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="C:\Qt\6.8.x\msvc2022_64"
cmake --build build --config Release
```

*(Si usas Qt Creator: abre `CMakeLists.txt`, selecciona el kit `Desktop Qt 6.8.x MSVC2022 64bit` en modo **Release** y compila).*

## Ejecución reproducible

Para correr automáticamente los 8 escenarios (`A`, `B`, `C_full`, `C_partial`, `D_full`, `D_partial`, `E_full`, `E_partial`) en ambas variantes (`QQuickRhiItem` y `QSGRenderNode`) y ambos formatos (`RGBA8` y `RGBA16F`), 2 repeticiones cada uno (4 s por escenario):

```powershell
.\build\Release\p1_render_bench.exe --run-suite --seconds 4 --out ..\results
```

*(Opcional: probar explícitamente el backend Vulkan si Intel lo soporta frente al D3D11 por defecto en Windows)*:

```powershell
$env:QSG_RHI_BACKEND = "vulkan"
.\build\Release\p1_render_bench.exe --run-suite --seconds 4 --out ..\results\vulkan
Remove-Item Env:QSG_RHI_BACKEND
```

## Archivos generados
- `p1_<renderer>_<format>_<scenario>_run<N>.csv`: métricas fotograma a fotograma (frametime, CPU upload, CPU render record, GPU frame time si soportado, dropped frames, RAM de proceso, memoria local DXGI).
- `p1_summary.json`: resumen estadístico con FPS medio, frametime medio, p95, p99, máximo, promedios CPU/GPU y capacidades detectadas.

## Limitaciones conocidas
- `QRhi` usa `Qt6::GuiPrivate` (`<rhi/qrhi.h>`).
- Si la GPU/driver no soporta `QRhi::Timestamps`, `gpu_frame_ms` registra `-1.0` (no disponible) en lugar de un valor inventado.
- En GPUs integradas Intel con memoria compartida, `DXGI_QUERY_VIDEO_MEMORY_INFO` refleja la memoria local reportada por DXGI y puede variar respecto al uso total compartido.
