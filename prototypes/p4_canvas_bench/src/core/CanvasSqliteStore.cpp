#include "CanvasSqliteStore.hpp"

#include "lz4.h"
#include "sqlite3.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <sstream>

namespace p4 {

std::uint64_t fnv1a64(const std::uint8_t* data, std::size_t len) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    for (std::size_t i = 0; i < len; ++i) {
        h ^= static_cast<std::uint64_t>(data[i]);
        h *= 1099511628211ULL;
    }
    return h;
}

std::vector<std::uint8_t> generateRealisticTile(int tileSize, int col, int row, std::uint64_t versionSeed) {
    const std::size_t totalBytes = static_cast<std::size_t>(tileSize) * static_cast<std::size_t>(tileSize) * 4ULL;
    std::vector<std::uint8_t> buf(totalBytes);

    // Fondo papel cálido + 3 trazos sintéticos suaves (compresibilidad realista de ilustración, no ceros ni ruido blanco)
    const float cx1 = static_cast<float>((col * 53 + versionSeed * 19) % tileSize);
    const float cy1 = static_cast<float>((row * 71 + versionSeed * 29) % tileSize);
    const float rad = static_cast<float>(tileSize) * 0.28f;

    const std::uint8_t inkR = static_cast<std::uint8_t>(30 + ((col * 37 + versionSeed * 13) % 180));
    const std::uint8_t inkG = static_cast<std::uint8_t>(40 + ((row * 41 + versionSeed * 23) % 170));
    const std::uint8_t inkB = static_cast<std::uint8_t>(60 + (((col + row) * 29 + versionSeed * 7) % 160));

    for (int y = 0; y < tileSize; ++y) {
        for (int x = 0; x < tileSize; ++x) {
            const std::size_t off = (static_cast<std::size_t>(y) * static_cast<std::size_t>(tileSize) + static_cast<std::size_t>(x)) * 4ULL;
            // Textura sutil determinista de papel
            const std::uint8_t grain = static_cast<std::uint8_t>(((x * 7 ^ y * 13) + static_cast<int>(versionSeed)) & 3);
            std::uint8_t r = static_cast<std::uint8_t>(244 - grain);
            std::uint8_t g = static_cast<std::uint8_t>(241 - grain);
            std::uint8_t b = static_cast<std::uint8_t>(234 - grain);

            const float dx = static_cast<float>(x) - cx1;
            const float dy = static_cast<float>(y) - cy1;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < rad) {
                const float alpha = 1.0f - (d / rad);
                const float a = alpha * alpha;
                r = static_cast<std::uint8_t>(r * (1.0f - a) + inkR * a);
                g = static_cast<std::uint8_t>(g * (1.0f - a) + inkG * a);
                b = static_cast<std::uint8_t>(b * (1.0f - a) + inkB * a);
            } else if (((x + y * 2 + static_cast<int>(versionSeed * 5)) & 127) < 10) {
                // Trazo diagonal secundario
                r = inkR;
                g = inkG;
                b = inkB;
            }

            buf[off + 0] = r;
            buf[off + 1] = g;
            buf[off + 2] = b;
            buf[off + 3] = 255;
        }
    }
    return buf;
}

CanvasSqliteStore::CanvasSqliteStore(std::size_t ramCacheBudgetBytes)
    : m_ramBudgetBytes(std::max<std::size_t>(ramCacheBudgetBytes, 1024ULL * 1024ULL)) {}

CanvasSqliteStore::~CanvasSqliteStore() {
    close();
}

