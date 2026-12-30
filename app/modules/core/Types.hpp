#pragma once

#include <cstdint>
#include <string>

namespace studio {

inline constexpr int kTileSize = 256;
inline constexpr std::size_t kTilePixelCount = static_cast<std::size_t>(kTileSize) * static_cast<std::size_t>(kTileSize);
inline constexpr std::size_t kTileByteSize = kTilePixelCount * 4ULL;

enum class PixelFormat {
    RGBA8 = 0,
    RGBA16F = 1
};

inline const char* toString(PixelFormat f) noexcept {
    return (f == PixelFormat::RGBA16F) ? "RGBA16F" : "RGBA8";
}

enum class WorkingColorSpace {
    sRGB = 0,
    Linear = 1
};

inline const char* toString(WorkingColorSpace cs) noexcept {
    return (cs == WorkingColorSpace::Linear) ? "Linear" : "sRGB";
}

inline WorkingColorSpace workingColorSpaceFromString(const std::string& s) noexcept {
    return (s == "Linear" || s == "linear") ? WorkingColorSpace::Linear : WorkingColorSpace::sRGB;
}

enum class BlendMode {
    Normal = 0,
    Multiply = 1,
    Add = 2,
    Screen = 3,
    Overlay = 4,
    Darken = 5,
    Lighten = 6,
    ColorDodge = 7,
    ColorBurn = 8,
    LinearBurn = 9
};

inline const char* toString(BlendMode m) noexcept {
    switch (m) {
        case BlendMode::Normal: return "Normal";
        case BlendMode::Multiply: return "Multiply";
        case BlendMode::Add: return "Add";
        case BlendMode::Screen: return "Screen";
        case BlendMode::Overlay: return "Overlay";
        case BlendMode::Darken: return "Darken";
        case BlendMode::Lighten: return "Lighten";
        case BlendMode::ColorDodge: return "ColorDodge";
        case BlendMode::ColorBurn: return "ColorBurn";
        case BlendMode::LinearBurn: return "LinearBurn";
        default: return "Normal";
    }
}

inline BlendMode blendModeFromString(const std::string& s) noexcept {
    if (s == "Multiply") return BlendMode::Multiply;
    if (s == "Add") return BlendMode::Add;
    if (s == "Screen") return BlendMode::Screen;
    if (s == "Overlay") return BlendMode::Overlay;
    if (s == "Darken") return BlendMode::Darken;
    if (s == "Lighten") return BlendMode::Lighten;
    if (s == "ColorDodge") return BlendMode::ColorDodge;
    if (s == "ColorBurn") return BlendMode::ColorBurn;
    if (s == "LinearBurn") return BlendMode::LinearBurn;
    return BlendMode::Normal;
}

struct DirtyRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    bool valid() const noexcept { return w > 0 && h > 0; }
};

struct TileCoord {
    int col = 0;
    int row = 0;

    bool operator==(const TileCoord& o) const noexcept {
        return col == o.col && row == o.row;
    }
};

struct TileCoordHash {
    std::size_t operator()(const TileCoord& c) const noexcept {
        const std::uint64_t a = static_cast<std::uint64_t>(static_cast<std::uint32_t>(c.col));
        const std::uint64_t b = static_cast<std::uint64_t>(static_cast<std::uint32_t>(c.row));
        return static_cast<std::size_t>((a * 2654435761ULL) ^ (b * 2246822519ULL));
    }
};

struct TileDirtyUpload {
    int col = 0;
    int row = 0;
    DirtyRect region{};
    const std::uint8_t* fullTileRgba = nullptr;
};

struct ColorRGBA8 {
    std::uint8_t r = 24;
    std::uint8_t g = 28;
    std::uint8_t b = 36;
    std::uint8_t a = 255;

    bool operator==(const ColorRGBA8& o) const noexcept {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
    bool operator!=(const ColorRGBA8& o) const noexcept { return !(*this == o); }
};

inline std::uint64_t fnv1a64(const std::uint8_t* data, std::size_t len) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    for (std::size_t i = 0; i < len; ++i) {
        h ^= static_cast<std::uint64_t>(data[i]);
        h *= 1099511628211ULL;
    }
    return h;
}

} // namespace studio
