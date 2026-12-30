#pragma once

#include "../tiles/TiledLayerSurface.hpp"
#include "DocumentModel.hpp"

#include <cstdint>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>

struct sqlite3;

namespace studio {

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

// Almacén incremental .canvas basado en SQLite (WAL) + LZ4 + deduplicación CoW + caché LRU acotada.
class CanvasStore {
public:
    explicit CanvasStore(std::size_t ramCacheBudgetBytes = 32ULL * 1024ULL * 1024ULL);
    ~CanvasStore();

    CanvasStore(const CanvasStore&) = delete;
    CanvasStore& operator=(const CanvasStore&) = delete;

    bool openOrCreate(const std::string& dbPath, bool enableWal = true);
    void close();
    bool isOpen() const noexcept { return m_db != nullptr; }
    const std::string& dbPath() const noexcept { return m_dbPath; }

    bool writeMetadata(const DocumentMetadata& meta);
    bool readMetadata(DocumentMetadata& outMeta) const;

    bool saveCustomSurface(int width,
                           int height,
                           const std::string& name,
                           const std::vector<float>& grayscale01);
    bool loadCustomSurface(int& outWidth,
                           int& outHeight,
                           std::string& outName,
                           std::vector<float>& outGrayscale01) const;
    bool clearCustomSurface();

    bool saveLayerTreeAndCels(const std::vector<LayerNode>& layers,
                              const std::vector<FrameCel>& cels);
    bool loadLayerTreeAndCels(std::vector<LayerNode>& outLayers,
                              std::vector<FrameCel>& outCels) const;

    bool beginTransaction();
    bool commitTransaction();
    bool rollbackTransaction();

    bool putTilesBatch(const std::vector<TilePayload>& tiles, bool updateLruCache = true);
    bool getTile(const TileKey& key, std::vector<std::uint8_t>& outRgba, std::uint64_t* outChecksum = nullptr);
    bool loadCelIntoSurface(std::uint64_t celId, TiledLayerSurface& targetSurface);
    bool deleteCelTiles(std::uint64_t celId);

    bool exportAtomicVacuumInto(const std::string& exportPath);
    bool verifyDatabaseIntegrity(std::string& outReport) const;
    std::size_t countCommittedTiles() const;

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
    std::size_t m_ramBudgetBytes = 32ULL * 1024ULL * 1024ULL;
    StoreStats m_stats{};

    std::list<CacheEntry> m_lruList;
    std::unordered_map<LruKey, std::list<CacheEntry>::iterator, LruKeyHash> m_lruMap;
};

} // namespace studio
