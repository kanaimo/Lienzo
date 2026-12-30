#include "CanvasStore.hpp"

#include "lz4.h"
#include "sqlite3.h"

#include <algorithm>
#include <cstring>
#include <filesystem>

namespace studio {

CanvasStore::CanvasStore(std::size_t ramCacheBudgetBytes)
    : m_ramBudgetBytes(std::max<std::size_t>(ramCacheBudgetBytes, 1024ULL * 1024ULL)) {}

CanvasStore::~CanvasStore() {
    close();
}

bool CanvasStore::openOrCreate(const std::string& dbPath, bool enableWal) {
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

    m_stats = StoreStats{};
    return initSchema();
}

void CanvasStore::close() {
    clearRamCache();
    if (m_db) {
        sqlite3_close_v2(m_db);
        m_db = nullptr;
    }
}

bool CanvasStore::initSchema() {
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
            frame_count INTEGER NOT NULL,
            paper_surface TEXT NOT NULL DEFAULT 'None',
            paper_grain_scale REAL NOT NULL DEFAULT 1.0,
            paper_grain_strength REAL NOT NULL DEFAULT 0.65,
            paper_contrast REAL NOT NULL DEFAULT 1.0,
            paper_brightness REAL NOT NULL DEFAULT 0.0,
            working_color_space TEXT NOT NULL DEFAULT 'sRGB',
            paper_rotation_deg REAL NOT NULL DEFAULT 0.0,
            paper_offset_x REAL NOT NULL DEFAULT 0.0,
            paper_offset_y REAL NOT NULL DEFAULT 0.0,
            paper_invert INTEGER NOT NULL DEFAULT 0,
            paper_porosity REAL NOT NULL DEFAULT 0.5,
            paper_absorption REAL NOT NULL DEFAULT 0.5,
            paper_roughness REAL NOT NULL DEFAULT 0.5,
            custom_surface_width INTEGER NOT NULL DEFAULT 0,
            custom_surface_height INTEGER NOT NULL DEFAULT 0,
            custom_surface_name TEXT NOT NULL DEFAULT '',
            support_physical_locked INTEGER NOT NULL DEFAULT 0,
            custom_surface_approx_rgb INTEGER NOT NULL DEFAULT 0,
            paper_visual_enabled INTEGER NOT NULL DEFAULT 1,
            paper_visual_surface TEXT NOT NULL DEFAULT 'SameAsPhysical',
            paper_visual_scale REAL NOT NULL DEFAULT 1.0,
            paper_visual_strength REAL NOT NULL DEFAULT 0.08,
            paper_visual_contrast REAL NOT NULL DEFAULT 1.0,
            paper_visual_brightness REAL NOT NULL DEFAULT 0.0,
            paper_visual_rotation_deg REAL NOT NULL DEFAULT 0.0,
            paper_visual_offset_x REAL NOT NULL DEFAULT 0.0,
            paper_visual_offset_y REAL NOT NULL DEFAULT 0.0,
            paper_visual_invert INTEGER NOT NULL DEFAULT 0
        );

