# Prototipo P4 — Formato `.canvas` (SQLite 3.55.0 WAL + LZ4 1.10.0 + Caché LRU)

Prototipo de la **Fase 1** para validar persistencia incremental, caché de memoria acotada y recuperación ante fallos:
- **SQLite 3.55.0** (Dominio Público, compilado desde código fuente para no depender del SQLite del sistema en Android) en modo **WAL** (`journal_mode=WAL`, `synchronous=NORMAL`).
- **LZ4 1.10.0** (BSD 2-Clause, únicamente `lib/lz4.c` y `lib/lz4.h`, sin utilidades GPL) con deduplicación de bloques (`Copy-on-Write`) compartida entre *cels* de animación e historial.
- **Pruebas ejecutadas automáticamente:**
  1. Documento de **2,000 *tiles* de 256×256** (`500 MB` sin comprimir) con jerarquía de **grupos anidados**, **capa estática** y **capa animada** coexistiendo.
  2. Guardado incremental localizado del **5 %** (100 *tiles*) sin reescribir el resto.
  3. Límite estricto de **caché LRU de 16 MB** trabajando sobre 500 MB de *tiles* (expulsión y recarga verificada con checksum).
  4. Exportación atómica mediante **`VACUUM INTO`** (flujo seguro para Android *Scoped Storage*).
  5. Comparativa real entre *tiles* de **256×256** y **512×512**.
  6. **10 cierres abruptos reales del proceso** (`TerminateProcess` / `SIGKILL`) a mitad de transacción sin confirmar, verificando integridad total y cero fugas de datos incompletos.
