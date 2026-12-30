# Mejoras Futuras — Motor de Pinceles

Lista de puntos mejorables identificados durante el desarrollo de la fase del motor de pinceles maduro para futuras iteraciones:

1. **Filtrado piramidal (mipmaps) en puntas bitmap**
   - Generar niveles prefiltrados para puntas secas internas y bitmaps importados (`customTipAlpha` / `customGrainAlpha`) para evitar aliasing o pérdida de nitidez en tamaños extremos (< 8 px o > 160 px).

2. **Paralelización por tiles y optimización SIMD**
   - Procesar múltiples tiles tocados en paralelo y vectorizar el bucle interno de estampado para mantener baja latencia incluso con pinceles de gran formato (240+ px) o dispersión alta.

3. **Simulación húmeda física (acuarela, gouache y óleo)**
   - Evolucionar `wetDilution` y `SmudgeMix` más allá del arrastre de color y halo simple hacia acumulación real de pigmento en bordes (*edge pooling*), secado/humedad por capa, carga de pincel y mezcla sustractiva/empaste.

4. **Pincel Dual (Dual Brush)**
   - Permitir que una segunda punta bitmap module/recorte dinámicamente dentro de la máscara de la punta principal, además de la combinación actual entre textura del lienzo y grano del pincel.

5. **Compatibilidad ampliada en importadores**
   - Decodificar descriptores completos de dinámicas/texturas en `.abr` modernos, añadir soporte para paquetes `.tpl` (*Tool Presets*) de Photoshop y mapear curvas adicionales en `.kpp`/`.sut` (respetando la limitación legal de bloques `.c2f` cifrados).