        CREATE TABLE IF NOT EXISTS surface_assets (
            id INTEGER PRIMARY KEY CHECK (id = 1),
            name TEXT NOT NULL,
            width INTEGER NOT NULL,
            height INTEGER NOT NULL,
            raw_size INTEGER NOT NULL,
            compressed_size INTEGER NOT NULL,
            block_hash INTEGER NOT NULL,
            codec TEXT NOT NULL,
            data BLOB NOT NULL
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
            blend_mode TEXT NOT NULL,
            clipping_mask INTEGER NOT NULL DEFAULT 0,
            expanded INTEGER NOT NULL DEFAULT 1,
            hold_frames INTEGER NOT NULL DEFAULT 1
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
    if (rc != SQLITE_OK) {
        return false;
    }

    // Migraciones seguras para archivos .canvas previos (esquemas v1 -> v2 -> v3 -> v4)
    sqlite3_exec(m_db, "ALTER TABLE layers ADD COLUMN clipping_mask INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE layers ADD COLUMN expanded INTEGER NOT NULL DEFAULT 1;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE layers ADD COLUMN hold_frames INTEGER NOT NULL DEFAULT 1;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_surface TEXT NOT NULL DEFAULT 'None';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_grain_scale REAL NOT NULL DEFAULT 1.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_grain_strength REAL NOT NULL DEFAULT 0.65;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_contrast REAL NOT NULL DEFAULT 1.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_brightness REAL NOT NULL DEFAULT 0.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN working_color_space TEXT NOT NULL DEFAULT 'sRGB';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_rotation_deg REAL NOT NULL DEFAULT 0.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_offset_x REAL NOT NULL DEFAULT 0.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_offset_y REAL NOT NULL DEFAULT 0.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_invert INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_porosity REAL NOT NULL DEFAULT 0.5;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_absorption REAL NOT NULL DEFAULT 0.5;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_roughness REAL NOT NULL DEFAULT 0.5;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN custom_surface_width INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN custom_surface_height INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN custom_surface_name TEXT NOT NULL DEFAULT '';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN support_physical_locked INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN custom_surface_approx_rgb INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_visual_enabled INTEGER NOT NULL DEFAULT 1;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_visual_surface TEXT NOT NULL DEFAULT 'SameAsPhysical';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_visual_scale REAL NOT NULL DEFAULT 1.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_visual_strength REAL NOT NULL DEFAULT 0.08;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_visual_contrast REAL NOT NULL DEFAULT 1.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_visual_brightness REAL NOT NULL DEFAULT 0.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_visual_rotation_deg REAL NOT NULL DEFAULT 0.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_visual_offset_x REAL NOT NULL DEFAULT 0.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_visual_offset_y REAL NOT NULL DEFAULT 0.0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE doc_meta ADD COLUMN paper_visual_invert INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    return true;
}

bool CanvasStore::writeMetadata(const DocumentMetadata& meta) {
    if (!m_db) return false;
    const char* sql = R"SQL(
        INSERT OR REPLACE INTO doc_meta
        (id, schema_version, doc_uuid, name, width_px, height_px, tile_size, pixel_format, color_profile, fps, frame_count,
         paper_surface, paper_grain_scale, paper_grain_strength, paper_contrast, paper_brightness,
         working_color_space, paper_rotation_deg, paper_offset_x, paper_offset_y, paper_invert,
         paper_porosity, paper_absorption, paper_roughness,
         custom_surface_width, custom_surface_height, custom_surface_name,
         support_physical_locked, custom_surface_approx_rgb,
         paper_visual_enabled, paper_visual_surface, paper_visual_scale, paper_visual_strength,
         paper_visual_contrast, paper_visual_brightness, paper_visual_rotation_deg,
         paper_visual_offset_x, paper_visual_offset_y, paper_visual_invert)
        VALUES (1, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);
    )SQL";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    const std::string fmtStr = toString(meta.pixelFormat);
    sqlite3_bind_int(stmt, 1, std::max(3, meta.schemaVersion));
    sqlite3_bind_text(stmt, 2, meta.docUuid.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, meta.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, meta.logicalWidthPx);
    sqlite3_bind_int(stmt, 5, meta.logicalHeightPx);
    sqlite3_bind_int(stmt, 6, meta.tileSize);
    sqlite3_bind_text(stmt, 7, fmtStr.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 8, meta.colorProfile.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 9, meta.fps);
    sqlite3_bind_int(stmt, 10, meta.frameCount);
    sqlite3_bind_text(stmt, 11, meta.paperSurface.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 12, meta.paperGrainScale);
    sqlite3_bind_double(stmt, 13, meta.paperGrainStrength);
    sqlite3_bind_double(stmt, 14, meta.paperContrast);
    sqlite3_bind_double(stmt, 15, meta.paperBrightness);
    sqlite3_bind_text(stmt, 16, meta.workingColorSpace.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 17, meta.paperRotationDeg);
    sqlite3_bind_double(stmt, 18, meta.paperOffsetX);
    sqlite3_bind_double(stmt, 19, meta.paperOffsetY);
    sqlite3_bind_int(stmt, 20, meta.paperInvert ? 1 : 0);
    sqlite3_bind_double(stmt, 21, meta.paperPorosity);
    sqlite3_bind_double(stmt, 22, meta.paperAbsorption);
    sqlite3_bind_double(stmt, 23, meta.paperRoughness);
    sqlite3_bind_int(stmt, 24, meta.customSurfaceWidth);
    sqlite3_bind_int(stmt, 25, meta.customSurfaceHeight);
    sqlite3_bind_text(stmt, 26, meta.customSurfaceName.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 27, meta.supportPhysicalLocked ? 1 : 0);
    sqlite3_bind_int(stmt, 28, meta.customSurfaceApproximatedFromRgb ? 1 : 0);
    sqlite3_bind_int(stmt, 29, meta.paperVisualEnabled ? 1 : 0);
    sqlite3_bind_text(stmt, 30, meta.paperVisualSurface.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 31, meta.paperVisualScale);
    sqlite3_bind_double(stmt, 32, meta.paperVisualStrength);
    sqlite3_bind_double(stmt, 33, meta.paperVisualContrast);
    sqlite3_bind_double(stmt, 34, meta.paperVisualBrightness);
    sqlite3_bind_double(stmt, 35, meta.paperVisualRotationDeg);
    sqlite3_bind_double(stmt, 36, meta.paperVisualOffsetX);
    sqlite3_bind_double(stmt, 37, meta.paperVisualOffsetY);
    sqlite3_bind_int(stmt, 38, meta.paperVisualInvert ? 1 : 0);

    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

bool CanvasStore::readMetadata(DocumentMetadata& outMeta) const {
    if (!m_db) return false;
    const char* sql = R"SQL(
        SELECT schema_version, doc_uuid, name, width_px, height_px, tile_size, pixel_format, color_profile, fps, frame_count,
               paper_surface, paper_grain_scale, paper_grain_strength, paper_contrast, paper_brightness,
               working_color_space, paper_rotation_deg, paper_offset_x, paper_offset_y, paper_invert,
               paper_porosity, paper_absorption, paper_roughness,
               custom_surface_width, custom_surface_height, custom_surface_name,
               support_physical_locked, custom_surface_approx_rgb,
               paper_visual_enabled, paper_visual_surface, paper_visual_scale, paper_visual_strength,
               paper_visual_contrast, paper_visual_brightness, paper_visual_rotation_deg,
               paper_visual_offset_x, paper_visual_offset_y, paper_visual_invert
        FROM doc_meta WHERE id = 1;
    )SQL";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        outMeta.schemaVersion = sqlite3_column_int(stmt, 0);
        const char* uuidTxt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        const char* nameTxt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        const char* fmtTxt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
        const char* profTxt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7));
        const char* surfTxt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 10));
        const char* wcsTxt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 15));
        const char* custNameTxt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 25));
        const char* visSurfTxt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 29));

        outMeta.docUuid = uuidTxt ? uuidTxt : "studio-doc-v1";
        outMeta.name = nameTxt ? nameTxt : "Sin titulo";
        outMeta.logicalWidthPx = sqlite3_column_int(stmt, 3);
        outMeta.logicalHeightPx = sqlite3_column_int(stmt, 4);
        outMeta.tileSize = sqlite3_column_int(stmt, 5);
        outMeta.pixelFormat = (fmtTxt && std::string(fmtTxt) == "RGBA16F") ? PixelFormat::RGBA16F : PixelFormat::RGBA8;
        outMeta.colorProfile = profTxt ? profTxt : "sRGB";
        outMeta.fps = sqlite3_column_double(stmt, 8);
        outMeta.frameCount = sqlite3_column_int(stmt, 9);
        outMeta.paperSurface = surfTxt ? surfTxt : "None";
        outMeta.paperGrainScale = sqlite3_column_double(stmt, 11);
        outMeta.paperGrainStrength = sqlite3_column_double(stmt, 12);
        outMeta.paperContrast = sqlite3_column_double(stmt, 13);
        outMeta.paperBrightness = sqlite3_column_double(stmt, 14);
        outMeta.workingColorSpace = wcsTxt ? wcsTxt : "sRGB";
        outMeta.paperRotationDeg = sqlite3_column_double(stmt, 16);
        outMeta.paperOffsetX = sqlite3_column_double(stmt, 17);
        outMeta.paperOffsetY = sqlite3_column_double(stmt, 18);
        outMeta.paperInvert = sqlite3_column_int(stmt, 19) != 0;
        outMeta.paperPorosity = std::clamp(sqlite3_column_double(stmt, 20), 0.0, 1.0);
        outMeta.paperAbsorption = std::clamp(sqlite3_column_double(stmt, 21), 0.0, 1.0);
        outMeta.paperRoughness = std::clamp(sqlite3_column_double(stmt, 22), 0.0, 1.0);
        outMeta.customSurfaceWidth = sqlite3_column_int(stmt, 23);
        outMeta.customSurfaceHeight = sqlite3_column_int(stmt, 24);
        outMeta.customSurfaceName = custNameTxt ? custNameTxt : "";
        outMeta.supportPhysicalLocked = sqlite3_column_int(stmt, 26) != 0;
        outMeta.customSurfaceApproximatedFromRgb = sqlite3_column_int(stmt, 27) != 0;
        outMeta.paperVisualEnabled = sqlite3_column_int(stmt, 28) != 0;
        outMeta.paperVisualSurface = visSurfTxt ? visSurfTxt : "SameAsPhysical";
        outMeta.paperVisualScale = sqlite3_column_double(stmt, 30);
        outMeta.paperVisualStrength = sqlite3_column_double(stmt, 31);
        outMeta.paperVisualContrast = sqlite3_column_double(stmt, 32);
        outMeta.paperVisualBrightness = sqlite3_column_double(stmt, 33);
        outMeta.paperVisualRotationDeg = sqlite3_column_double(stmt, 34);
        outMeta.paperVisualOffsetX = sqlite3_column_double(stmt, 35);
        outMeta.paperVisualOffsetY = sqlite3_column_double(stmt, 36);
        outMeta.paperVisualInvert = sqlite3_column_int(stmt, 37) != 0;
        if (outMeta.paperGrainScale <= 0.05) outMeta.paperGrainScale = 1.0;
        if (outMeta.paperContrast <= 0.05) outMeta.paperContrast = 1.0;
        if (outMeta.paperVisualScale <= 0.05) outMeta.paperVisualScale = 1.0;
        if (outMeta.paperVisualContrast <= 0.05) outMeta.paperVisualContrast = 1.0;
        outMeta.paperVisualStrength = std::clamp(outMeta.paperVisualStrength, 0.0, 0.65);
        outMeta.paperVisualBrightness = std::clamp(outMeta.paperVisualBrightness, -0.5, 0.5);
        ok = true;
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool CanvasStore::saveCustomSurface(int width,
                                    int height,
                                    const std::string& name,
                                    const std::vector<float>& grayscale01) {
    if (!m_db) return false;
    if (width <= 0 || height <= 0 || grayscale01.size() < static_cast<std::size_t>(width * height)) {
        return false;
    }
    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const int rawBytes = static_cast<int>(count * sizeof(float));
    const auto* rawPtr = reinterpret_cast<const std::uint8_t*>(grayscale01.data());
    const std::uint64_t hash = fnv1a64(rawPtr, static_cast<std::size_t>(rawBytes));

    const int maxComp = LZ4_compressBound(rawBytes);
    std::vector<char> compBuf(static_cast<std::size_t>(maxComp));
    const int compBytes = LZ4_compress_default(reinterpret_cast<const char*>(rawPtr), compBuf.data(), rawBytes, maxComp);
    if (compBytes <= 0) return false;

    const char* sql = R"SQL(
        INSERT OR REPLACE INTO surface_assets (id, name, width, height, raw_size, compressed_size, block_hash, codec, data)
        VALUES (1, ?, ?, ?, ?, ?, ?, 'lz4', ?);
    )SQL";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, width);
    sqlite3_bind_int(stmt, 3, height);
    sqlite3_bind_int(stmt, 4, rawBytes);
    sqlite3_bind_int(stmt, 5, compBytes);
    sqlite3_bind_int64(stmt, 6, static_cast<sqlite3_int64>(hash));
    sqlite3_bind_blob(stmt, 7, compBuf.data(), compBytes, SQLITE_TRANSIENT);
    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