bool CanvasSqliteStore::openOrCreate(const std::string& dbPath, bool enableWal) {
    close();
    m_dbPath = dbPath;

    if (sqlite3_open_v2(dbPath.c_str(), &m_db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
        close();
        return false;
    }

    sqlite3_busy_timeout(m_db, 5000);

    if (enableWal) {
        sqlite3_exec(m_db, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr);
        sqlite3_exec(m_db, "PRAGMA synchronous=NORMAL;", nullptr, nullptr, nullptr);
    } else {
        sqlite3_exec(m_db, "PRAGMA journal_mode=DELETE;", nullptr, nullptr, nullptr);
    }
    sqlite3_exec(m_db, "PRAGMA temp_store=MEMORY;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "PRAGMA foreign_keys=ON;", nullptr, nullptr, nullptr);

    return initSchema();
}

void CanvasSqliteStore::close() {
    clearRamCache();
    if (m_db) {
        sqlite3_close_v2(m_db);
        m_db = nullptr;
    }
}

bool CanvasSqliteStore::initSchema() {
    if (!m_db) return false;
    const char* sql = R"SQL(
        CREATE TABLE IF NOT EXISTS doc_meta (
            id INTEGER PRIMARY KEY CHECK (id = 1),
            schema_version INTEGER NOT NULL,
            doc_uuid TEXT NOT NULL,
            name TEXT NOT NULL,
            width_px INTEGER NOT NULL,
            height_px INTEGER NOT NULL,
            tile_size INTEGER NOT NULL,
            pixel_format TEXT NOT NULL,
            color_profile TEXT NOT NULL,
            fps REAL NOT NULL,
            frame_count INTEGER NOT NULL
        );

        CREATE TABLE IF NOT EXISTS layers (
            id INTEGER PRIMARY KEY,
            parent_id INTEGER NOT NULL,
            sort_order INTEGER NOT NULL,
            name TEXT NOT NULL,
            kind INTEGER NOT NULL,
            visible INTEGER NOT NULL,
            locked INTEGER NOT NULL,
            opacity REAL NOT NULL,
            blend_mode TEXT NOT NULL
        );

        CREATE TABLE IF NOT EXISTS cels (
            cel_id INTEGER PRIMARY KEY,
            layer_id INTEGER NOT NULL,
            frame_start INTEGER NOT NULL,
            exposure_frames INTEGER NOT NULL,
            label TEXT NOT NULL
        );

        CREATE TABLE IF NOT EXISTS tile_blocks (
            block_hash INTEGER NOT NULL,
            raw_size INTEGER NOT NULL,
            compressed_size INTEGER NOT NULL,
            codec TEXT NOT NULL,
            data BLOB NOT NULL,
            PRIMARY KEY (block_hash, raw_size)
        );

        CREATE TABLE IF NOT EXISTS tile_map (
            cel_id INTEGER NOT NULL,
            col INTEGER NOT NULL,
            row INTEGER NOT NULL,
            mip_level INTEGER NOT NULL,
            tile_size INTEGER NOT NULL,
            block_hash INTEGER NOT NULL,
            raw_size INTEGER NOT NULL,
            PRIMARY KEY (cel_id, col, row, mip_level)
        );
    )SQL";

    char* errMsg = nullptr;
    const int rc = sqlite3_exec(m_db, sql, nullptr, nullptr, &errMsg);
    if (errMsg) {
        sqlite3_free(errMsg);
    }
    return rc == SQLITE_OK;
}

bool CanvasSqliteStore::writeMetadata(const DocumentMetadata& meta) {
    if (!m_db) return false;
    const char* sql = R"SQL(
        INSERT OR REPLACE INTO doc_meta
        (id, schema_version, doc_uuid, name, width_px, height_px, tile_size, pixel_format, color_profile, fps, frame_count)
        VALUES (1, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);
    )SQL";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    const std::string fmtStr = toString(meta.pixelFormat);
    sqlite3_bind_int(stmt, 1, meta.schemaVersion);
    sqlite3_bind_text(stmt, 2, meta.docUuid.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, meta.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, meta.logicalWidthPx);
    sqlite3_bind_int(stmt, 5, meta.logicalHeightPx);
    sqlite3_bind_int(stmt, 6, meta.tileSize);
    sqlite3_bind_text(stmt, 7, fmtStr.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 8, meta.colorProfile.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 9, meta.fps);
    sqlite3_bind_int(stmt, 10, meta.frameCount);

    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

bool CanvasSqliteStore::readMetadata(DocumentMetadata& outMeta) const {
    if (!m_db) return false;
    const char* sql = R"SQL(
        SELECT schema_version, doc_uuid, name, width_px, height_px, tile_size, pixel_format, color_profile, fps, frame_count
        FROM doc_meta WHERE id = 1;
    )SQL";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        outMeta.schemaVersion = sqlite3_column_int(stmt, 0);
        outMeta.docUuid = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        outMeta.name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        outMeta.logicalWidthPx = sqlite3_column_int(stmt, 3);
        outMeta.logicalHeightPx = sqlite3_column_int(stmt, 4);
        outMeta.tileSize = sqlite3_column_int(stmt, 5);
        const char* fmt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
        outMeta.pixelFormat = (fmt && std::string(fmt) == "RGBA16F") ? TilePixelFormat::RGBA16F : TilePixelFormat::RGBA8;
        outMeta.colorProfile = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7));
        outMeta.fps = sqlite3_column_double(stmt, 8);
        outMeta.frameCount = sqlite3_column_int(stmt, 9);
        ok = true;
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool CanvasSqliteStore::saveLayerTreeAndCels(const std::vector<LayerNode>& layers,
                                             const std::vector<FrameCel>& cels) {
    if (!m_db) return false;
    if (!beginTransaction()) return false;

    sqlite3_exec(m_db, "DELETE FROM layers; DELETE FROM cels;", nullptr, nullptr, nullptr);

    const char* lSql = R"SQL(
        INSERT INTO layers (id, parent_id, sort_order, name, kind, visible, locked, opacity, blend_mode)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);
    )SQL";
    sqlite3_stmt* lStmt = nullptr;
    if (sqlite3_prepare_v2(m_db, lSql, -1, &lStmt, nullptr) != SQLITE_OK) {
        rollbackTransaction();
        return false;
    }

    for (const auto& l : layers) {
        sqlite3_bind_int64(lStmt, 1, static_cast<sqlite3_int64>(l.id));
        sqlite3_bind_int64(lStmt, 2, static_cast<sqlite3_int64>(l.parentId));
        sqlite3_bind_int(lStmt, 3, l.sortOrder);
        sqlite3_bind_text(lStmt, 4, l.name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(lStmt, 5, static_cast<int>(l.kind));
        sqlite3_bind_int(lStmt, 6, l.visible ? 1 : 0);
        sqlite3_bind_int(lStmt, 7, l.locked ? 1 : 0);
        sqlite3_bind_double(lStmt, 8, l.opacity);
        sqlite3_bind_text(lStmt, 9, l.blendMode.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(lStmt) != SQLITE_DONE) {
            sqlite3_finalize(lStmt);
            rollbackTransaction();
            return false;
        }
        sqlite3_reset(lStmt);
    }
    sqlite3_finalize(lStmt);

    const char* cSql = R"SQL(
        INSERT INTO cels (cel_id, layer_id, frame_start, exposure_frames, label)
        VALUES (?, ?, ?, ?, ?);
    )SQL";
    sqlite3_stmt* cStmt = nullptr;
    if (sqlite3_prepare_v2(m_db, cSql, -1, &cStmt, nullptr) != SQLITE_OK) {
        rollbackTransaction();
        return false;
    }

    for (const auto& c : cels) {
        sqlite3_bind_int64(cStmt, 1, static_cast<sqlite3_int64>(c.celId));
        sqlite3_bind_int64(cStmt, 2, static_cast<sqlite3_int64>(c.layerId));
        sqlite3_bind_int(cStmt, 3, c.frameStart);
        sqlite3_bind_int(cStmt, 4, c.exposureFrames);
        sqlite3_bind_text(cStmt, 5, c.label.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(cStmt) != SQLITE_DONE) {
            sqlite3_finalize(cStmt);
            rollbackTransaction();
            return false;
        }
        sqlite3_reset(cStmt);
    }
    sqlite3_finalize(cStmt);

    return commitTransaction();
}

