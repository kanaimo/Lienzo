#include "BrushImporter.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

namespace studio {

namespace {

// Parser JSON minimalista autocontenido (C++20 puro, compatible MSVC/GCC/Clang) para leer presets MyPaint .myb
struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue>;

struct JsonValue {
    enum class Kind { Null, Bool, Number, String, Array, Object };

    Kind kind = Kind::Null;
    bool boolVal = false;
    double numVal = 0.0;
    std::string strVal;
    JsonArray arrVal;
    JsonObject objVal;

    bool isObject() const noexcept { return kind == Kind::Object; }
    bool isArray() const noexcept { return kind == Kind::Array; }
    bool isNumber() const noexcept { return kind == Kind::Number; }
    bool isString() const noexcept { return kind == Kind::String; }

    const JsonObject* asObject() const noexcept { return isObject() ? &objVal : nullptr; }
    const JsonArray* asArray() const noexcept { return isArray() ? &arrVal : nullptr; }
    double asNumber(double def = 0.0) const noexcept { return isNumber() ? numVal : def; }
    std::string asString(const std::string& def = "") const { return isString() ? strVal : def; }
};

class MiniJsonParser {
public:
    explicit MiniJsonParser(const std::string& src) : m_src(src) {}

    bool parse(JsonValue& out) {
        skipWs();
        if (!parseValue(out)) return false;
        skipWs();
        return true;
    }

private:
    void skipWs() {
        while (m_pos < m_src.size() && std::isspace(static_cast<unsigned char>(m_src[m_pos]))) {
            ++m_pos;
        }
    }

    bool parseValue(JsonValue& out) {
        skipWs();
        if (m_pos >= m_src.size()) return false;
        const char ch = m_src[m_pos];
        if (ch == '{') return parseObject(out);
        if (ch == '[') return parseArray(out);
        if (ch == '"') {
            std::string s;
            if (!parseString(s)) return false;
            out = JsonValue{};
            out.kind = JsonValue::Kind::String;
            out.strVal = std::move(s);
            return true;
        }
        if (ch == 't') {
            if (m_src.compare(m_pos, 4, "true") == 0) {
                m_pos += 4;
                out = JsonValue{};
                out.kind = JsonValue::Kind::Bool;
                out.boolVal = true;
                return true;
            }
            return false;
        }
        if (ch == 'f') {
            if (m_src.compare(m_pos, 5, "false") == 0) {
                m_pos += 5;
                out = JsonValue{};
                out.kind = JsonValue::Kind::Bool;
                out.boolVal = false;
                return true;
            }
            return false;
        }
        if (ch == 'n') {
            if (m_src.compare(m_pos, 4, "null") == 0) {
                m_pos += 4;
                out = JsonValue{};
                out.kind = JsonValue::Kind::Null;
                return true;
            }
            return false;
        }
        return parseNumber(out);
    }

    bool parseString(std::string& out) {
        if (m_pos >= m_src.size() || m_src[m_pos] != '"') return false;
        ++m_pos;
        out.clear();
        while (m_pos < m_src.size()) {
            const char ch = m_src[m_pos++];
            if (ch == '"') return true;
            if (ch == '\\' && m_pos < m_src.size()) {
                const char esc = m_src[m_pos++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    default: out.push_back(esc); break;
                }
            } else {
                out.push_back(ch);
            }
        }
        return false;
    }

    bool parseNumber(JsonValue& out) {
        const std::size_t start = m_pos;
        if (m_pos < m_src.size() && m_src[m_pos] == '-') ++m_pos;
        while (m_pos < m_src.size() &&
               (std::isdigit(static_cast<unsigned char>(m_src[m_pos])) ||
                m_src[m_pos] == '.' || m_src[m_pos] == 'e' || m_src[m_pos] == 'E' ||
                m_src[m_pos] == '+' || m_src[m_pos] == '-')) {
            if ((m_src[m_pos] == '+' || m_src[m_pos] == '-') &&
                m_pos > start && m_src[m_pos - 1] != 'e' && m_src[m_pos - 1] != 'E') {
                break;
            }
            ++m_pos;
        }
        if (m_pos == start) return false;
        try {
            out = JsonValue{};
            out.kind = JsonValue::Kind::Number;
            out.numVal = std::stod(m_src.substr(start, m_pos - start));
            return true;
        } catch (...) {
            return false;
        }
    }

