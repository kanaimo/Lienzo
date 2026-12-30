#pragma once

#include "../document/CanvasDocument.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace studio {

struct ExchangeReport {
    bool success = false;
    std::string format;
    std::string filePath;
    int widthPx = 0;
    int heightPx = 0;
    int layerCount = 0;
    std::vector<std::string> preservedNotes;
    std::vector<std::string> approximatedNotes;
    std::vector<std::string> unsupportedNotes;
    std::string errorMessage;
};

using PngDecodeFn = std::function<bool(const std::uint8_t* pngBytes,
                                       std::size_t byteCount,
                                       int& outW,
                                       int& outH,
                                       std::vector<std::uint8_t>& outRgba)>;

// Intercambio OpenRaster (.ora) y PNG en C++20 puro (apoyado en miniz MIT).
// Para PNG/JPEG arbitrarios desde la app se inyecta decodificador QtGui (QImage).
class ImageExchange {
public:
    static ExchangeReport exportOpenRaster(CanvasDocument& doc, const std::string& oraPath);
    static ExchangeReport importOpenRaster(const std::string& oraPath,
                                           CanvasDocument& outDoc,
                                           const PngDecodeFn& customPngDecoder = {});

    static std::vector<std::uint8_t> encodeRgbaToPng(const std::uint8_t* rgba, int width, int height);
    static bool decodeBasicPngRgba(const std::uint8_t* pngBytes,
                                   std::size_t byteCount,
                                   int& outW,
                                   int& outH,
                                   std::vector<std::uint8_t>& outRgba);

    static bool importSurfaceFromPngBytes(const std::uint8_t* pngBytes,
                                          std::size_t byteCount,
                                          CanvasDocument& doc,
                                          const std::string& name,
                                          bool makeSeamless,
                                          bool& outApproximatedFromRgb,
                                          const PngDecodeFn& customPngDecoder = {});
};

} // namespace studio
