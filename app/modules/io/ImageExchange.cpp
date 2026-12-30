#include "ImageExchange.hpp"

#include "miniz.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <sstream>

namespace studio {

namespace {

inline std::uint32_t readBE32(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

std::string xmlEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char ch : s) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out += ch; break;
        }
    }
    return out;
}

std::string extractXmlAttr(const std::string& tag, const std::string& attrName) {
    const std::string needle = attrName + "=";
    std::size_t pos = tag.find(needle);
    if (pos == std::string::npos) return {};
    pos += needle.size();
    if (pos >= tag.size()) return {};
    const char quote = tag[pos];
    if (quote != '"' && quote != '\'') return {};
    const std::size_t end = tag.find(quote, pos + 1);
    if (end == std::string::npos) return {};
    return tag.substr(pos + 1, end - (pos + 1));
}

const char* blendModeToSvgCompositeOp(BlendMode bm) noexcept {
    switch (bm) {
        case BlendMode::Multiply: return "svg:multiply";
        case BlendMode::Add: return "svg:plus";
        case BlendMode::Screen: return "svg:screen";
        case BlendMode::Overlay: return "svg:overlay";
        case BlendMode::Darken: return "svg:darken";
        case BlendMode::Lighten: return "svg:lighten";
        case BlendMode::ColorDodge: return "svg:color-dodge";
        case BlendMode::ColorBurn: return "svg:color-burn";
        case BlendMode::LinearBurn: return "krita:linear_burn";
        case BlendMode::Normal:
        default: return "svg:src-over";
    }
}

BlendMode svgCompositeOpToBlendMode(const std::string& op, bool& outExact) noexcept {
    if (op.empty() || op == "svg:src-over") {
        outExact = true;
        return BlendMode::Normal;
    }
    if (op == "svg:multiply") {
        outExact = true;
        return BlendMode::Multiply;
    }
    if (op == "svg:plus" || op == "krita:add") {
        outExact = (op == "svg:plus");
        return BlendMode::Add;
    }
    if (op == "svg:screen") {
        outExact = true;
        return BlendMode::Screen;
    }
    if (op == "svg:overlay") {
        outExact = true;
        return BlendMode::Overlay;
    }
    if (op == "svg:darken") {
        outExact = true;
        return BlendMode::Darken;
    }
    if (op == "svg:lighten") {
        outExact = true;
        return BlendMode::Lighten;
    }
    if (op == "svg:color-dodge") {
        outExact = true;
        return BlendMode::ColorDodge;
    }
    if (op == "svg:color-burn") {
        outExact = true;
        return BlendMode::ColorBurn;
    }
    if (op == "krita:linear_burn" || op == "svg:linear-burn") {
        outExact = true;
        return BlendMode::LinearBurn;
    }
    outExact = false;
    return BlendMode::Normal;
}

std::vector<std::uint8_t> makeThumbnailRgba(const std::uint8_t* srcRgba,
                                            int srcW,
                                            int srcH,
                                            int& outThumbW,
                                            int& outThumbH) {
    const int maxDim = 256;
    const double scale = std::min(1.0, static_cast<double>(maxDim) / static_cast<double>(std::max(srcW, srcH)));
    outThumbW = std::max(1, static_cast<int>(std::lround(srcW * scale)));
    outThumbH = std::max(1, static_cast<int>(std::lround(srcH * scale)));
    std::vector<std::uint8_t> thumb(static_cast<std::size_t>(outThumbW) * static_cast<std::size_t>(outThumbH) * 4ULL);
    for (int y = 0; y < outThumbH; ++y) {
        const int sy = std::min(srcH - 1, (y * srcH) / outThumbH);
        for (int x = 0; x < outThumbW; ++x) {
            const int sx = std::min(srcW - 1, (x * srcW) / outThumbW);
            const std::size_t sOff = (static_cast<std::size_t>(sy) * static_cast<std::size_t>(srcW) + static_cast<std::size_t>(sx)) * 4ULL;
            const std::size_t dOff = (static_cast<std::size_t>(y) * static_cast<std::size_t>(outThumbW) + static_cast<std::size_t>(x)) * 4ULL;
            std::memcpy(&thumb[dOff], &srcRgba[sOff], 4);
        }
    }
    return thumb;
}

inline std::uint8_t paethPredictor(int a, int b, int c) noexcept {
    const int p = a + b - c;
    const int pa = std::abs(p - a);
    const int pb = std::abs(p - b);
    const int pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return static_cast<std::uint8_t>(a);
    if (pb <= pc) return static_cast<std::uint8_t>(b);
    return static_cast<std::uint8_t>(c);
}

} // namespace

