#pragma once

#include "DocumentTypes.hpp"

#include <cstdint>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>

struct sqlite3;

namespace p4 {

struct StoreStats {
    std::size_t totalCompressedBytes = 0;
    std::size_t totalRawBytes = 0;
    std::size_t storedTileMappings = 0;
    std::size_t uniqueBlocksStored = 0;
    std::size_t cacheHits = 0;
    std::size_t cacheMisses = 0;
    std::size_t cacheEvictions = 0;
    std::size_t residentRamBytes = 0;
};

// Almacén incremental .canvas basado en SQLite (WAL) + LZ4 + bloques deduplicados + caché LRU.
// C++20 puro sin dependencias de Qt (DEC-01).
class CanvasSqliteStore {
public:
    explicit CanvasSqliteStore(std::size_t ramCacheBudgetBytes = 16ULL * 1024ULL * 1024ULL);
    ~CanvasSqliteStore();

    CanvasSqliteStore(const CanvasSqliteStore&) = delete;
    CanvasSqliteStore& operator=(const CanvasSqliteStore&) = delete;

    bool openOrCreate(const std::string& dbPath, bool enableWal = true);
    void close();

    bool writeMetadata(const DocumentMetadata& meta);
    bool readMetadata(DocumentMetadata& outMeta) const;

    bool saveLayerTreeAndCels(const std::vector<LayerNode>& layers,
                              const std::vector<FrameCel>& cels);
    bool loadLayerTreeAndCels(std::vector<LayerNode>& outLayers,
                              std::vector<FrameCel>& outCels) const;

    // Escritura incremental por transacción (deduplica bloques por hash+tamaño para Undo/Cels)
    bool beginTransaction();
    bool commitTransaction();
    bool rollbackTransaction();

    bool putTile(const TileKey& key,
                 int tileSize,
                 const std::uint8_t* rawRgba,
                 std::size_t rawSizeBytes,
                 bool updateLruCache = true);

    bool putTilesBatch(const std::vector<TilePayload>& tiles, bool updateLruCache = true);

    // Lectura selectiva: consulta caché LRU; si no está en RAM, lee SQLite y descomprime con LZ4
    bool getTile(const TileKey& key, std::vector<std::uint8_t>& outRgba, std::uint64_t* outChecksum = nullptr);

    // Exportación atómica limpia (VACUUM INTO) sin depender de -wal / -shm
    bool exportAtomicVacuumInto(const std::string& exportPath);

    // Verificación de integridad SQLite y hashes almacenados
    bool verifyDatabaseIntegrity(std::string& outReport) const;
    std::size_t countCommittedTiles() const;
    std::uint64_t computeCommittedTilesHashDigest() const;

    // Utilidades de prueba de caché y estadísticas
    void setRamCacheBudgetBytes(std::size_t bytes);
    void clearRamCache();
    const StoreStats& stats() const noexcept { return m_stats; }
    std::size_t fileSizeBytes() const;

private:
    struct LruKey {
        std::uint64_t celId = 0;
        int col = 0;
        int row = 0;
        int mipLevel = 0;
        bool operator==(const LruKey& o) const noexcept {
            return celId == o.celId && col == o.col && row == o.row && mipLevel == o.mipLevel;
        }
    };

    struct LruKeyHash {
        std::size_t operator()(const LruKey& k) const noexcept {
            std::uint64_t h = k.celId * 11400714819323198485ULL;
            h ^= static_cast<std::uint64_t>(k.col) * 2654435761ULL;
            h ^= static_cast<std::uint64_t>(k.row) * 2246822519ULL;
            h ^= static_cast<std::uint64_t>(k.mipLevel) * 3266489917ULL;
            return static_cast<std::size_t>(h);
        }
    };

    struct CacheEntry {
        LruKey key{};
        std::vector<std::uint8_t> rgba;
    };

    bool initSchema();
    void cacheInsert(const LruKey& key, std::vector<std::uint8_t> rgba);
    void evictIfNeeded();

    sqlite3* m_db = nullptr;
    std::string m_dbPath;
    std::size_t m_ramBudgetBytes = 16ULL * 1024ULL * 1024ULL;
    StoreStats m_stats{};

    std::list<CacheEntry> m_lruList;
    std::unordered_map<LruKey, std::list<CacheEntry>::iterator, LruKeyHash> m_lruMap;
};

} // namespace p4
