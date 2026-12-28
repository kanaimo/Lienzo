#pragma once

#include "TileTypes.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace p1 {

// Almacén sintético de 200 tiles de 256x256 en C++ puro (sin dependencias de Qt).
// Preasigna la memoria de los tiles para evitar asignaciones durante el benchmark.
class SyntheticTileGrid {
public:
    explicit SyntheticTileGrid(PixelFormat format = PixelFormat::RGBA8);

    void setFormat(PixelFormat format);
    PixelFormat format() const noexcept { return m_format; }

    int tileCount() const noexcept { return kTotalTiles; }
    std::size_t totalCpuBytes() const noexcept { return m_storage.size(); }

    // Acceso de solo lectura sin copia al tile i
    std::span<const std::byte> tileBytes(int tileIndex) const noexcept;

    // Simula un paso de actualización determinista sobre `count` tiles.
    // Si `partialRegion` es true, modifica una subregión de 64x64 píxeles dentro del tile;
    // si es false, modifica el tile completo (256x256).
    // Llena `outDirty` sin reasignar memoria si ya tiene capacidad.
    void stepUpdate(int count, bool partialRegion, std::uint64_t frameSeq,
                    std::vector<DirtyTileUpload>& outDirty);

    void resetPattern();

private:
    void fillTile(int col, int row, std::uint32_t seed, const SubRect& region);

    PixelFormat m_format;
    std::size_t m_strideBytes;
    std::vector<std::byte> m_storage;
};

} // namespace p1