std::vector<std::uint8_t> ImageExchange::encodeRgbaToPng(const std::uint8_t* rgba, int width, int height) {
    if (!rgba || width <= 0 || height <= 0) return {};
    size_t pngSize = 0;
    void* pngMem = tdefl_write_image_to_png_file_in_memory_ex(
        rgba, width, height, 4, &pngSize, MZ_DEFAULT_LEVEL, MZ_FALSE);
    if (!pngMem || pngSize == 0) {
        if (pngMem) mz_free(pngMem);
        return {};
    }
    std::vector<std::uint8_t> out(static_cast<const std::uint8_t*>(pngMem),
                                  static_cast<const std::uint8_t*>(pngMem) + pngSize);
    mz_free(pngMem);
    return out;
}

bool ImageExchange::decodeBasicPngRgba(const std::uint8_t* pngBytes,
                                       std::size_t byteCount,
                                       int& outW,
                                       int& outH,
                                       std::vector<std::uint8_t>& outRgba) {
    static const std::uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (!pngBytes || byteCount < 33 || std::memcmp(pngBytes, kSig, 8) != 0) {
        return false;
    }

    int w = 0, h = 0;
    std::uint8_t bitDepth = 0, colorType = 0, interlace = 0;
    std::vector<std::uint8_t> idat;

    std::size_t pos = 8;
    while (pos + 12 <= byteCount) {
        const std::uint32_t len = readBE32(pngBytes + pos);
        const char* type = reinterpret_cast<const char*>(pngBytes + pos + 4);
        pos += 8;
        if (pos + len + 4 > byteCount) break;

        if (std::memcmp(type, "IHDR", 4) == 0 && len >= 13) {
            w = static_cast<int>(readBE32(pngBytes + pos));
            h = static_cast<int>(readBE32(pngBytes + pos + 4));
            bitDepth = pngBytes[pos + 8];
            colorType = pngBytes[pos + 9];
            interlace = pngBytes[pos + 12];
        } else if (std::memcmp(type, "IDAT", 4) == 0) {
            idat.insert(idat.end(), pngBytes + pos, pngBytes + pos + len);
        } else if (std::memcmp(type, "IEND", 4) == 0) {
            break;
        }
        pos += len + 4;
    }

    if (w <= 0 || h <= 0 || bitDepth != 8 || interlace != 0 || idat.empty()) {
        return false;
    }
    int bpp = 0;
    if (colorType == 6) bpp = 4;
    else if (colorType == 2) bpp = 3;
    else if (colorType == 0) bpp = 1;
    else if (colorType == 4) bpp = 2;
    else return false;

    size_t rawLen = 0;
    void* rawMem = tinfl_decompress_mem_to_heap(idat.data(), idat.size(), &rawLen, TINFL_FLAG_PARSE_ZLIB_HEADER);
    const std::size_t stride = static_cast<std::size_t>(w) * static_cast<std::size_t>(bpp);
    const std::size_t expectedLen = static_cast<std::size_t>(h) * (1ULL + stride);
    if (!rawMem || rawLen < expectedLen) {
        if (rawMem) mz_free(rawMem);
        return false;
    }

    const auto* raw = static_cast<const std::uint8_t*>(rawMem);
    std::vector<std::uint8_t> recon(static_cast<std::size_t>(h) * stride, 0);

    for (int y = 0; y < h; ++y) {
        const std::uint8_t filter = raw[static_cast<std::size_t>(y) * (1ULL + stride)];
        const std::uint8_t* srcRow = raw + static_cast<std::size_t>(y) * (1ULL + stride) + 1ULL;
        std::uint8_t* dstRow = recon.data() + static_cast<std::size_t>(y) * stride;
        const std::uint8_t* prevRow = (y > 0) ? (recon.data() + static_cast<std::size_t>(y - 1) * stride) : nullptr;

        for (std::size_t i = 0; i < stride; ++i) {
            const int a = (i >= static_cast<std::size_t>(bpp)) ? dstRow[i - bpp] : 0;
            const int b = prevRow ? prevRow[i] : 0;
            const int c = (prevRow && i >= static_cast<std::size_t>(bpp)) ? prevRow[i - bpp] : 0;
            int val = srcRow[i];
            if (filter == 1) val += a;
            else if (filter == 2) val += b;
            else if (filter == 3) val += (a + b) / 2;
            else if (filter == 4) val += paethPredictor(a, b, c);
            dstRow[i] = static_cast<std::uint8_t>(val & 0xFF);
        }
    }
    mz_free(rawMem);

    outW = w;
    outH = h;
    outRgba.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4ULL);
    for (std::size_t i = 0; i < static_cast<std::size_t>(w) * static_cast<std::size_t>(h); ++i) {
        if (bpp == 4) {
            std::memcpy(&outRgba[i * 4ULL], &recon[i * 4ULL], 4);
        } else if (bpp == 3) {
            outRgba[i * 4ULL + 0] = recon[i * 3ULL + 0];
            outRgba[i * 4ULL + 1] = recon[i * 3ULL + 1];
            outRgba[i * 4ULL + 2] = recon[i * 3ULL + 2];
            outRgba[i * 4ULL + 3] = 255;
        } else if (bpp == 2) {
            outRgba[i * 4ULL + 0] = recon[i * 2ULL];
            outRgba[i * 4ULL + 1] = recon[i * 2ULL];
            outRgba[i * 4ULL + 2] = recon[i * 2ULL];
            outRgba[i * 4ULL + 3] = recon[i * 2ULL + 1];
        } else {
            outRgba[i * 4ULL + 0] = recon[i];
            outRgba[i * 4ULL + 1] = recon[i];
            outRgba[i * 4ULL + 2] = recon[i];
            outRgba[i * 4ULL + 3] = 255;
        }
    }
    return true;
}