    bool parseArray(JsonValue& out) {
        ++m_pos;
        JsonArray arr;
        skipWs();
        if (m_pos < m_src.size() && m_src[m_pos] == ']') {
            ++m_pos;
            out = JsonValue{};
            out.kind = JsonValue::Kind::Array;
            out.arrVal = std::move(arr);
            return true;
        }
        while (m_pos < m_src.size()) {
            JsonValue elem;
            if (!parseValue(elem)) return false;
            arr.push_back(std::move(elem));
            skipWs();
            if (m_pos < m_src.size() && m_src[m_pos] == ',') {
                ++m_pos;
                continue;
            }
            if (m_pos < m_src.size() && m_src[m_pos] == ']') {
                ++m_pos;
                out = JsonValue{};
                out.kind = JsonValue::Kind::Array;
                out.arrVal = std::move(arr);
                return true;
            }
            return false;
        }
        return false;
    }

    bool parseObject(JsonValue& out) {
        ++m_pos;
        JsonObject obj;
        skipWs();
        if (m_pos < m_src.size() && m_src[m_pos] == '}') {
            ++m_pos;
            out = JsonValue{};
            out.kind = JsonValue::Kind::Object;
            out.objVal = std::move(obj);
            return true;
        }
        while (m_pos < m_src.size()) {
            skipWs();
            std::string key;
            if (!parseString(key)) return false;
            skipWs();
            if (m_pos >= m_src.size() || m_src[m_pos] != ':') return false;
            ++m_pos;
            JsonValue val;
            if (!parseValue(val)) return false;
            obj.emplace(std::move(key), std::move(val));
            skipWs();
            if (m_pos < m_src.size() && m_src[m_pos] == ',') {
                ++m_pos;
                continue;
            }
            if (m_pos < m_src.size() && m_src[m_pos] == '}') {
                ++m_pos;
                out = JsonValue{};
                out.kind = JsonValue::Kind::Object;
                out.objVal = std::move(obj);
                return true;
            }
            return false;
        }
        return false;
    }