bool CanvasSqliteStore::loadLayerTreeAndCels(std::vector<LayerNode>& outLayers,
                                             std::vector<FrameCel>& outCels) const {
    if (!m_db) return false;
    outLayers.clear();
    outCels.clear();

    const char* lSql = "SELECT id, parent_id, sort_order, name, kind, visible, locked, opacity, blend_mode FROM layers ORDER BY sort_order ASC, id ASC;";
    sqlite3_stmt* lStmt = nullptr;
    if (sqlite3_prepare_v2(m_db, lSql, -1, &lStmt, nullptr) != SQLITE_OK) return false;
    while (sqlite3_step(lStmt) == SQLITE_ROW) {
        LayerNode l{};
        l.id = static_cast<std::uint64_t>(sqlite3_column_int64(lStmt, 0));
        l.parentId = static_cast<std::uint64_t>(sqlite3_column_int64(lStmt, 1));
        l.sortOrder = sqlite3_column_int(lStmt, 2);
        l.name = reinterpret_cast<const char*>(sqlite3_column_text(lStmt, 3));
        l.kind = static_cast<LayerKind>(sqlite3_column_int(lStmt, 4));
        l.visible = sqlite3_column_int(lStmt, 5) != 0;
        l.locked = sqlite3_column_int(lStmt, 6) != 0;
        l.opacity = sqlite3_column_double(lStmt, 7);
        l.blendMode = reinterpret_cast<const char*>(sqlite3_column_text(lStmt, 8));
        outLayers.push_back(std::move(l));
    }
    sqlite3_finalize(lStmt);

    const char* cSql = "SELECT cel_id, layer_id, frame_start, exposure_frames, label FROM cels ORDER BY frame_start ASC, cel_id ASC;";
    sqlite3_stmt* cStmt = nullptr;
    if (sqlite3_prepare_v2(m_db, cSql, -1, &cStmt, nullptr) != SQLITE_OK) return false;
    while (sqlite3_step(cStmt) == SQLITE_ROW) {
        FrameCel c{};
        c.celId = static_cast<std::uint64_t>(sqlite3_column_int64(cStmt, 0));
        c.layerId = static_cast<std::uint64_t>(sqlite3_column_int64(cStmt, 1));
        c.frameStart = sqlite3_column_int(cStmt, 2);
        c.exposureFrames = sqlite3_column_int(cStmt, 3);
        c.label = reinterpret_cast<const char*>(sqlite3_column_text(cStmt, 4));
        outCels.push_back(std::move(c));
    }
    sqlite3_finalize(cStmt);
    return true;
}