bool CanvasStore::loadCustomSurface(int& outWidth,
                                    int& outHeight,
                                    std::string& outName,
                                    std::vector<float>& outGrayscale01) const {
    outWidth = 0;
    outHeight = 0;
    outName.clear();
    outGrayscale01.clear();
    if (!m_db) return false;

    const char* sql = "SELECT name, width, height, raw_size, block_hash, data FROM surface_assets WHERE id = 1;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    bool ok = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const char* nameTxt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        const int w = sqlite3_column_int(stmt, 1);
        const int h = sqlite3_column_int(stmt, 2);
        const int rawSize = sqlite3_column_int(stmt, 3);
        const std::uint64_t expectedHash = static_cast<std::uint64_t>(sqlite3_column_int64(stmt, 4));
        const void* blobPtr = sqlite3_column_blob(stmt, 5);
        const int blobBytes = sqlite3_column_bytes(stmt, 5);
        const std::size_t expectedRaw = static_cast<std::size_t>(std::max(0, w)) *
                                        static_cast<std::size_t>(std::max(0, h)) * sizeof(float);
        if (w >= 4 && h >= 4 && rawSize > 0 && static_cast<std::size_t>(rawSize) == expectedRaw && blobPtr && blobBytes > 0) {
            std::vector<float> buf(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
            const int decomp = LZ4_decompress_safe(
                reinterpret_cast<const char*>(blobPtr),
                reinterpret_cast<char*>(buf.data()),
                blobBytes,
                rawSize);
            if (decomp == rawSize &&
                fnv1a64(reinterpret_cast<const std::uint8_t*>(buf.data()), expectedRaw) == expectedHash) {
                outWidth = w;
                outHeight = h;
                outName = nameTxt ? nameTxt : "CustomSurface";
                outGrayscale01 = std::move(buf);
                ok = true;
            }
        }
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool CanvasStore::clearCustomSurface() {
    if (!m_db) return false;
    return sqlite3_exec(m_db, "DELETE FROM surface_assets WHERE id = 1;", nullptr, nullptr, nullptr) == SQLITE_OK;
}

bool CanvasStore::saveLayerTreeAndCels(const std::vector<LayerNode>& layers,
                                       const std::vector<FrameCel>& cels) {
    if (!m_db) return false;
    if (!beginTransaction()) return false;

    sqlite3_exec(m_db, "DELETE FROM layers; DELETE FROM cels;", nullptr, nullptr, nullptr);

    const char* lSql = R"SQL(
        INSERT INTO layers (id, parent_id, sort_order, name, kind, visible, locked, opacity, blend_mode, clipping_mask, expanded, hold_frames)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);
    )SQL";
    sqlite3_stmt* lStmt = nullptr;
    if (sqlite3_prepare_v2(m_db, lSql, -1, &lStmt, nullptr) != SQLITE_OK) {
        rollbackTransaction();
        return false;
    }

    for (const auto& l : layers) {
        const std::string bm = toString(l.blendMode);
        sqlite3_bind_int64(lStmt, 1, static_cast<sqlite3_int64>(l.id));
        sqlite3_bind_int64(lStmt, 2, static_cast<sqlite3_int64>(l.parentId));
        sqlite3_bind_int(lStmt, 3, l.sortOrder);
        sqlite3_bind_text(lStmt, 4, l.name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(lStmt, 5, static_cast<int>(l.kind));
        sqlite3_bind_int(lStmt, 6, l.visible ? 1 : 0);
        sqlite3_bind_int(lStmt, 7, l.locked ? 1 : 0);
        sqlite3_bind_double(lStmt, 8, l.opacity);
        sqlite3_bind_text(lStmt, 9, bm.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(lStmt, 10, l.clippingMask ? 1 : 0);
        sqlite3_bind_int(lStmt, 11, l.expanded ? 1 : 0);
        sqlite3_bind_int(lStmt, 12, std::clamp(l.holdFrames, 1, 32));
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

bool CanvasStore::loadLayerTreeAndCels(std::vector<LayerNode>& outLayers,
                                       std::vector<FrameCel>& outCels) const {
    if (!m_db) return false;
    outLayers.clear();
    outCels.clear();

    const char* lSql = "SELECT id, parent_id, sort_order, name, kind, visible, locked, opacity, blend_mode, clipping_mask, expanded, hold_frames FROM layers ORDER BY sort_order ASC, id ASC;";
    sqlite3_stmt* lStmt = nullptr;
    if (sqlite3_prepare_v2(m_db, lSql, -1, &lStmt, nullptr) != SQLITE_OK) return false;
    while (sqlite3_step(lStmt) == SQLITE_ROW) {
        LayerNode l{};
        l.id = static_cast<std::uint64_t>(sqlite3_column_int64(lStmt, 0));
        l.parentId = static_cast<std::uint64_t>(sqlite3_column_int64(lStmt, 1));
        l.sortOrder = sqlite3_column_int(lStmt, 2);
        const char* nameTxt = reinterpret_cast<const char*>(sqlite3_column_text(lStmt, 3));
        l.name = nameTxt ? nameTxt : "Capa";
        l.kind = static_cast<LayerKind>(sqlite3_column_int(lStmt, 4));
        l.visible = sqlite3_column_int(lStmt, 5) != 0;
        l.locked = sqlite3_column_int(lStmt, 6) != 0;
        l.opacity = sqlite3_column_double(lStmt, 7);
        const char* bmTxt = reinterpret_cast<const char*>(sqlite3_column_text(lStmt, 8));
        l.blendMode = blendModeFromString(bmTxt ? bmTxt : "Normal");
        l.clippingMask = sqlite3_column_int(lStmt, 9) != 0;
        l.expanded = sqlite3_column_int(lStmt, 10) != 0;
        l.holdFrames = std::clamp(sqlite3_column_int(lStmt, 11), 1, 32);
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
        const char* lbl = reinterpret_cast<const char*>(sqlite3_column_text(cStmt, 4));
        c.label = lbl ? lbl : "";
        outCels.push_back(std::move(c));
    }
    sqlite3_finalize(cStmt);
    return true;
}

bool CanvasStore::beginTransaction() {
    if (!m_db) return false;
    return sqlite3_exec(m_db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) == SQLITE_OK;
}

bool CanvasStore::commitTransaction() {
    if (!m_db) return false;
    return sqlite3_exec(m_db, "COMMIT;", nullptr, nullptr, nullptr) == SQLITE_OK;
}

bool CanvasStore::rollbackTransaction() {
    if (!m_db) return false;
    return sqlite3_exec(m_db, "ROLLBACK;", nullptr, nullptr, nullptr) == SQLITE_OK;
}

bool CanvasStore::putTilesBatch(const std::vector<TilePayload>& tiles, bool updateLruCache) {
    if (!m_db) return false;
    if (tiles.empty()) return true;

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

bool CanvasStore::getTile(const TileKey& key, std::vector<std::uint8_t>& outRgba, std::uint64_t* outChecksum) {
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

bool CanvasStore::loadCelIntoSurface(std::uint64_t celId, TiledLayerSurface& targetSurface) {
    if (!m_db) return false;
    const char* sql = R"SQL(
        SELECT m.col, m.row, b.raw_size, b.data, b.block_hash
        FROM tile_map m
        JOIN tile_blocks b ON m.block_hash = b.block_hash AND m.raw_size = b.raw_size
        WHERE m.cel_id = ? AND m.mip_level = 0;
    )SQL";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(celId));

    std::vector<std::uint8_t> decompBuf(kTileByteSize);
    bool ok = true;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const int col = sqlite3_column_int(stmt, 0);
        const int row = sqlite3_column_int(stmt, 1);
        const int rawSize = sqlite3_column_int(stmt, 2);
        const void* blobPtr = sqlite3_column_blob(stmt, 3);
        const int blobBytes = sqlite3_column_bytes(stmt, 3);
        const std::uint64_t expectedHash = static_cast<std::uint64_t>(sqlite3_column_int64(stmt, 4));

        if (rawSize != static_cast<int>(kTileByteSize)) {
            ok = false;
            continue;
        }
        const int decomp = LZ4_decompress_safe(
            reinterpret_cast<const char*>(blobPtr),
            reinterpret_cast<char*>(decompBuf.data()),
            blobBytes,
            rawSize);
        if (decomp != rawSize || fnv1a64(decompBuf.data(), decompBuf.size()) != expectedHash) {
            ok = false;
            continue;
        }

        std::uint8_t* dst = targetSurface.mutableTilePixels(col, row);
        if (dst) {
            std::memcpy(dst, decompBuf.data(), kTileByteSize);
            targetSurface.markTileDirty(col, row, DirtyRect{0, 0, kTileSize, kTileSize}, false);
            cacheInsert(LruKey{celId, col, row, 0}, decompBuf);
        }
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool CanvasStore::deleteCelTiles(std::uint64_t celId) {
    if (!m_db) return false;
    const char* sql = "DELETE FROM tile_map WHERE cel_id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(celId));
    const bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

void CanvasStore::setRamCacheBudgetBytes(std::size_t bytes) {
    m_ramBudgetBytes = std::max<std::size_t>(bytes, 512ULL * 1024ULL);
    evictIfNeeded();
}

void CanvasStore::clearRamCache() {
    m_lruMap.clear();
    m_lruList.clear();
    m_stats.residentRamBytes = 0;
}

void CanvasStore::cacheInsert(const LruKey& key, std::vector<std::uint8_t> rgba) {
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

void CanvasStore::evictIfNeeded() {
    while (m_stats.residentRamBytes > m_ramBudgetBytes && !m_lruList.empty()) {
        const auto& tail = m_lruList.back();
        m_stats.residentRamBytes -= tail.rgba.size();
        m_lruMap.erase(tail.key);
        m_lruList.pop_back();
        ++m_stats.cacheEvictions;
    }
}

bool CanvasStore::exportAtomicVacuumInto(const std::string& exportPath) {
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

bool CanvasStore::verifyDatabaseIntegrity(std::string& outReport) const {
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

std::size_t CanvasStore::countCommittedTiles() const {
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

std::size_t CanvasStore::fileSizeBytes() const {
    std::error_code ec;
    const auto sz = std::filesystem::file_size(m_dbPath, ec);
    return ec ? 0 : static_cast<std::size_t>(sz);
}

} // namespace studio