    const std::string& m_src;
    std::size_t m_pos = 0;
};

std::uint32_t readBe32(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

std::string toLower(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

} // namespace

PresetCompatibilityReport BrushImporter::importFromFile(const std::string& filePath, BrushPreset& outPreset) {
    const std::filesystem::path p(filePath);
    const std::string ext = toLower(p.extension().string());

    if (ext == ".gbr") {
        return importGimpGbrFile(filePath, outPreset);
    }

    std::ifstream in(filePath, std::ios::binary);
    if (!in) {
        PresetCompatibilityReport rep{};
        rep.success = false;
        rep.sourceFormat = ext.empty() ? "Unknown" : ext;
        rep.errorMessage = "No se pudo abrir el archivo de pincel";
        return rep;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return importMyPaintJsonString(ss.str(), p.stem().string(), outPreset);
}

PresetCompatibilityReport BrushImporter::importMyPaintJsonString(const std::string& jsonText,
                                                                 const std::string& fallbackName,
                                                                 BrushPreset& outPreset) {
    PresetCompatibilityReport rep{};
    rep.sourceFormat = "MyPaint (.myb)";
    rep.backendType = "NativeRasterV2";

    JsonValue root;
    MiniJsonParser parser(jsonText);
    if (!parser.parse(root) || !root.isObject()) {
        rep.success = false;
        rep.errorMessage = "JSON .myb inválido o corrupto";
        return rep;
    }

    const auto* rootObj = root.asObject();
    const JsonObject* settingsObj = nullptr;
    if (auto it = rootObj->find("settings"); it != rootObj->end() && it->second.isObject()) {
        settingsObj = it->second.asObject();
    } else {
        settingsObj = rootObj;
    }

    outPreset = BrushPreset{};
    outPreset.id = "imported_myb_" + (fallbackName.empty() ? "brush" : fallbackName);
    outPreset.name = fallbackName.empty() ? "MyPaint Importado" : fallbackName;
    if (auto itN = rootObj->find("parent_brush_name"); itN != rootObj->end() && itN->second.isString()) {
        const std::string pn = itN->second.asString();
        if (!pn.empty()) outPreset.name = pn;
    }
    outPreset.backendType = "NativeRasterV2";
    outPreset.family = BrushFamily::Inking;
    outPreset.tipKind = TipKind::ProceduralCircle;

    auto readSetting = [&](const std::string& key, double& baseVal, bool& found, const JsonObject** inputsOut = nullptr) {
        auto it = settingsObj->find(key);
        if (it == settingsObj->end() || !it->second.isObject()) {
            found = false;
            return;
        }
        const auto* obj = it->second.asObject();
        if (auto bv = obj->find("base_value"); bv != obj->end() && bv->second.isNumber()) {
            baseVal = bv->second.asNumber();
            found = true;
        }
        if (inputsOut) {
            if (auto iv = obj->find("inputs"); iv != obj->end() && iv->second.isObject()) {
                *inputsOut = iv->second.asObject();
            }
        }
    };

    double v = 0.0;
    bool ok = false;
    const JsonObject* inputs = nullptr;

    // 1. Radio logarítmico -> baseSizePx
    if (readSetting("radius_logarithmic", v, ok, &inputs); ok) {
        outPreset.baseSizePx = std::clamp(std::exp(v) * 2.0, 2.0, 220.0);
        rep.conservedParams.push_back("radius_logarithmic -> baseSizePx");
        if (inputs && inputs->count("pressure")) {
            outPreset.pressureToSize.enabled = true;
            outPreset.pressureToSize.minOut = 0.18;
            outPreset.pressureToSize.maxOut = 1.15;
            rep.approximatedParams.push_back("radius_logarithmic.inputs.pressure -> pressureToSize");
        }
    }

    // 2. Opacidad y flujo
    inputs = nullptr;
    if (readSetting("opaque", v, ok, &inputs); ok) {
        outPreset.opacity = std::clamp(v, 0.05, 1.0);
        rep.conservedParams.push_back("opaque -> opacity");
        if (inputs && inputs->count("pressure")) {
            outPreset.pressureToFlow.enabled = true;
            outPreset.pressureToFlow.minOut = 0.15;
            rep.approximatedParams.push_back("opaque.inputs.pressure -> pressureToFlow");
        }
    }
    if (readSetting("opaque_multiply", v, ok); ok) {
        outPreset.flow = std::clamp(v > 0.0 ? v : 0.7, 0.05, 1.0);
        rep.conservedParams.push_back("opaque_multiply -> flow");
    }

    // 3. Dureza y espaciado
    if (readSetting("hardness", v, ok); ok) {
        outPreset.hardness = std::clamp(v, 0.02, 1.0);
        rep.conservedParams.push_back("hardness");
    }
    if (readSetting("dabs_per_basic_radius", v, ok); ok && v > 0.01) {
        outPreset.spacingRatio = std::clamp(1.0 / v, 0.04, 1.0);
        rep.conservedParams.push_back("dabs_per_basic_radius -> spacingRatio");
    } else if (readSetting("dabs_per_actual_radius", v, ok); ok && v > 0.01) {
        outPreset.spacingRatio = std::clamp(1.0 / v, 0.04, 1.0);
        rep.conservedParams.push_back("dabs_per_actual_radius -> spacingRatio");
    }

    // 4. Punta elíptica / caligrafía
    double ellRatio = 1.0;
    if (readSetting("elliptical_dab_ratio", ellRatio, ok); ok && ellRatio > 1.05) {
        outPreset.aspectRatio = std::clamp(1.0 / ellRatio, 0.15, 1.0);
        outPreset.tipKind = TipKind::ProceduralEllipse;
        outPreset.family = BrushFamily::Calligraphic;
        rep.conservedParams.push_back("elliptical_dab_ratio -> aspectRatio");
    }
    if (readSetting("elliptical_dab_angle", v, ok); ok) {
        outPreset.angleDeg = std::clamp(v, -180.0, 180.0);
        rep.conservedParams.push_back("elliptical_dab_angle -> angleDeg");
    }

    // 5. Dispersión (offset_by_random)
    if (readSetting("offset_by_random", v, ok); ok && v > 0.0) {
        outPreset.scatterRatio = std::clamp(v * 0.25, 0.0, 1.5);
        rep.approximatedParams.push_back("offset_by_random -> scatterRatio");
    }

    // 6. Mezcla / Smudge
    double smudgeVal = 0.0;
    if (readSetting("smudge", smudgeVal, ok); ok && smudgeVal > 0.05) {
        outPreset.family = BrushFamily::SmudgeMix;
        outPreset.tipKind = TipKind::BitmapBristle;
        outPreset.colorRate = std::clamp(1.0 - smudgeVal, 0.05, 1.0);
        rep.conservedParams.push_back("smudge -> colorRate");
        if (readSetting("smudge_length", v, ok); ok) {
            outPreset.smudgeLength = std::clamp(v, 0.0, 0.98);
            rep.conservedParams.push_back("smudge_length");
        } else {
            outPreset.smudgeLength = 0.72;
        }
    }

    // Reportar parámetros avanzados de MyPaint no soportados aún en este backend ligero
    const std::vector<std::string> knownUnsupported = {
        "tracking_noise", "stroke_treshold", "stroke_duration_logarithmic",
        "custom_input", "color_h", "color_s", "color_v", "posterize", "pigment"
    };
    for (const auto& k : knownUnsupported) {
        if (settingsObj->count(k)) {
            outPreset.unsupportedParams.push_back(k);
            rep.unsupportedParams.push_back(k);
        }
    }

    outPreset.approximatedParams = rep.approximatedParams;
    rep.presetId = outPreset.id;
    rep.presetName = outPreset.name;
    rep.success = true;
    return rep;
}

PresetCompatibilityReport BrushImporter::importGimpGbrFile(const std::string& filePath, BrushPreset& outPreset) {
    PresetCompatibilityReport rep{};
    rep.sourceFormat = "GIMP Brush (.gbr)";
    rep.backendType = "NativeRasterV2";

    std::ifstream in(filePath, std::ios::binary);
    if (!in) {
        rep.success = false;
        rep.errorMessage = "No se pudo abrir el archivo .gbr";
        return rep;
    }

    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.size() < 28) {
        rep.success = false;
        rep.errorMessage = "Archivo .gbr demasiado pequeño o inválido";
        return rep;
    }

    const std::uint32_t headerSize = readBe32(&bytes[0]);
    const std::uint32_t version = readBe32(&bytes[4]);
    const std::uint32_t width = readBe32(&bytes[8]);
    const std::uint32_t height = readBe32(&bytes[12]);
    const std::uint32_t bpp = readBe32(&bytes[16]);

    if (headerSize < 20 || headerSize > bytes.size() || width == 0 || height == 0 ||
        width > 1024 || height > 1024 || (bpp != 1 && bpp != 4)) {
        rep.success = false;
        rep.errorMessage = "Cabecera .gbr no compatible (solo 8-bit gris o RGBA hasta 1024px)";
        return rep;
    }

    std::uint32_t spacingPct = 20;
    std::string brushName = std::filesystem::path(filePath).stem().string();

    if (version >= 2 && headerSize >= 28) {
        const std::uint32_t magic = readBe32(&bytes[20]);
        if (magic == 0x47494D50u) { // "GIMP"
            spacingPct = std::clamp<std::uint32_t>(readBe32(&bytes[24]), 4, 200);
            if (headerSize > 28) {
                const std::size_t nameLen = std::min<std::size_t>(headerSize - 28, 256);
                std::string rawName(reinterpret_cast<const char*>(&bytes[28]), nameLen);
                const auto nulPos = rawName.find('\0');
                if (nulPos != std::string::npos) rawName.resize(nulPos);
                if (!rawName.empty()) brushName = rawName;
            }
        }
    } else if (version == 1 && headerSize > 20) {
        std::string rawName(reinterpret_cast<const char*>(&bytes[20]), headerSize - 20);
        const auto nulPos = rawName.find('\0');
        if (nulPos != std::string::npos) rawName.resize(nulPos);
        if (!rawName.empty()) brushName = rawName;
    }

    const std::size_t expectedData = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * static_cast<std::size_t>(bpp);
    if (bytes.size() < headerSize + expectedData) {
        rep.success = false;
        rep.errorMessage = "Datos bitmap truncados dentro de .gbr";
        return rep;
    }

    outPreset = BrushPreset{};
    outPreset.id = "imported_gbr_" + brushName;
    outPreset.name = brushName;
    outPreset.backendType = "NativeRasterV2";
    outPreset.family = BrushFamily::TexturedPencil;
    outPreset.tipKind = TipKind::CustomBitmap;
    outPreset.baseSizePx = std::clamp(static_cast<double>(std::max(width, height)), 8.0, 180.0);
    outPreset.spacingRatio = std::clamp(static_cast<double>(spacingPct) / 100.0, 0.05, 1.0);
    outPreset.opacity = 0.92;
    outPreset.flow = 0.78;
    outPreset.hardness = 0.80;
    outPreset.customTipWidth = static_cast<int>(width);
    outPreset.customTipHeight = static_cast<int>(height);
    outPreset.customTipAlpha.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));

    const std::uint8_t* pix = &bytes[headerSize];
    for (std::size_t i = 0; i < outPreset.customTipAlpha.size(); ++i) {
        if (bpp == 1) {
            outPreset.customTipAlpha[i] = static_cast<float>(pix[i]) / 255.0f;
        } else {
            // RGBA .gbr: combinamos opacidad alfa con luminancia inversa si alfa es opaco
            const float a = static_cast<float>(pix[i * 4 + 3]) / 255.0f;
            outPreset.customTipAlpha[i] = a;
        }
    }

    rep.success = true;
    rep.presetId = outPreset.id;
    rep.presetName = outPreset.name;
    rep.conservedParams = {"customBitmapTip (" + std::to_string(width) + "x" + std::to_string(height) + ")",
                           "spacing (" + std::to_string(spacingPct) + "%)",
                           "brushName"};
    if (bpp == 4) {
        rep.approximatedParams.push_back("Punta RGBA convertida a máscara de opacidad adaptativa al color activo");
    }
    return rep;
}

} // namespace studio