bool CanvasSqliteStore::beginTransaction() {
    if (!m_db) return false;
    return sqlite3_exec(m_db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) == SQLITE_OK;
}

bool CanvasSqliteStore::commitTransaction() {
    if (!m_db) return false;
    return sqlite3_exec(m_db, "COMMIT;", nullptr, nullptr, nullptr) == SQLITE_OK;
}

bool CanvasSqliteStore::rollbackTransaction() {
    if (!m_db) return false;
    return sqlite3_exec(m_db, "ROLLBACK;", nullptr, nullptr, nullptr) == SQLITE_OK;
}

bool CanvasSqliteStore::putTile(const TileKey& key,
                                int tileSize,
                                const std::uint8_t* rawRgba,
                                std::size_t rawSizeBytes,
                                bool updateLruCache) {
    TilePayload p{};
    p.key = key;
    p.tileSize = tileSize;
    p.rgba.assign(rawRgba, rawRgba + rawSizeBytes);
    std::vector<TilePayload> one;
    one.push_back(std::move(p));
    return putTilesBatch(one, updateLruCache);
}

bool CanvasSqliteStore::putTilesBatch(const std::vector<TilePayload>& tiles, bool updateLruCache) {
    if (!m_db || tiles.empty()) return false;

    const char* blockSql = R"SQL(
        INSERT OR IGNORE INTO tile_blocks (block_hash, raw_size, compressed_size, codec, data)
        VALUES (?, ?, ?, 'lz4', ?);
    )SQL";
    const char* mapSql = R"SQL(
        INSERT OR REPLACE INTO tile_map (cel_id, col, row, mip_level, tile_size, block_hash, raw_size)
        VALUES (?, ?, ?, ?, ?, ?, ?);
    )SQL";

    sqlite3_stmt* blockStmt = nullptr;
    sqlite3_stmt* mapStmt = nullptr;
    if (sqlite3_prepare_v2(m_db, blockSql, -1, &blockStmt, nullptr) != SQLITE_OK) return false;
    if (sqlite3_prepare_v2(m_db, mapSql, -1, &mapStmt, nullptr) != SQLITE_OK) {
        sqlite3_finalize(blockStmt);
        return false;
    }

    std::vector<char> compBuf;
    for (const auto& t : tiles) {
        const int rawBytes = static_cast<int>(t.rgba.size());
        const int maxComp = LZ4_compressBound(rawBytes);
        compBuf.resize(static_cast<std::size_t>(maxComp));
        const int compBytes = LZ4_compress_default(
            reinterpret_cast<const char*>(t.rgba.data()),
            compBuf.data(),
            rawBytes,
            maxComp);
        if (compBytes <= 0) {
            sqlite3_finalize(blockStmt);
            sqlite3_finalize(mapStmt);
            return false;
        }

        const std::uint64_t hash = fnv1a64(t.rgba.data(), t.rgba.size());
        const sqlite3_int64 sqlHash = static_cast<sqlite3_int64>(hash);

        sqlite3_bind_int64(blockStmt, 1, sqlHash);
        sqlite3_bind_int(blockStmt, 2, rawBytes);
        sqlite3_bind_int(blockStmt, 3, compBytes);
        sqlite3_bind_blob(blockStmt, 4, compBuf.data(), compBytes, SQLITE_TRANSIENT);
        if (sqlite3_step(blockStmt) != SQLITE_DONE) {
            sqlite3_finalize(blockStmt);
            sqlite3_finalize(mapStmt);
            return false;
        }
        if (sqlite3_changes(m_db) > 0) {
            ++m_stats.uniqueBlocksStored;
            m_stats.totalCompressedBytes += static_cast<std::size_t>(compBytes);
        }
        sqlite3_reset(blockStmt);

        sqlite3_bind_int64(mapStmt, 1, static_cast<sqlite3_int64>(t.key.celId));
        sqlite3_bind_int(mapStmt, 2, t.key.col);
        sqlite3_bind_int(mapStmt, 3, t.key.row);
        sqlite3_bind_int(mapStmt, 4, t.key.mipLevel);
        sqlite3_bind_int(mapStmt, 5, t.tileSize);
        sqlite3_bind_int64(mapStmt, 6, sqlHash);
        sqlite3_bind_int(mapStmt, 7, rawBytes);
        if (sqlite3_step(mapStmt) != SQLITE_DONE) {
            sqlite3_finalize(blockStmt);
            sqlite3_finalize(mapStmt);
            return false;
        }
        sqlite3_reset(mapStmt);

        ++m_stats.storedTileMappings;
        m_stats.totalRawBytes += static_cast<std::size_t>(rawBytes);

        if (updateLruCache) {
            LruKey lk{t.key.celId, t.key.col, t.key.row, t.key.mipLevel};
            cacheInsert(lk, t.rgba);
        }
    }

    sqlite3_finalize(blockStmt);
    sqlite3_finalize(mapStmt);
    return true;
}