ExchangeReport ImageExchange::exportOpenRaster(CanvasDocument& doc, const std::string& oraPath) {
    ExchangeReport rep{};
    rep.format = "OpenRaster (.ora)";
    rep.filePath = oraPath;

    const int w = std::clamp(doc.logicalWidthPx(), 1, doc.widthPx());
    const int h = std::clamp(doc.logicalHeightPx(), 1, doc.heightPx());
    rep.widthPx = w;
    rep.heightPx = h;

    std::error_code ec;
    const std::string tmpPath = oraPath + ".tmp_ora";
    std::filesystem::remove(tmpPath, ec);

    mz_zip_archive zip{};
    if (!mz_zip_writer_init_file(&zip, tmpPath.c_str(), 0)) {
        rep.errorMessage = "No se pudo inicializar el archivo ZIP .ora";
        return rep;
    }

    // 1. mimetype sin compresión (requisito OpenRaster)
    const char mime[] = "image/openraster";
    if (!mz_zip_writer_add_mem(&zip, "mimetype", mime, sizeof(mime) - 1, MZ_NO_COMPRESSION)) {
        mz_zip_writer_end(&zip);
        std::filesystem::remove(tmpPath, ec);
        rep.errorMessage = "Error escribiendo mimetype en .ora";
        return rep;
    }

    // 2. stack.xml + data/layer_N.png (orden top-to-bottom en stack.xml)
    std::ostringstream xml;
    xml << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    xml << "<image version=\"0.0.5\" w=\"" << w << "\" h=\"" << h << "\">\n";
    xml << "  <stack>\n";

    const auto& layers = doc.layers();
    int exportedLayers = 0;
    bool hasClippingApprox = false;
    bool hasGroupApprox = false;

    for (int i = static_cast<int>(layers.size()) - 1; i >= 0; --i) {
        const auto& l = layers[static_cast<std::size_t>(i)];
        if (l.node.kind == LayerKind::Group) {
            hasGroupApprox = true;
            continue;
        }
        if (l.node.clippingMask) {
            hasClippingApprox = true;
        }

        const std::string layerFile = "data/layer_" + std::to_string(exportedLayers) + ".png";
        const auto rgba = doc.extractLayerRGBA(l.node.id, w, h);
        const auto png = encodeRgbaToPng(rgba.data(), w, h);
        if (png.empty() || !mz_zip_writer_add_mem(&zip, layerFile.c_str(), png.data(), png.size(), MZ_DEFAULT_COMPRESSION)) {
            mz_zip_writer_end(&zip);
            std::filesystem::remove(tmpPath, ec);
            rep.errorMessage = "Error codificando capa PNG dentro de .ora";
            return rep;
        }

        xml << "    <layer name=\"" << xmlEscape(l.node.name) << "\""
            << " src=\"" << layerFile << "\""
            << " x=\"0\" y=\"0\""
            << " opacity=\"" << std::clamp(l.node.opacity, 0.0, 1.0) << "\""
            << " visibility=\"" << (l.node.visible ? "visible" : "hidden") << "\""
            << " composite-op=\"" << blendModeToSvgCompositeOp(l.node.blendMode) << "\"/>\n";
        ++exportedLayers;
    }

    xml << "  </stack>\n</image>\n";
    const std::string stackStr = xml.str();
    if (!mz_zip_writer_add_mem(&zip, "stack.xml", stackStr.data(), stackStr.size(), MZ_DEFAULT_COMPRESSION)) {
        mz_zip_writer_end(&zip);
        std::filesystem::remove(tmpPath, ec);
        rep.errorMessage = "Error escribiendo stack.xml";
        return rep;
    }

    // 3. mergedimage.png y Thumbnails/thumbnail.png
    const auto flatRgba = doc.renderFlattenedRGBA();
    const auto mergedPng = encodeRgbaToPng(flatRgba.data(), w, h);
    if (!mergedPng.empty()) {
        mz_zip_writer_add_mem(&zip, "mergedimage.png", mergedPng.data(), mergedPng.size(), MZ_DEFAULT_COMPRESSION);
    }

    int tw = 0, th = 0;
    const auto thumbRgba = makeThumbnailRgba(flatRgba.data(), w, h, tw, th);
    const auto thumbPng = encodeRgbaToPng(thumbRgba.data(), tw, th);
    if (!thumbPng.empty()) {
        mz_zip_writer_add_mem(&zip, "Thumbnails/thumbnail.png", thumbPng.data(), thumbPng.size(), MZ_DEFAULT_COMPRESSION);
    }

    if (!mz_zip_writer_finalize_archive(&zip) || !mz_zip_writer_end(&zip)) {
        std::filesystem::remove(tmpPath, ec);
        rep.errorMessage = "No se pudo finalizar el archivo .ora";
        return rep;
    }

    std::filesystem::remove(oraPath, ec);
    std::filesystem::rename(tmpPath, oraPath, ec);
    if (ec) {
        rep.errorMessage = "No se pudo mover .ora al destino";
        return rep;
    }

    rep.success = true;
    rep.layerCount = exportedLayers;
    rep.preservedNotes.push_back("Capas raster RGBA8 (" + std::to_string(exportedLayers) + ")");
    rep.preservedNotes.push_back("Visibilidad, opacidad y modos Normal/Multiply/Add");
    rep.preservedNotes.push_back("Imagen combinada y miniatura estándar");
    if (hasClippingApprox) {
        rep.approximatedNotes.push_back("Máscaras de recorte exportadas como capas raster (OpenRaster v0.0.5 no estandariza clipping)");
    }
    if (hasGroupApprox) {
        rep.approximatedNotes.push_back("Jerarquía de grupos exportada con capas en orden visual");
    }
    return rep;
}