bool CanvasSqliteStore::getTile(const TileKey& key, std::vector<std::uint8_t>& outRgba, std::uint64_t* outChecksum) {
    const LruKey lk{key.celId, key.col, key.row, key.mipLevel};
    auto it = m_lruMap.find(lk);
    if (it != m_lruMap.end()) {
        ++m_stats.cacheHits;
        m_lruList.splice(m_lruList.begin(), m_lruList, it->second);
        outRgba = it->second->rgba;
        if (outChecksum) {
            *outChecksum = fnv1a64(outRgba.data(), outRgba.size());
        }
        return true;
    }

    if (!m_db) return false;
    ++m_stats.cacheMisses;

    const char* sql = R"SQL(
        SELECT b.raw_size, b.data, b.block_hash
        FROM tile_map m
        JOIN tile_blocks b ON m.block_hash = b.block_hash AND m.raw_size = b.raw_size
        WHERE m.cel_id = ? AND m.col = ? AND m.row = ? AND m.mip_level = ?;
    )SQL";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(key.celId));
    sqlite3_bind_int(stmt, 2, key.col);
    sqlite3_bind_int(stmt, 3, key.row);
    sqlite3_bind_int(stmt, 4, key.mipLevel);

    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const int rawSize = sqlite3_column_int(stmt, 0);
        const void* blobPtr = sqlite3_column_blob(stmt, 1);
        const int blobBytes = sqlite3_column_bytes(stmt, 1);
        const std::uint64_t expectedHash = static_cast<std::uint64_t>(sqlite3_column_int64(stmt, 2));

        outRgba.resize(static_cast<std::size_t>(rawSize));
        const int decomp = LZ4_decompress_safe(
            reinterpret_cast<const char*>(blobPtr),
            reinterpret_cast<char*>(outRgba.data()),
            blobBytes,
            rawSize);
        if (decomp == rawSize) {
            const std::uint64_t actualHash = fnv1a64(outRgba.data(), outRgba.size());
            if (actualHash == expectedHash) {
                if (outChecksum) {
                    *outChecksum = actualHash;
                }
                cacheInsert(lk, outRgba);
                ok = true;
            }
        }
    }
    sqlite3_finalize(stmt);
    return ok;
}