ExchangeReport ImageExchange::importOpenRaster(const std::string& oraPath,
                                               CanvasDocument& outDoc,
                                               const PngDecodeFn& customPngDecoder) {
    ExchangeReport rep{};
    rep.format = "OpenRaster (.ora)";
    rep.filePath = oraPath;

    mz_zip_archive zip{};
    if (!mz_zip_reader_init_file(&zip, oraPath.c_str(), 0)) {
        rep.errorMessage = "No se pudo abrir el archivo ZIP .ora";
        return rep;
    }

    size_t xmlLen = 0;
    void* xmlPtr = mz_zip_reader_extract_file_to_heap(&zip, "stack.xml", &xmlLen, 0);
    if (!xmlPtr || xmlLen == 0) {
        mz_zip_reader_end(&zip);
        rep.errorMessage = "El archivo .ora no contiene stack.xml válido";
        return rep;
    }
    std::string xml(static_cast<const char*>(xmlPtr), xmlLen);
    mz_free(xmlPtr);

    int imgW = 0, imgH = 0;
    const auto imgPos = xml.find("<image");
    if (imgPos != std::string::npos) {
        const auto imgEnd = xml.find('>', imgPos);
        if (imgEnd != std::string::npos) {
            const std::string imgTag = xml.substr(imgPos, imgEnd - imgPos + 1);
            try {
                imgW = std::stoi(extractXmlAttr(imgTag, "w"));
                imgH = std::stoi(extractXmlAttr(imgTag, "h"));
            } catch (...) {
                imgW = 0;
                imgH = 0;
            }
        }
    }

    std::vector<ImportedLayerData> importedTopDown;
    std::size_t scanPos = 0;
    bool anyApproxBlend = false;

    while ((scanPos = xml.find("<layer", scanPos)) != std::string::npos) {
        const std::size_t tagEnd = xml.find('>', scanPos);
        if (tagEnd == std::string::npos) break;
        const std::string tag = xml.substr(scanPos, tagEnd - scanPos + 1);
        scanPos = tagEnd + 1;

        const std::string src = extractXmlAttr(tag, "src");
        if (src.empty()) continue;

        size_t pngLen = 0;
        void* pngMem = mz_zip_reader_extract_file_to_heap(&zip, src.c_str(), &pngLen, 0);
        if (!pngMem || pngLen == 0) {
            if (pngMem) mz_free(pngMem);
            rep.unsupportedNotes.push_back("No se pudo leer capa: " + src);
            continue;
        }

        int lw = 0, lh = 0;
        std::vector<std::uint8_t> rgba;
        bool decoded = false;
        if (customPngDecoder) {
            decoded = customPngDecoder(static_cast<const std::uint8_t*>(pngMem), pngLen, lw, lh, rgba);
        }
        if (!decoded) {
            decoded = decodeBasicPngRgba(static_cast<const std::uint8_t*>(pngMem), pngLen, lw, lh, rgba);
        }
        mz_free(pngMem);

        if (!decoded) {
            rep.unsupportedNotes.push_back("Formato PNG no soportado en " + src);
            continue;
        }

        ImportedLayerData item{};
        item.name = extractXmlAttr(tag, "name");
        if (item.name.empty()) item.name = "Capa ORA";
        const std::string vis = extractXmlAttr(tag, "visibility");
        item.visible = (vis != "hidden");
        const std::string opStr = extractXmlAttr(tag, "opacity");
        if (!opStr.empty()) {
            try { item.opacity = std::clamp(std::stod(opStr), 0.0, 1.0); } catch (...) {}
        }
        const std::string xStr = extractXmlAttr(tag, "x");
        const std::string yStr = extractXmlAttr(tag, "y");
        if (!xStr.empty()) { try { item.offsetX = std::stoi(xStr); } catch (...) {} }
        if (!yStr.empty()) { try { item.offsetY = std::stoi(yStr); } catch (...) {} }

        bool exactBm = true;
        const std::string compOp = extractXmlAttr(tag, "composite-op");
        item.blendMode = svgCompositeOpToBlendMode(compOp, exactBm);
        if (!exactBm) {
            anyApproxBlend = true;
            rep.approximatedNotes.push_back("Modo '" + compOp + "' en '" + item.name + "' aproximado");
        }

        item.width = lw;
        item.height = lh;
        item.rgba = std::move(rgba);
        if (imgW <= 0) imgW = lw;
        if (imgH <= 0) imgH = lh;
        importedTopDown.push_back(std::move(item));
    }

    if (xml.find("<text") != std::string::npos) {
        rep.unsupportedNotes.push_back("Capas de texto vectorial en .ora omitidas (rasteriza antes si es necesario)");
    }
    mz_zip_reader_end(&zip);

    if (importedTopDown.empty() || imgW <= 0 || imgH <= 0) {
        rep.errorMessage = "No se encontraron capas raster válidas dentro de .ora";
        return rep;
    }

    // OpenRaster almacena arriba->abajo; CanvasDocument almacena abajo->arriba
    std::reverse(importedTopDown.begin(), importedTopDown.end());
    const std::string docName = std::filesystem::path(oraPath).stem().string();
    if (!outDoc.loadFromImportedLayers(imgW, imgH, docName, importedTopDown)) {
        rep.errorMessage = "Error cargando capas importadas al documento";
        return rep;
    }

    rep.success = true;
    rep.widthPx = imgW;
    rep.heightPx = imgH;
    rep.layerCount = static_cast<int>(importedTopDown.size());
    rep.preservedNotes.push_back("Dimensiones " + std::to_string(imgW) + "x" + std::to_string(imgH) + " px");
    rep.preservedNotes.push_back("Capas raster importadas (" + std::to_string(rep.layerCount) + "), opacidad y visibilidad");
    if (!anyApproxBlend) {
        rep.preservedNotes.push_back("Modos de composición preservados");
    }
    return rep;
}

bool ImageExchange::importSurfaceFromPngBytes(const std::uint8_t* pngBytes,
                                              std::size_t byteCount,
                                              CanvasDocument& doc,
                                              const std::string& name,
                                              bool makeSeamless,
                                              bool& outApproximatedFromRgb,
                                              const PngDecodeFn& customPngDecoder) {
    outApproximatedFromRgb = false;
    if (!pngBytes || byteCount == 0) return false;
    int w = 0;
    int h = 0;
    std::vector<std::uint8_t> rgba;
    bool decoded = false;
    if (customPngDecoder) {
        decoded = customPngDecoder(pngBytes, byteCount, w, h, rgba);
    }
    if (!decoded) {
        decoded = decodeBasicPngRgba(pngBytes, byteCount, w, h, rgba);
    }
    if (!decoded || w < 4 || h < 4 || rgba.size() < static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4ULL) {
        return false;
    }
    return doc.importCustomPaperImageRgba(w, h, rgba.data(), name, makeSeamless, &outApproximatedFromRgb);
}

} // namespace studio