void CanvasSqliteStore::setRamCacheBudgetBytes(std::size_t bytes) {
    m_ramBudgetBytes = std::max<std::size_t>(bytes, 512ULL * 1024ULL);
    evictIfNeeded();
}

void CanvasSqliteStore::clearRamCache() {
    m_lruMap.clear();
    m_lruList.clear();
    m_stats.residentRamBytes = 0;
}

void CanvasSqliteStore::cacheInsert(const LruKey& key, std::vector<std::uint8_t> rgba) {
    auto it = m_lruMap.find(key);
    if (it != m_lruMap.end()) {
        m_stats.residentRamBytes -= it->second->rgba.size();
        it->second->rgba = std::move(rgba);
        m_stats.residentRamBytes += it->second->rgba.size();
        m_lruList.splice(m_lruList.begin(), m_lruList, it->second);
    } else {
        m_stats.residentRamBytes += rgba.size();
        m_lruList.push_front(CacheEntry{key, std::move(rgba)});
        m_lruMap[key] = m_lruList.begin();
    }
    evictIfNeeded();
}

void CanvasSqliteStore::evictIfNeeded() {
    while (m_stats.residentRamBytes > m_ramBudgetBytes && !m_lruList.empty()) {
        const auto& tail = m_lruList.back();
        m_stats.residentRamBytes -= tail.rgba.size();
        m_lruMap.erase(tail.key);
        m_lruList.pop_back();
        ++m_stats.cacheEvictions;
    }
}

bool CanvasSqliteStore::exportAtomicVacuumInto(const std::string& exportPath) {
    if (!m_db) return false;
    std::error_code ec;
    std::filesystem::remove(exportPath, ec);

    const char* sql = "VACUUM INTO ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, exportPath.c_str(), -1, SQLITE_TRANSIENT);
    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

bool CanvasSqliteStore::verifyDatabaseIntegrity(std::string& outReport) const {
    if (!m_db) {
        outReport = "DB not open";
        return false;
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, "PRAGMA integrity_check;", -1, &stmt, nullptr) != SQLITE_OK) {
        outReport = "PRAGMA prepare failed";
        return false;
    }
    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const char* txt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        outReport = txt ? txt : "unknown";
        ok = (outReport == "ok");
    }
    sqlite3_finalize(stmt);
    return ok;
}

std::size_t CanvasSqliteStore::countCommittedTiles() const {
    if (!m_db) return 0;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, "SELECT COUNT(*) FROM tile_map;", -1, &stmt, nullptr) != SQLITE_OK) return 0;
    std::size_t count = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        count = static_cast<std::size_t>(sqlite3_column_int64(stmt, 0));
    }
    sqlite3_finalize(stmt);
    return count;
}

std::uint64_t CanvasSqliteStore::computeCommittedTilesHashDigest() const {
    if (!m_db) return 0;
    const char* sql = "SELECT cel_id, col, row, mip_level, block_hash FROM tile_map ORDER BY cel_id, col, row, mip_level;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return 0;

    std::uint64_t digest = 14695981039346656037ULL;
    auto mix = [&](std::uint64_t v) {
        digest ^= v;
        digest *= 1099511628211ULL;
    };
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        mix(static_cast<std::uint64_t>(sqlite3_column_int64(stmt, 0)));
        mix(static_cast<std::uint64_t>(sqlite3_column_int(stmt, 1)));
        mix(static_cast<std::uint64_t>(sqlite3_column_int(stmt, 2)));
        mix(static_cast<std::uint64_t>(sqlite3_column_int(stmt, 3)));
        mix(static_cast<std::uint64_t>(sqlite3_column_int64(stmt, 4)));
    }
    sqlite3_finalize(stmt);
    return digest;
}

std::size_t CanvasSqliteStore::fileSizeBytes() const {
    std::error_code ec;
    const auto sz = std::filesystem::file_size(m_dbPath, ec);
    return ec ? 0 : static_cast<std::size_t>(sz);
}

} // namespace p4
