#include "BrushImporter.hpp"

#include "miniz.h"
#include "sqlite3.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

namespace studio {

namespace {

inline float clamp01f(float v) noexcept {
    return std::max(0.0f, std::min(1.0f, v));
}

std::string toLower(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

std::string trim(const std::string& s) {
    std::size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    std::size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

std::uint16_t readBe16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) | p[1]);
}

std::int16_t readBeI16(const std::uint8_t* p) noexcept {
    return static_cast<std::int16_t>(readBe16(p));
}

std::uint32_t readBe32(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

std::int32_t readBeI32(const std::uint8_t* p) noexcept {
    return static_cast<std::int32_t>(readBe32(p));
}

double readBeDouble(const std::uint8_t* p) noexcept {
    std::uint64_t u = 0;
    for (int i = 0; i < 8; ++i) {
        u = (u << 8) | static_cast<std::uint64_t>(p[i]);
    }
    double d = 0.0;
    std::memcpy(&d, &u, sizeof(d));
    return d;
}

bool readFileBytes(const std::string& path, std::vector<std::uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return !out.empty();
}

std::vector<std::uint8_t> base64Decode(const std::string& in) {
    static constexpr int kInv[256] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
        52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-1,-1,-1,
        -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
        15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
        41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
    };

    std::vector<std::uint8_t> out;
    out.reserve((in.size() * 3) / 4);
    std::uint32_t val = 0;
    int valb = -8;
    for (unsigned char c : in) {
        if (std::isspace(c) || c == '=') continue;
        const int d = kInv[c];
        if (d == -1) continue;
        val = (val << 6) + static_cast<std::uint32_t>(d);
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<std::uint8_t>((val >> valb) & 0xFFu));
            valb -= 8;
        }
    }
    return out;
}

bool zlibDecompress(const std::uint8_t* src, std::size_t srcLen, std::vector<std::uint8_t>& out, std::size_t maxOut = 32ULL * 1024ULL * 1024ULL) {
    if (!src || srcLen == 0) return false;
    mz_stream stream{};
    stream.next_in = src;
    stream.avail_in = static_cast<unsigned int>(srcLen);
    if (mz_inflateInit(&stream) != MZ_OK) return false;

    out.clear();
    std::array<std::uint8_t, 16384> chunk{};
    int status = MZ_OK;
    do {
        stream.next_out = chunk.data();
        stream.avail_out = static_cast<unsigned int>(chunk.size());
        status = mz_inflate(&stream, MZ_NO_FLUSH);
        if (status != MZ_OK && status != MZ_STREAM_END) {
            mz_inflateEnd(&stream);
            return false;
        }
        const std::size_t produced = chunk.size() - static_cast<std::size_t>(stream.avail_out);
        if (out.size() + produced > maxOut) {
            mz_inflateEnd(&stream);
            return false;
        }
        out.insert(out.end(), chunk.data(), chunk.data() + produced);
    } while (status != MZ_STREAM_END);

    mz_inflateEnd(&stream);
    return true;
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

void downsampleMaskMax(const std::vector<float>& src,
                       int srcW,
                       int srcH,
                       int maxDim,
                       std::vector<float>& dst,
                       int& dstW,
                       int& dstH,
                       double* outScaleRatio = nullptr) {
    if (outScaleRatio) *outScaleRatio = 1.0;
    if (srcW <= 0 || srcH <= 0 || src.size() < static_cast<std::size_t>(srcW) * static_cast<std::size_t>(srcH)) {
        dstW = 0;
        dstH = 0;
        dst.clear();
        return;
    }
    const int limit = std::max(16, maxDim);
    if (srcW <= limit && srcH <= limit) {
        dst = src;
        dstW = srcW;
        dstH = srcH;
        return;
    }
    const double scale = static_cast<double>(limit) / static_cast<double>(std::max(srcW, srcH));
    dstW = std::max(1, static_cast<int>(std::lround(srcW * scale)));
    dstH = std::max(1, static_cast<int>(std::lround(srcH * scale)));
    if (outScaleRatio) *outScaleRatio = static_cast<double>(dstW) / static_cast<double>(srcW);
    dst.resize(static_cast<std::size_t>(dstW) * static_cast<std::size_t>(dstH));

    for (int y = 0; y < dstH; ++y) {
        const float sy = (static_cast<float>(y) + 0.5f) * static_cast<float>(srcH) / static_cast<float>(dstH) - 0.5f;
        const int y0 = std::clamp(static_cast<int>(std::floor(sy)), 0, srcH - 1);
        const int y1 = std::clamp(y0 + 1, 0, srcH - 1);
        const float fy = clamp01f(sy - static_cast<float>(y0));
        for (int x = 0; x < dstW; ++x) {
            const float sx = (static_cast<float>(x) + 0.5f) * static_cast<float>(srcW) / static_cast<float>(dstW) - 0.5f;
            const int x0 = std::clamp(static_cast<int>(std::floor(sx)), 0, srcW - 1);
            const int x1 = std::clamp(x0 + 1, 0, srcW - 1);
            const float fx = clamp01f(sx - static_cast<float>(x0));
            const float v00 = src[static_cast<std::size_t>(y0 * srcW + x0)];
            const float v10 = src[static_cast<std::size_t>(y0 * srcW + x1)];
            const float v01 = src[static_cast<std::size_t>(y1 * srcW + x0)];
            const float v11 = src[static_cast<std::size_t>(y1 * srcW + x1)];
            const float a = v00 + (v10 - v00) * fx;
            const float b = v01 + (v11 - v01) * fx;
            dst[static_cast<std::size_t>(y * dstW + x)] = clamp01f(a + (b - a) * fy);
        }
    }
}

void downsampleMaskMax256(const std::vector<float>& src,
                          int srcW,
                          int srcH,
                          std::vector<float>& dst,
                          int& dstW,
                          int& dstH) {
    downsampleMaskMax(src, srcW, srcH, 256, dst, dstW, dstH, nullptr);
}

bool decodePngToAlpha(const std::uint8_t* pngData,
                      std::size_t pngSize,
                      std::vector<float>& outAlpha,
                      int& outW,
                      int& outH,
                      bool invertIfBrightOpaque = true) {
    outAlpha.clear();
    outW = 0;
    outH = 0;
    if (!pngData || pngSize < 33) return false;
    static constexpr std::uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (std::memcmp(pngData, kPngSig, 8) != 0) return false;

    std::uint32_t w = 0, h = 0;
    std::uint8_t bitDepth = 8, colorType = 0, interlace = 0;
    bool hasIhdr = false;
    std::vector<std::uint8_t> plte;
    std::vector<std::uint8_t> idat;

    std::size_t pos = 8;
    while (pos + 12 <= pngSize) {
        const std::uint32_t len = readBe32(pngData + pos);
        const std::uint32_t type = readBe32(pngData + pos + 4);
        pos += 8;
        if (pos + len + 4 > pngSize) return false;
        const std::uint8_t* chunk = pngData + pos;

        if (type == 0x49484452u && len >= 13) { // IHDR
            w = readBe32(chunk);
            h = readBe32(chunk + 4);
            bitDepth = chunk[8];
            colorType = chunk[9];
            interlace = chunk[12];
            hasIhdr = true;
            if (w == 0 || h == 0 || w > 4096 || h > 4096 || interlace != 0 ||
                (bitDepth != 8 && bitDepth != 16)) {
                return false;
            }
        } else if (type == 0x504C5445u) { // PLTE
            plte.assign(chunk, chunk + len);
        } else if (type == 0x49444154u) { // IDAT
            idat.insert(idat.end(), chunk, chunk + len);
        } else if (type == 0x49454E44u) { // IEND
            break;
        }
        pos += len + 4;
    }

    if (!hasIhdr || idat.empty()) return false;

    int channels = 0;
    switch (colorType) {
        case 0: channels = 1; break; // Gray
        case 2: channels = 3; break; // RGB
        case 3: channels = 1; break; // Indexed
        case 4: channels = 2; break; // Gray + Alpha
        case 6: channels = 4; break; // RGBA
        default: return false;
    }
    const int bytesPerSample = (bitDepth == 16) ? 2 : 1;
    const int bpp = channels * bytesPerSample;
    const std::size_t rowBytes = static_cast<std::size_t>(w) * static_cast<std::size_t>(bpp);

    std::vector<std::uint8_t> raw;
    if (!zlibDecompress(idat.data(), idat.size(), raw, (rowBytes + 1) * static_cast<std::size_t>(h) + 64)) {
        return false;
    }
    if (raw.size() < (rowBytes + 1) * static_cast<std::size_t>(h)) return false;

    std::vector<std::uint8_t> prevRow(rowBytes, 0);
    std::vector<std::uint8_t> curRow(rowBytes, 0);
    std::vector<float> fullAlpha(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0.0f);
    std::vector<float> fullLum(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0.0f);
    float minAlpha = 1.0f;

    for (std::uint32_t y = 0; y < h; ++y) {
        const std::size_t rowStart = static_cast<std::size_t>(y) * (rowBytes + 1);
        const std::uint8_t filter = raw[rowStart];
        const std::uint8_t* srcRow = &raw[rowStart + 1];

        for (std::size_t i = 0; i < rowBytes; ++i) {
            const int x = srcRow[i];
            const int a = (i >= static_cast<std::size_t>(bpp)) ? curRow[i - static_cast<std::size_t>(bpp)] : 0;
            const int b = prevRow[i];
            const int c = (i >= static_cast<std::size_t>(bpp)) ? prevRow[i - static_cast<std::size_t>(bpp)] : 0;
            std::uint8_t recon = 0;
            switch (filter) {
                case 0: recon = static_cast<std::uint8_t>(x); break;
                case 1: recon = static_cast<std::uint8_t>((x + a) & 0xFF); break;
                case 2: recon = static_cast<std::uint8_t>((x + b) & 0xFF); break;
                case 3: recon = static_cast<std::uint8_t>((x + ((a + b) >> 1)) & 0xFF); break;
                case 4: recon = static_cast<std::uint8_t>((x + paethPredictor(a, b, c)) & 0xFF); break;
                default: recon = static_cast<std::uint8_t>(x); break;
            }
            curRow[i] = recon;
        }

        for (std::uint32_t x = 0; x < w; ++x) {
            const std::size_t pOff = static_cast<std::size_t>(x) * static_cast<std::size_t>(bpp);
            const std::size_t pxIdx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            float lum = 0.0f;
            float a = 1.0f;
            if (colorType == 0) {
                lum = static_cast<float>(curRow[pOff]) / 255.0f;
                a = 1.0f;
            } else if (colorType == 2) {
                const float r = static_cast<float>(curRow[pOff]) / 255.0f;
                const float g = static_cast<float>(curRow[pOff + bytesPerSample]) / 255.0f;
                const float b = static_cast<float>(curRow[pOff + 2 * bytesPerSample]) / 255.0f;
                lum = 0.299f * r + 0.587f * g + 0.114f * b;
            } else if (colorType == 3) {
                const std::size_t pi = static_cast<std::size_t>(curRow[pOff]) * 3ULL;
                if (pi + 2 < plte.size()) {
                    lum = (0.299f * plte[pi] + 0.587f * plte[pi + 1] + 0.114f * plte[pi + 2]) / 255.0f;
                }
            } else if (colorType == 4) {
                lum = static_cast<float>(curRow[pOff]) / 255.0f;
                a = static_cast<float>(curRow[pOff + bytesPerSample]) / 255.0f;
            } else if (colorType == 6) {
                const float r = static_cast<float>(curRow[pOff]) / 255.0f;
                const float g = static_cast<float>(curRow[pOff + bytesPerSample]) / 255.0f;
                const float b = static_cast<float>(curRow[pOff + 2 * bytesPerSample]) / 255.0f;
                lum = 0.299f * r + 0.587f * g + 0.114f * b;
                a = static_cast<float>(curRow[pOff + 3 * bytesPerSample]) / 255.0f;
            }
            fullLum[pxIdx] = lum;
            fullAlpha[pxIdx] = a;
            if (a < minAlpha) minAlpha = a;
        }
        std::swap(prevRow, curRow);
    }

    // Si el PNG no tiene canal alfa real (opaco por completo), las puntas negras sobre blanco
    // usan (1.0 - luminancia) como máscara, salvo si el borde ya es oscuro (caso máscara invertida).
    if (minAlpha > 0.98f && invertIfBrightOpaque) {
        const float cornerLum = (fullLum.front() + fullLum[w - 1] + fullLum.back()) / 3.0f;
        const bool whiteBg = (cornerLum > 0.5f);
        for (std::size_t i = 0; i < fullAlpha.size(); ++i) {
            fullAlpha[i] = whiteBg ? clamp01f(1.0f - fullLum[i]) : clamp01f(fullLum[i]);
        }
    }

    downsampleMaskMax256(fullAlpha, static_cast<int>(w), static_cast<int>(h), outAlpha, outW, outH);
    return (outW > 0 && outH > 0);
}

// Parser JSON minimalista autocontenido (C++20 puro) para leer presets MyPaint .myb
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
        if (ch == 't' && m_src.compare(m_pos, 4, "true") == 0) {
            m_pos += 4;
            out = JsonValue{};
            out.kind = JsonValue::Kind::Bool;
            out.boolVal = true;
            return true;
        }
        if (ch == 'f' && m_src.compare(m_pos, 5, "false") == 0) {
            m_pos += 5;
            out = JsonValue{};
            out.kind = JsonValue::Kind::Bool;
            out.boolVal = false;
            return true;
        }
        if (ch == 'n' && m_src.compare(m_pos, 4, "null") == 0) {
            m_pos += 4;
            out = JsonValue{};
            out.kind = JsonValue::Kind::Null;
            return true;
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

// =========================================================================
// PHOTOSHOP .ABR HELPERS (v1/v2 y v6+ 8BIM samp / desc / patt)
// =========================================================================
bool decodePackBitsAbrImage(const std::uint8_t* data,
                            std::size_t dataLen,
                            int width,
                            int height,
                            int depth,
                            bool compressed,
                            std::vector<float>& outAlpha,
                            int& outW,
                            int& outH,
                            int maxDim = 256,
                            double* outScaleRatio = nullptr) {
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096 || (depth != 8 && depth != 16)) {
        return false;
    }
    const int bytesPerSample = (depth == 16) ? 2 : 1;
    const std::size_t rowBytes = static_cast<std::size_t>(width) * static_cast<std::size_t>(bytesPerSample);
    std::vector<float> full(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0.0f);

    if (!compressed) {
        if (dataLen < rowBytes * static_cast<std::size_t>(height)) return false;
        for (int y = 0; y < height; ++y) {
            const std::uint8_t* r = data + static_cast<std::size_t>(y) * rowBytes;
            for (int x = 0; x < width; ++x) {
                const float v = (depth == 8)
                    ? static_cast<float>(r[x]) / 255.0f
                    : static_cast<float>(readBe16(r + x * 2)) / 65535.0f;
                full[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] = clamp01f(v);
            }
        }
        downsampleMaskMax(full, width, height, maxDim, outAlpha, outW, outH, outScaleRatio);
        return true;
    }

    const std::size_t tableSize = static_cast<std::size_t>(height) * 2ULL;
    if (dataLen < tableSize) return false;

    std::size_t pos = tableSize;
    std::vector<std::uint8_t> rowBuf(rowBytes, 0);
    for (int y = 0; y < height; ++y) {
        const std::uint16_t packedLen = readBe16(data + static_cast<std::size_t>(y) * 2ULL);
        if (pos + packedLen > dataLen) return false;

        std::fill(rowBuf.begin(), rowBuf.end(), 0);
        const std::uint8_t* rSrc = data + pos;
        std::size_t rp = 0;
        std::size_t wp = 0;
        while (rp < packedLen && wp < rowBytes) {
            const std::int8_t n = static_cast<std::int8_t>(rSrc[rp++]);
            if (n >= 0) {
                const std::size_t count = static_cast<std::size_t>(n) + 1ULL;
                const std::size_t avail = std::min(count, packedLen - rp);
                const std::size_t copyCount = std::min(avail, rowBytes - wp);
                if (copyCount > 0) {
                    std::memcpy(&rowBuf[wp], &rSrc[rp], copyCount);
                }
                rp += avail;
                wp += copyCount;
            } else if (n != -128) {
                const std::size_t count = static_cast<std::size_t>(1 - static_cast<int>(n));
                if (rp >= packedLen) break;
                const std::uint8_t val = rSrc[rp++];
                const std::size_t fillCount = std::min(count, rowBytes - wp);
                if (fillCount > 0) {
                    std::memset(&rowBuf[wp], val, fillCount);
                }
                wp += fillCount;
            }
        }
        pos += packedLen;

        for (int x = 0; x < width; ++x) {
            const float v = (depth == 8)
                ? static_cast<float>(rowBuf[static_cast<std::size_t>(x)]) / 255.0f
                : static_cast<float>(readBe16(&rowBuf[static_cast<std::size_t>(x * 2)])) / 65535.0f;
            full[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] = clamp01f(v);
        }
    }

    downsampleMaskMax(full, width, height, maxDim, outAlpha, outW, outH, outScaleRatio);
    return true;
}

struct AbrSampleTip {
    std::string uuid;
    std::string name;
    int width = 0;
    int height = 0;
    int originalWidth = 0;
    int originalHeight = 0;
    int bitDepth = 8;
    bool downsampled = false;
    std::vector<float> alpha;
};

struct PsPattern {
    std::string uuid;
    std::string name;
    int width = 0;
    int height = 0;
    int originalWidth = 0;
    int originalHeight = 0;
    int bitDepth = 8;
    int colorMode = 1;
    int channelCount = 1;
    bool downsampled = false;
    double scaleRatio = 1.0;
    std::vector<float> alpha;
};

void parsePsPatternBlock(const std::uint8_t* block,
                         std::size_t blockLen,
                         std::vector<PsPattern>& outPatterns) {
    std::size_t pos = 0;
    while (pos + 4 <= blockLen) {
        const std::uint32_t patLen = readBe32(block + pos);
        pos += 4;
        if (patLen == 0 || pos + patLen > blockLen) break;

        const std::uint8_t* pat = block + pos;
        const std::size_t paddedLen = (patLen + 3ULL) & ~3ULL;
        pos += std::min(paddedLen, blockLen - pos);

        if (patLen < 24) continue;
        const std::uint32_t pver = readBe32(pat);
        const std::uint32_t cmode = readBe32(pat + 4);
        const int h = static_cast<int>(readBe16(pat + 8));
        const int w = static_cast<int>(readBe16(pat + 10));
        const std::uint32_t nlen = readBe32(pat + 12);
        if (pver != 1 || w <= 0 || h <= 0 || w > 4096 || h > 4096) continue;

        std::size_t up = 16ULL + static_cast<std::size_t>(nlen) * 2ULL;
        if (up >= patLen) continue;

        std::string patName;
        patName.reserve(nlen);
        for (std::uint32_t i = 0; i < nlen; ++i) {
            const std::uint16_t ch = readBe16(pat + 16ULL + static_cast<std::size_t>(i) * 2ULL);
            if (ch == 0) continue;
            patName.push_back((ch < 128) ? static_cast<char>(ch) : '?');
        }

        const std::size_t ulen = pat[up];
        if (up + 1 + ulen > patLen) continue;
        std::string uid(reinterpret_cast<const char*>(pat + up + 1), ulen);

        std::size_t vmPos = up + 1 + ulen;
        if (cmode == 2) vmPos += 768ULL + 4ULL; // tabla indexada RGB + reserva
        if (vmPos + 28 > patLen) continue;

        const std::uint32_t numChannels = readBe32(pat + vmPos + 24);
        std::size_t cp = vmPos + 28;
        const std::uint32_t readCh = (cmode == 3) ? std::min<std::uint32_t>(numChannels, 3) : 1;

        std::vector<float> accum;
        int validChannels = 0;
        int patW = 0;
        int patH = 0;
        int origPatW = 0;
        int origPatH = 0;
        int patBitDepth = 8;
        double scaleRatio = 1.0;
        for (std::uint32_t ch = 0; ch < readCh && cp + 8 <= patLen; ++ch) {
            const std::uint32_t written = readBe32(pat + cp);
            const std::uint32_t chLen = readBe32(pat + cp + 4);
            cp += 8;
            if (chLen == 0 || cp + chLen > patLen) break;
            const std::uint8_t* chData = pat + cp;
            cp += chLen;
            if (written == 0 || chLen < 23) continue;

            const std::int32_t ct = readBeI32(chData + 4);
            const std::int32_t cl = readBeI32(chData + 8);
            const std::int32_t cb = readBeI32(chData + 12);
            const std::int32_t cr = readBeI32(chData + 16);
            const std::uint16_t depth = readBe16(chData + 20);
            const std::uint8_t compr = chData[22];
            const int cw = cr - cl;
            const int chH = cb - ct;
            if (cw <= 0 || chH <= 0 || cw > 4096 || chH > 4096) continue;
            if (depth != 8 && depth != 16) continue;

            std::vector<float> chAlpha;
            int outW = 0, outH = 0;
            double chScaleRatio = 1.0;
            if (decodePackBitsAbrImage(chData + 23, chLen - 23, cw, chH, depth, compr == 1, chAlpha, outW, outH, 1024, &chScaleRatio)) {
                if (validChannels == 0) {
                    accum = std::move(chAlpha);
                    patW = outW;
                    patH = outH;
                    origPatW = cw;
                    origPatH = chH;
                    patBitDepth = static_cast<int>(depth);
                    scaleRatio = chScaleRatio;
                    validChannels = 1;
                } else if (outW == patW && outH == patH && chAlpha.size() == accum.size()) {
                    for (std::size_t k = 0; k < accum.size(); ++k) {
                        accum[k] += chAlpha[k];
                    }
                    ++validChannels;
                }
            }
        }

        if (validChannels > 0 && patW > 0 && patH > 0) {
            if (validChannels > 1) {
                const float inv = 1.0f / static_cast<float>(validChannels);
                for (float& v : accum) v = clamp01f(v * inv);
            }
            PsPattern tp{};
            tp.uuid = std::move(uid);
            tp.name = std::move(patName);
            tp.width = patW;
            tp.height = patH;
            tp.originalWidth = origPatW;
            tp.originalHeight = origPatH;
            tp.bitDepth = patBitDepth;
            tp.colorMode = static_cast<int>(cmode);
            tp.channelCount = validChannels;
            tp.downsampled = (patW != origPatW || patH != origPatH);
            tp.scaleRatio = scaleRatio;
            tp.alpha = std::move(accum);
            outPatterns.push_back(std::move(tp));
        }
    }
}

DualBrushMode parsePsDualBlendMode(const std::string& modeTag) noexcept {
    const std::string lo = toLower(trim(modeTag));
    if (lo == "linearburn" || lo == "lbrn") return DualBrushMode::LinearBurn;
    if (lo == "cbrn" || lo == "colorburn") return DualBrushMode::ColorBurn;
    if (lo == "drkn" || lo == "darken") return DualBrushMode::Darken;
    if (lo == "subtract" || lo == "sbtr") return DualBrushMode::Subtract;
    if (lo == "mltp" || lo == "multiply") return DualBrushMode::Multiply;
    return DualBrushMode::Multiply;
}

TextureBlendMode parsePsTextureBlendMode(const std::string& modeTag) noexcept {
    const std::string lo = toLower(trim(modeTag));
    if (lo == "mltp" || lo == "multiply") return TextureBlendMode::Multiply;
    if (lo == "sbtr" || lo == "subtract") return TextureBlendMode::Subtract;
    if (lo == "linearheight" || lo == "lnht" || lo == "linearburn" || lo == "lbrn") return TextureBlendMode::LinearHeight;
    if (lo == "hght" || lo == "height") return TextureBlendMode::Height;
    if (lo == "cbrn" || lo == "colorburn") return TextureBlendMode::ColorBurn;
    if (lo == "ovrl" || lo == "overlay") return TextureBlendMode::Overlay;
    if (lo == "cddg" || lo == "colordodge") return TextureBlendMode::ColorDodge;
    return TextureBlendMode::LinearHeight;
}

void hsbToRgb8(double hDeg, double sPct, double bPct, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) noexcept {
    const double h = std::fmod(std::fmod(hDeg, 360.0) + 360.0, 360.0) / 60.0;
    const double s = std::clamp(sPct > 1.0 ? sPct / 100.0 : sPct, 0.0, 1.0);
    const double v = std::clamp(bPct > 1.0 ? bPct / 100.0 : bPct, 0.0, 1.0);
    const int i = static_cast<int>(std::floor(h)) % 6;
    const double f = h - std::floor(h);
    const double p = v * (1.0 - s);
    const double q = v * (1.0 - f * s);
    const double t = v * (1.0 - (1.0 - f) * s);
    double rr = v, gg = t, bb = p;
    switch (i) {
        case 0: rr = v; gg = t; bb = p; break;
        case 1: rr = q; gg = v; bb = p; break;
        case 2: rr = p; gg = v; bb = t; break;
        case 3: rr = p; gg = q; bb = v; break;
        case 4: rr = t; gg = p; bb = v; break;
        default: rr = v; gg = p; bb = q; break;
    }
    r = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(rr * 255.0)), 0, 255));
    g = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(gg * 255.0)), 0, 255));
    b = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(bb * 255.0)), 0, 255));
}

struct AbrParsedPreset {
    std::string name;
    std::string sampledUuid;
    double opacity = 1.0;
    double flow = 1.0;
    bool hasOpacity = false;
    bool hasFlow = false;
    double diameterPx = 32.0;
    double spacingRatio = 0.14;
    double hardness = 1.0;
    bool hasHardness = false;
    double angleDeg = 0.0;
    double aspectRatio = 1.0;
    bool flipX = false;
    bool flipY = false;

    bool hasUseTipDynamicsFlag = false;
    bool useTipDynamics = false;
    bool pressureSize = false;
    double minDiameterRatio = 0.0;
    double sizeJitter = 0.0;
    double minRoundness = 0.08;
    double roundnessJitter = 0.0;
    double angleJitter = 0.0;
    bool angleFollowDirection = false;
    int angleDirectionControl = 0;
    bool tiltSizeDynamics = false;
    bool tiltAngleDynamics = false;
    bool tiltRoundnessDynamics = false;

    bool hasUseTransferFlag = false;
    bool useTransfer = false;
    bool pressureOpacity = false;
    double minOpacityRatio = 0.0;
    double opacityJitter = 0.0;
    bool pressureFlow = false;
    double minFlowRatio = 0.0;

    bool hasUseScatterFlag = false;
    bool useScatter = false;
    double scatterRatio = 0.0;
    int scatterCount = 1;
    bool scatterBothAxes = true;

    bool hasTexture = false;
    bool invertTexture = false;
    bool textureEachTip = false;
    bool protectTexture = false;
    bool texturePressureDepth = false;
    TextureBlendMode textureBlendMode = TextureBlendMode::LinearHeight;
    std::string textureUuid;
    std::string textureName;
    double texScale = 1.0;
    double textureDepth = 1.0;
    double textureMinDepth = 0.0;
    double textureDepthJitter = 0.0;
    double textureContrast = 1.0;
    double textureBrightness = 0.0;

    bool useDualBrush = false;
    DualBrushMode dualMode = DualBrushMode::Multiply;
    double dualDiameterPx = 32.0;
    double dualHardness = 0.25;
    double dualSpacingRatio = 0.80;
    double dualAngleDeg = 0.0;
    double dualAngleJitter = 0.0;
    double dualAspectRatio = 1.0;
    bool dualFlipX = false;
    bool dualFlipY = false;
    bool dualUseScatter = false;
    bool dualBothAxes = true;
    double dualScatterRatio = 0.0;
    int dualCount = 1;
    std::string dualSampledUuid;

    bool hasColor = false;
    bool colorDisabledByFlag = false;
    std::uint8_t colorR = 24;
    std::uint8_t colorG = 28;
    std::uint8_t colorB = 36;
    double colorH = 0.0;
    double colorS = 0.0;
    double colorV = 0.0;
    bool isHsbColor = false;
    bool isEraserMode = false;
};

bool isAsciiUuidLike(const std::uint8_t* p, std::size_t n) noexcept {
    if (n < 36) return false;
    for (std::size_t i = 0; i < 36; ++i) {
        const char ch = static_cast<char>(p[i]);
        const bool ok = (ch == '-') ||
                        (ch >= '0' && ch <= '9') ||
                        (ch >= 'a' && ch <= 'f') ||
                        (ch >= 'A' && ch <= 'F');
        if (!ok) return false;
    }
    return true;
}

void parseAbrSampBlock(const std::uint8_t* block,
                       std::size_t blockLen,
                       std::uint16_t minorVer,
                       std::vector<AbrSampleTip>& outTips,
                       int maxDim = 256) {
    std::size_t pos = 0;
    int idx = 0;
    while (pos + 4 <= blockLen) {
        const std::uint32_t itemLen = readBe32(block + pos);
        pos += 4;
        if (itemLen == 0 || pos + itemLen > blockLen) break;

        const std::uint8_t* item = block + pos;
        const std::size_t paddedLen = (itemLen + 3ULL) & ~3ULL;
        pos += std::min(paddedLen, blockLen - pos);

        AbrSampleTip tip{};
        tip.name = "Punta ABR " + std::to_string(++idx);

        // Detectar UUID ASCII de 36 caracteres dentro de los primeros 64 bytes
        for (std::size_t s = 0; s + 36 <= std::min<std::size_t>(itemLen, 64); ++s) {
            if (isAsciiUuidLike(item + s, itemLen - s)) {
                tip.uuid.assign(reinterpret_cast<const char*>(item + s), 36);
                break;
            }
        }

        // Probar desplazamiento estándar (v6.1 = 47, v6.2 = 301) y respaldo por validación estructural
        auto tryOffset = [&](std::size_t hdrOff) -> bool {
            if (hdrOff + 19 > itemLen) return false;
            const std::int32_t top = readBeI32(item + hdrOff);
            const std::int32_t left = readBeI32(item + hdrOff + 4);
            const std::int32_t bottom = readBeI32(item + hdrOff + 8);
            const std::int32_t right = readBeI32(item + hdrOff + 12);
            const std::uint16_t depth = readBe16(item + hdrOff + 16);
            const std::uint8_t compr = item[hdrOff + 18];

            const std::int64_t w64 = static_cast<std::int64_t>(right) - static_cast<std::int64_t>(left);
            const std::int64_t h64 = static_cast<std::int64_t>(bottom) - static_cast<std::int64_t>(top);
            if (w64 <= 0 || h64 <= 0 || w64 > 4096 || h64 > 4096) return false;
            if (depth != 8 && depth != 16) return false;
            if (compr != 0 && compr != 1) return false;

            const int w = static_cast<int>(w64);
            const int h = static_cast<int>(h64);
            const std::size_t imgOff = hdrOff + 19;
            const std::size_t rem = itemLen - imgOff;

            if (compr == 0) {
                const std::size_t need = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * (depth == 16 ? 2ULL : 1ULL);
                if (rem < need || rem > need + 16) return false;
            } else {
                const std::size_t tableSize = static_cast<std::size_t>(h) * 2ULL;
                if (rem < tableSize) return false;
                std::size_t sumRows = 0;
                for (int r = 0; r < h; ++r) {
                    const std::uint16_t rl = readBe16(item + imgOff + static_cast<std::size_t>(r) * 2ULL);
                    if (rl == 0 || rl > static_cast<std::uint16_t>(w * 4 + 32)) return false;
                    sumRows += rl;
                }
                if (tableSize + sumRows > rem || (rem - (tableSize + sumRows)) > 16) return false;
            }

            if (decodePackBitsAbrImage(item + imgOff, rem, w, h, depth, compr == 1, tip.alpha, tip.width, tip.height, maxDim)) {
                tip.originalWidth = w;
                tip.originalHeight = h;
                tip.bitDepth = static_cast<int>(depth);
                tip.downsampled = (tip.width != w || tip.height != h);
                return true;
            }
            return false;
        };

        bool decoded = false;
        const std::array<std::size_t, 3> candidates = (minorVer >= 2)
            ? std::array<std::size_t, 3>{301, 47, 264}
            : std::array<std::size_t, 3>{47, 301, 43};
        for (std::size_t off : candidates) {
            if (tryOffset(off)) {
                decoded = true;
                break;
            }
        }
        if (!decoded) {
            const std::size_t scanLim = (itemLen > 24) ? std::min<std::size_t>(itemLen - 19, 360) : 0;
            for (std::size_t off = 36; off <= scanLim; ++off) {
                if (tryOffset(off)) {
                    decoded = true;
                    break;
                }
            }
        }

        if (decoded && !tip.alpha.empty()) {
            outTips.push_back(std::move(tip));
        }
    }
}

class AbrDescReader {
public:
    AbrDescReader(const std::uint8_t* data, std::size_t size) : m_d(data), m_n(size) {}

    std::vector<AbrParsedPreset> parse() {
        std::vector<AbrParsedPreset> result;
        if (m_n < 16) return result;
        m_pos = 4;
        skipClassId();
        const std::uint32_t count = readU32();
        for (std::uint32_t i = 0; i < count && m_pos < m_n; ++i) {
            const std::string key = readKey();
            const std::string type = readTag4();
            if (key == "Brsh" && type == "VlLs") {
                const std::uint32_t listLen = readU32();
                for (std::uint32_t b = 0; b < listLen && m_pos < m_n; ++b) {
                    const std::string elemType = readTag4();
                    if (elemType == "Objc" || elemType == "GlbO") {
                        AbrParsedPreset preset{};
                        parsePresetObject(preset);
                        if (!preset.name.empty() || !preset.sampledUuid.empty() || preset.diameterPx > 0.0) {
                            result.push_back(std::move(preset));
                        }
                    } else {
                        skipValue(elemType);
                    }
                }
            } else {
                skipValue(type);
            }
        }
        return result;
    }

private:
    std::uint32_t readU32() noexcept {
        if (m_pos + 4 > m_n) { m_pos = m_n; return 0; }
        const std::uint32_t v = readBe32(m_d + m_pos);
        m_pos += 4;
        return v;
    }

    std::int32_t readI32() noexcept {
        return static_cast<std::int32_t>(readU32());
    }

    double readF64() noexcept {
        if (m_pos + 8 > m_n) { m_pos = m_n; return 0.0; }
        const double v = readBeDouble(m_d + m_pos);
        m_pos += 8;
        return v;
    }

    bool readBool() noexcept {
        if (m_pos >= m_n) return false;
        return m_d[m_pos++] != 0;
    }

    double readNumVal(const std::string& type) noexcept {
        if (type == "UntF") {
            (void)readTag4();
            return readF64();
        }
        if (type == "doub") return readF64();
        if (type == "long") return static_cast<double>(readI32());
        return 0.0;
    }

    std::string readTag4() {
        if (m_pos + 4 > m_n) { m_pos = m_n; return {}; }
        std::string s(reinterpret_cast<const char*>(m_d + m_pos), 4);
        m_pos += 4;
        return s;
    }

    std::string readKey() {
        const std::uint32_t len = readU32();
        if (len == 0) return readTag4();
        if (m_pos + len > m_n) { m_pos = m_n; return {}; }
        std::string s(reinterpret_cast<const char*>(m_d + m_pos), len);
        m_pos += len;
        return s;
    }

    std::string readUnicodeString() {
        const std::uint32_t chars = readU32();
        if (chars == 0 || m_pos + static_cast<std::size_t>(chars) * 2ULL > m_n) {
            if (m_pos + static_cast<std::size_t>(chars) * 2ULL > m_n) m_pos = m_n;
            return {};
        }
        std::string ascii;
        ascii.reserve(chars);
        for (std::uint32_t i = 0; i < chars; ++i) {
            const std::uint16_t ch = readBe16(m_d + m_pos);
            m_pos += 2;
            if (ch == 0) continue;
            ascii.push_back((ch < 128) ? static_cast<char>(ch) : '?');
        }
        return ascii;
    }

    std::string readSmartText() {
        const std::uint32_t len = readU32();
        if (len == 0 || m_pos >= m_n) return {};
        const std::size_t utf16Bytes = static_cast<std::size_t>(len) * 2ULL;
        if (m_pos + utf16Bytes <= m_n &&
            (m_d[m_pos] == 0 ||
             (utf16Bytes >= 2 && m_d[m_pos + utf16Bytes - 2] == 0 && m_d[m_pos + utf16Bytes - 1] == 0))) {
            std::string ascii;
            ascii.reserve(len);
            for (std::uint32_t i = 0; i < len; ++i) {
                const std::uint16_t ch = readBe16(m_d + m_pos);
                m_pos += 2;
                if (ch == 0) continue;
                ascii.push_back((ch < 128) ? static_cast<char>(ch) : '?');
            }
            return ascii;
        }
        const std::size_t take = std::min<std::size_t>(len, m_n - m_pos);
        std::string s(reinterpret_cast<const char*>(m_d + m_pos), take);
        m_pos += take;
        if (!s.empty() && s.back() == '\0') s.pop_back();
        return s;
    }

    void skipUnicodeString() { (void)readUnicodeString(); }
    void skipClassId() {
        skipUnicodeString();
        (void)readKey();
    }

    void parsePresetObject(AbrParsedPreset& out, const std::string& scope = "") {
        skipUnicodeString();
        const std::string classId = readKey();
        if (scope == "FrgC") {
            if (classId == "HSBC" || classId == "HSBColor") out.isHsbColor = true;
        }
        const std::uint32_t count = readU32();
        for (std::uint32_t i = 0; i < count && m_pos < m_n; ++i) {
            const std::string key = readKey();
            const std::string type = readTag4();

            if (type == "Objc" || type == "GlbO") {
                if (scope.empty() && key == "Brsh") {
                    parsePresetObject(out, "Brsh");
                } else if (scope.empty() && key == "dualBrush") {
                    parsePresetObject(out, "dualBrush");
                } else if (scope == "dualBrush" && key == "Brsh") {
                    parsePresetObject(out, "dualBrsh");
                } else if (scope.empty() && key == "Txtr") {
                    parsePresetObject(out, "Txtr");
                } else if (scope.empty() && (key == "FrgC" || key == "foregroundColor" || key == "Clr ")) {
                    parsePresetObject(out, "FrgC");
                } else if (scope.empty() && (key == "szVr" || key == "opVr" || key == "prVr" ||
                                             key == "angleDynamics" || key == "angD" ||
                                             key == "roundnessDynamics" || key == "rndD" ||
                                             key == "scatterDynamics" || key == "textureDepthDynamics")) {
                    const std::string mappedScope = (key == "angD")
                        ? "angleDynamics"
                        : ((key == "rndD") ? "roundnessDynamics" : key);
                    parsePresetObject(out, mappedScope);
                } else if (scope == "dualBrush" && key == "scatterDynamics") {
                    parsePresetObject(out, "dualScatter");
                } else if (scope == "dualBrush" && (key == "angleDynamics" || key == "angD")) {
                    parsePresetObject(out, "dualAngle");
                } else {
                    skipValue(type);
                }
                continue;
            }

            const bool isNum = (type == "UntF" || type == "doub" || type == "long");

            if (scope.empty()) {
                if (key == "Nm  " && type == "TEXT") {
                    out.name = readUnicodeString();
                } else if ((key == "Opct" || key == "opacity") && isNum) {
                    const double v = readNumVal(type);
                    const double norm = (v > 1.0) ? (v / 100.0) : v;
                    out.opacity = std::clamp(norm, 0.01, 1.0);
                    out.hasOpacity = true;
                } else if ((key == "flow" || key == "Flw " || key == "Flow") && isNum) {
                    const double v = readNumVal(type);
                    const double norm = (v > 1.0) ? (v / 100.0) : v;
                    out.flow = std::clamp(norm, 0.01, 1.0);
                    out.hasFlow = true;
                } else if (key == "useTipDynamics" && type == "bool") {
                    out.hasUseTipDynamicsFlag = true;
                    out.useTipDynamics = readBool();
                } else if (key == "useTransfer" && type == "bool") {
                    out.hasUseTransferFlag = true;
                    out.useTransfer = readBool();
                } else if (key == "useScatter" && type == "bool") {
                    out.hasUseScatterFlag = true;
                    out.useScatter = readBool();
                } else if ((key == "includeColor" || key == "useForegroundColor") && type == "bool") {
                    if (!readBool()) out.colorDisabledByFlag = true;
                } else if (key == "useTexture" && type == "bool") {
                    out.hasTexture = readBool();
                } else if ((key == "InvT" || key == "invertTexture") && type == "bool") {
                    out.invertTexture = readBool();
                } else if ((key == "TxtC" || key == "textureEachTip") && type == "bool") {
                    out.textureEachTip = readBool();
                } else if (key == "protectTexture" && type == "bool") {
                    out.protectTexture = readBool();
                } else if (key == "textureBlendMode" && type == "enum") {
                    (void)readKey();
                    out.textureBlendMode = parsePsTextureBlendMode(readKey());
                } else if (key == "mode" && type == "enum") {
                    (void)readKey();
                    const std::string m = toLower(trim(readKey()));
                    if (m == "clr " || m == "clear") out.isEraserMode = true;
                } else if (key == "minimumDiameter" && isNum) {
                    out.minDiameterRatio = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                } else if (key == "minimumRoundness" && isNum) {
                    out.minRoundness = std::clamp(readNumVal(type) / 100.0, 0.08, 1.0);
                } else if (key == "flipX" && type == "bool") {
                    out.flipX = out.flipX || readBool();
                } else if (key == "flipY" && type == "bool") {
                    out.flipY = out.flipY || readBool();
                } else if (key == "bothAxes" && type == "bool") {
                    out.scatterBothAxes = readBool();
                } else if (key == "Cnt " && isNum) {
                    out.scatterCount = std::clamp(static_cast<int>(std::lround(readNumVal(type))), 1, 8);
                } else if ((key == "scatter" || key == "Sctr") && isNum) {
                    out.scatterRatio = std::clamp(readNumVal(type) / 100.0, 0.0, 2.0);
                } else if ((key == "textureScale" || key == "Scl ") && isNum) {
                    out.texScale = std::clamp(readNumVal(type) / 100.0, 0.25, 4.0);
                } else if (key == "textureDepth" && isNum) {
                    out.textureDepth = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                } else if (key == "minimumDepth" && isNum) {
                    out.textureMinDepth = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                } else if (key == "textureContrast" && isNum) {
                    out.textureContrast = std::clamp(1.0 + readNumVal(type) / 100.0, 0.25, 2.5);
                } else if (key == "textureBrightness" && isNum) {
                    out.textureBrightness = std::clamp(readNumVal(type) / 200.0, -0.5, 0.5);
                } else {
                    skipValue(type);
                }
            } else if (scope == "Brsh") {
                if (key == "sampledData" && type == "TEXT") {
                    out.sampledUuid = trim(readSmartText());
                } else if (key == "Nm  " && type == "TEXT" && out.name.empty()) {
                    out.name = readUnicodeString();
                } else if (key == "Dmtr" && isNum) {
                    out.diameterPx = std::clamp(readNumVal(type), 1.0, 1000.0);
                } else if (key == "Spcn" && isNum) {
                    out.spacingRatio = std::clamp(readNumVal(type) / 100.0, 0.01, 1.5);
                } else if (key == "Hrdn" && isNum) {
                    out.hardness = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                    out.hasHardness = true;
                } else if (key == "Angl" && isNum) {
                    out.angleDeg = std::clamp(readNumVal(type), -180.0, 180.0);
                } else if (key == "Rndn" && isNum) {
                    out.aspectRatio = std::clamp(readNumVal(type) / 100.0, 0.12, 1.0);
                } else if (key == "flipX" && type == "bool") {
                    out.flipX = out.flipX || readBool();
                } else if (key == "flipY" && type == "bool") {
                    out.flipY = out.flipY || readBool();
                } else {
                    skipValue(type);
                }
            } else if (scope == "Txtr") {
                if (key == "Idnt" && type == "TEXT") {
                    out.textureUuid = trim(readSmartText());
                } else if (key == "Nm  " && type == "TEXT") {
                    out.textureName = readUnicodeString();
                } else if ((key == "Scl " || key == "textureScale") && isNum) {
                    out.texScale = std::clamp(readNumVal(type) / 100.0, 0.25, 4.0);
                } else {
                    skipValue(type);
                }
            } else if (scope == "FrgC") {
                if (key == "Rd  " && isNum) {
                    out.colorR = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(readNumVal(type))), 0, 255));
                    out.hasColor = true;
                } else if (key == "Grn " && isNum) {
                    out.colorG = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(readNumVal(type))), 0, 255));
                    out.hasColor = true;
                } else if (key == "Bl  " && isNum) {
                    out.colorB = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(readNumVal(type))), 0, 255));
                    out.hasColor = true;
                } else if (key == "H   " && isNum) {
                    out.colorH = readNumVal(type);
                    out.isHsbColor = true;
                    out.hasColor = true;
                } else if (key == "Strt" && isNum) {
                    out.colorS = readNumVal(type);
                    out.isHsbColor = true;
                    out.hasColor = true;
                } else if (key == "Brgh" && isNum) {
                    out.colorV = readNumVal(type);
                    out.isHsbColor = true;
                    out.hasColor = true;
                } else if (key == "Gry " && isNum) {
                    const double gry = std::clamp(readNumVal(type), 0.0, 100.0);
                    const std::uint8_t lum = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround((1.0 - gry / 100.0) * 255.0)), 0, 255));
                    out.colorR = out.colorG = out.colorB = lum;
                    out.hasColor = true;
                } else {
                    skipValue(type);
                }
                if (out.hasColor && out.isHsbColor) {
                    hsbToRgb8(out.colorH, out.colorS, out.colorV, out.colorR, out.colorG, out.colorB);
                }
            } else if (scope == "szVr" || scope == "opVr" || scope == "prVr" ||
                       scope == "angleDynamics" || scope == "roundnessDynamics" ||
                       scope == "scatterDynamics" || scope == "dualScatter" ||
                       scope == "dualAngle" || scope == "textureDepthDynamics") {
                if (key == "bVTy" && type == "long") {
                    const int ctrl = readI32();
                    if (ctrl == 2) {
                        if (scope == "szVr") out.pressureSize = true;
                        else if (scope == "opVr") out.pressureOpacity = true;
                        else if (scope == "prVr") out.pressureFlow = true;
                        else if (scope == "textureDepthDynamics") out.texturePressureDepth = true;
                    } else if (ctrl == 3) {
                        if (scope == "angleDynamics") out.tiltAngleDynamics = true;
                        else if (scope == "roundnessDynamics") out.tiltRoundnessDynamics = true;
                        else if (scope == "szVr") out.tiltSizeDynamics = true;
                    } else if ((ctrl == 6 || ctrl == 7) && scope == "angleDynamics") {
                        out.angleFollowDirection = true;
                        out.angleDirectionControl = ctrl;
                    }
                } else if (key == "Mnm " && isNum) {
                    const double mn = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                    if (scope == "szVr") out.minDiameterRatio = mn;
                    else if (scope == "opVr") out.minOpacityRatio = mn;
                    else if (scope == "prVr") out.minFlowRatio = mn;
                    else if (scope == "roundnessDynamics") out.minRoundness = std::clamp(mn, 0.08, 1.0);
                } else if (key == "jitter" && isNum) {
                    const double j = std::clamp(readNumVal(type) / 100.0, 0.0, 2.0);
                    if (scope == "szVr") out.sizeJitter = std::clamp(j, 0.0, 1.0);
                    else if (scope == "opVr") out.opacityJitter = std::clamp(j, 0.0, 1.0);
                    else if (scope == "angleDynamics") out.angleJitter = std::clamp(j, 0.0, 1.0);
                    else if (scope == "roundnessDynamics") out.roundnessJitter = std::clamp(j, 0.0, 1.0);
                    else if (scope == "scatterDynamics") out.scatterRatio = std::max(out.scatterRatio, j);
                    else if (scope == "dualScatter") out.dualScatterRatio = std::max(out.dualScatterRatio, j);
                    else if (scope == "dualAngle") out.dualAngleJitter = std::clamp(j, 0.0, 1.0);
                    else if (scope == "textureDepthDynamics") out.textureDepthJitter = std::clamp(j, 0.0, 1.0);
                } else {
                    skipValue(type);
                }
            } else if (scope == "dualBrush") {
                if (key == "useDualBrush" && type == "bool") {
                    out.useDualBrush = readBool();
                } else if (key == "useScatter" && type == "bool") {
                    out.dualUseScatter = readBool();
                } else if (key == "bothAxes" && type == "bool") {
                    out.dualBothAxes = readBool();
                } else if (key == "Flip" && type == "bool") {
                    out.dualFlipX = out.dualFlipX || readBool();
                } else if (key == "BlnM" && type == "enum") {
                    (void)readKey();
                    out.dualMode = parsePsDualBlendMode(readKey());
                } else if (key == "Cnt " && isNum) {
                    out.dualCount = std::clamp(static_cast<int>(std::lround(readNumVal(type))), 1, 6);
                } else if (key == "Spcn" && isNum) {
                    out.dualSpacingRatio = std::clamp(readNumVal(type) / 100.0, 0.08, 2.0);
                } else {
                    skipValue(type);
                }
            } else if (scope == "dualBrsh") {
                if (key == "Dmtr" && isNum) {
                    out.dualDiameterPx = std::clamp(readNumVal(type), 2.0, 1000.0);
                } else if (key == "Spcn" && isNum) {
                    out.dualSpacingRatio = std::clamp(readNumVal(type) / 100.0, 0.08, 2.0);
                } else if (key == "Hrdn" && isNum) {
                    out.dualHardness = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                } else if (key == "Angl" && isNum) {
                    out.dualAngleDeg = std::clamp(readNumVal(type), -180.0, 180.0);
                } else if (key == "Rndn" && isNum) {
                    out.dualAspectRatio = std::clamp(readNumVal(type) / 100.0, 0.12, 1.0);
                } else if (key == "flipX" && type == "bool") {
                    out.dualFlipX = out.dualFlipX || readBool();
                } else if (key == "flipY" && type == "bool") {
                    out.dualFlipY = out.dualFlipY || readBool();
                } else if (key == "sampledData" && type == "TEXT") {
                    out.dualSampledUuid = trim(readSmartText());
                } else {
                    skipValue(type);
                }
            } else {
                skipValue(type);
            }
        }
    }

    void skipValue(const std::string& type) {
        if (m_pos >= m_n) return;
        if (type == "Objc" || type == "GlbO") {
            skipClassId();
            const std::uint32_t c = readU32();
            for (std::uint32_t i = 0; i < c && m_pos < m_n; ++i) {
                (void)readKey();
                skipValue(readTag4());
            }
        } else if (type == "VlLs") {
            const std::uint32_t c = readU32();
            for (std::uint32_t i = 0; i < c && m_pos < m_n; ++i) {
                skipValue(readTag4());
            }
        } else if (type == "doub") {
            (void)readF64();
        } else if (type == "UntF") {
            (void)readTag4();
            (void)readF64();
        } else if (type == "TEXT") {
            skipUnicodeString();
        } else if (type == "enum") {
            (void)readKey();
            (void)readKey();
        } else if (type == "long") {
            (void)readU32();
        } else if (type == "comp") {
            (void)readU32();
            (void)readU32();
        } else if (type == "bool") {
            ++m_pos;
        } else if (type == "tdta" || type == "alis") {
            const std::uint32_t len = readU32();
            m_pos += std::min<std::size_t>(len, m_n - m_pos);
        } else if (type == "ObAr") {
            (void)readU32();
            skipClassId();
            (void)readU32();
        } else if (type == "prop" || type == "Clss" || type == "type" || type == "GlbC") {
            skipClassId();
        } else {
            m_pos = m_n;
        }
    }

    const std::uint8_t* m_d = nullptr;
    std::size_t m_n = 0;
    std::size_t m_pos = 0;
};

// =========================================================================
// KRITA .KPP XML HELPER (clean-room C++20)
// =========================================================================
std::string extractAttr(const std::string& attrs, const std::string& name) {
    const std::string k1 = name + "=\"";
    std::size_t p = attrs.find(k1);
    char q = '"';
    if (p == std::string::npos) {
        const std::string k2 = name + "='";
        p = attrs.find(k2);
        q = '\'';
        if (p == std::string::npos) return {};
        p += k2.size();
    } else {
        p += k1.size();
    }
    const std::size_t e = attrs.find(q, p);
    if (e == std::string::npos) return {};
    return attrs.substr(p, e - p);
}

void parseCurveStringInto(const std::string& curveStr, ResponseCurve& curve) {
    // Formato Krita: "0,0;0.45,0.65;1,1;"
    std::vector<std::pair<float, float>> pts;
    std::stringstream ss(curveStr);
    std::string pair;
    while (std::getline(ss, pair, ';')) {
        const auto comma = pair.find(',');
        if (comma == std::string::npos) continue;
        try {
            const float x = clamp01f(std::stof(pair.substr(0, comma)));
            const float y = clamp01f(std::stof(pair.substr(comma + 1)));
            pts.emplace_back(x, y);
        } catch (...) {}
    }
    if (pts.size() >= 2) {
        std::sort(pts.begin(), pts.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        const int n = static_cast<int>(std::min<std::size_t>(pts.size(), 8));
        curve.enabled = true;
        curve.pointCount = n;
        for (int i = 0; i < n; ++i) {
            curve.ptsX[static_cast<std::size_t>(i)] = pts[static_cast<std::size_t>(i)].first;
            curve.ptsY[static_cast<std::size_t>(i)] = pts[static_cast<std::size_t>(i)].second;
        }
    }
}

} // namespace

// =========================================================================
// DISPATCHERS PRINCIPALES
// =========================================================================
PresetCompatibilityReport BrushImporter::importFromFile(const std::string& filePath, BrushPreset& outPreset) {
    const std::filesystem::path p(filePath);
    const std::string ext = toLower(p.extension().string());

    if (ext == ".gbr") {
        return importGimpGbrFile(filePath, outPreset);
    }
    if (ext == ".kpp") {
        return importKppFile(filePath, outPreset);
    }
    if (ext == ".sut") {
        return importSutFile(filePath, outPreset);
    }
    if (ext == ".abr" || ext == ".tpl" || ext == ".bundle") {
        BrushImportBatch batch = importBatchFromFile(filePath);
        if (!batch.success || batch.presets.empty()) {
            PresetCompatibilityReport rep{};
            rep.success = false;
            rep.sourceFormat = batch.sourceFormat;
            rep.errorMessage = batch.errorMessage.empty() ? "El paquete no contiene pinceles válidos" : batch.errorMessage;
            return rep;
        }
        outPreset = batch.presets.front();
        return batch.reports.front();
    }

    std::vector<std::uint8_t> rawBytes;
    if (!readFileBytes(filePath, rawBytes)) {
        PresetCompatibilityReport rep{};
        rep.success = false;
        rep.sourceFormat = ext.empty() ? "Unknown" : ext;
        rep.errorMessage = "No se pudo abrir el archivo de pincel";
        return rep;
    }
    std::string text(reinterpret_cast<const char*>(rawBytes.data()), rawBytes.size());
    return importMyPaintJsonString(text, p.stem().string(), outPreset);
}

BrushImportBatch BrushImporter::importBatchFromFile(const std::string& filePath) {
    const std::filesystem::path p(filePath);
    const std::string ext = toLower(p.extension().string());

    if (ext == ".abr") {
        return importAbrFile(filePath);
    }
    if (ext == ".tpl") {
        return importTplFile(filePath);
    }
    if (ext == ".bundle") {
        return importKritaBundleFile(filePath);
    }

    BrushImportBatch batch{};
    BrushPreset single{};
    const PresetCompatibilityReport rep = importFromFile(filePath, single);
    batch.sourceFormat = rep.sourceFormat;
    batch.success = rep.success;
    batch.errorMessage = rep.errorMessage;
    if (rep.success) {
        if (single.category.empty()) single.category = "Usuario";
        batch.groupName = single.category;
        batch.presets.push_back(std::move(single));
        batch.reports.push_back(rep);
    }
    return batch;
}

// =========================================================================
// 1. ADOBE PHOTOSHOP (.ABR)
// =========================================================================
BrushImportBatch BrushImporter::importAbrFile(const std::string& filePath) {
    BrushImportBatch batch{};
    batch.sourceFormat = "Photoshop Brush (.abr)";
    std::vector<std::uint8_t> bytes;
    if (!readFileBytes(filePath, bytes)) {
        batch.errorMessage = "No se pudo leer el archivo .abr";
        return batch;
    }
    return importAbrBytes(bytes, std::filesystem::path(filePath).stem().string());
}

BrushImportBatch BrushImporter::importAbrBytes(const std::vector<std::uint8_t>& bytes,
                                               const std::string& fallbackName) {
    BrushImportBatch batch{};
    batch.sourceFormat = "Photoshop Brush (.abr)";
    auto sanitizePackStem = [](std::string raw) {
        for (char& ch : raw) {
            if (ch == '_') ch = ' ';
        }
        std::string out;
        bool prevSpace = false;
        for (char ch : raw) {
            const bool isSp = (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n');
            if (isSp) {
                if (!prevSpace && !out.empty()) {
                    out.push_back(' ');
                    prevSpace = true;
                }
            } else {
                out.push_back(ch);
                prevSpace = false;
            }
        }
        while (!out.empty() && (out.back() == ' ' || out.back() == '-' || out.back() == '.')) {
            out.pop_back();
        }
        return out;
    };
    auto finalizeAbrBatchGroup = [&](BrushImportBatch& b, const std::string& defaultPackLabel) {
        if (b.presets.size() > 1) {
            const std::string g = sanitizePackStem(fallbackName);
            b.groupName = g.empty() ? defaultPackLabel : g;
        } else {
            b.groupName = "Usuario";
        }
        for (auto& pr : b.presets) {
            pr.category = b.groupName;
        }
    };

    if (bytes.size() < 4) {
        batch.errorMessage = "Archivo .abr demasiado pequeño o vacío";
        return batch;
    }

    const std::uint16_t majorVer = readBe16(&bytes[0]);
    const std::uint16_t minorVer = readBe16(&bytes[2]);

    // Versión legacy 1 y 2
    if (majorVer == 1 || majorVer == 2) {
        const std::uint16_t count = minorVer;
        std::size_t pos = 4;
        for (std::uint16_t i = 0; i < count && pos + 6 <= bytes.size(); ++i) {
            const std::uint16_t bType = readBe16(&bytes[pos]);
            const std::uint32_t bSize = readBe32(&bytes[pos + 2]);
            pos += 6;
            if (pos + bSize > bytes.size()) break;
            const std::uint8_t* item = &bytes[pos];
            pos += bSize;

            if (bType == 1 && bSize >= 14) {
                BrushPreset p{};
                p.pressureToSize.enabled = false;
                p.pressureToOpacity.enabled = false;
                p.pressureToFlow.enabled = false;
                p.id = "imported_abr_v1_" + std::to_string(i + 1);
                p.name = (fallbackName.empty() ? "ABR" : fallbackName) + " #" + std::to_string(i + 1);
                p.category = "Importados";
                p.family = BrushFamily::Inking;
                p.baseSizePx = std::clamp<double>(readBe16(item + 4) * 2.0, 1.0, 1000.0);
                p.spacingRatio = std::clamp<double>(readBe16(item + 6) / 100.0, 0.01, 1.5);
                p.angleDeg = std::clamp<double>(readBeI16(item + 8), -180.0, 180.0);
                p.aspectRatio = std::clamp<double>(readBe16(item + 10) / 100.0, 0.12, 1.0);
                p.hardness = std::clamp<double>(readBe16(item + 12) / 100.0, 0.0, 1.0);
                p.tipKind = (p.aspectRatio < 0.96) ? TipKind::ProceduralEllipse : TipKind::ProceduralCircle;
                p.provenance.sourceFormat = "Photoshop ABR v1/v2";
                p.provenance.sourceName = p.name;
                captureBrushDefaults(p);

                PresetCompatibilityReport rep{};
                rep.success = true;
                rep.presetId = p.id;
                rep.presetName = p.name;
                rep.sourceFormat = "Photoshop ABR v1/v2";
                rep.backendType = p.backendType;
                rep.conservedParams = {"radius/diameter", "spacing", "angle", "roundness", "hardness"};
                batch.presets.push_back(std::move(p));
                batch.reports.push_back(std::move(rep));
            } else if (bType == 2 && bSize >= 32) {
                const std::uint32_t spacing = readBe32(item + 4);
                std::size_t hdr = (majorVer == 2 && bSize > 9) ? 9 : 8;
                if (majorVer == 2 && hdr < bSize) {
                    const std::size_t nameLen = item[8];
                    hdr = std::min<std::size_t>(bSize, 9 + nameLen);
                }
                if (hdr + 19 <= bSize) {
                    const std::int32_t top = readBeI32(item + hdr);
                    const std::int32_t left = readBeI32(item + hdr + 4);
                    const std::int32_t bottom = readBeI32(item + hdr + 8);
                    const std::int32_t right = readBeI32(item + hdr + 12);
                    const std::uint16_t depth = readBe16(item + hdr + 16);
                    const std::uint8_t compr = item[hdr + 18];
                    const int w = std::max(0, right - left);
                    const int h = std::max(0, bottom - top);
                    std::vector<float> alpha;
                    int outW = 0, outH = 0;
                    if (decodePackBitsAbrImage(item + hdr + 19, bSize - (hdr + 19), w, h, depth, compr == 1, alpha, outW, outH)) {
                        BrushPreset p{};
                        p.pressureToSize.enabled = false;
                        p.pressureToOpacity.enabled = false;
                        p.pressureToFlow.enabled = false;
                        p.id = "imported_abr_s_" + std::to_string(i + 1);
                        p.name = (fallbackName.empty() ? "ABR" : fallbackName) + " #" + std::to_string(i + 1);
                        p.category = "Importados";
                        p.family = BrushFamily::TexturedPencil;
                        p.tipKind = TipKind::CustomBitmap;
                        p.baseSizePx = std::clamp<double>(std::max(w, h), 1.0, 1000.0);
                        p.spacingRatio = std::clamp<double>(spacing / 100.0, 0.01, 1.5);
                        p.hardness = 1.0;
                        p.customTipWidth = outW;
                        p.customTipHeight = outH;
                        p.customTipAlpha = std::move(alpha);
                        p.provenance.sourceFormat = "Photoshop ABR v1/v2 (Sampled)";
                        p.provenance.sourceName = p.name;
                        captureBrushDefaults(p);

                        PresetCompatibilityReport rep{};
                        rep.success = true;
                        rep.presetId = p.id;
                        rep.presetName = p.name;
                        rep.sourceFormat = "Photoshop ABR v1/v2 (Sampled)";
                        rep.backendType = p.backendType;
                        rep.conservedParams = {"sampledTipBitmap", "spacing", "size"};
                        batch.presets.push_back(std::move(p));
                        batch.reports.push_back(std::move(rep));
                    }
                }
            }
        }
        batch.success = !batch.presets.empty();
        if (!batch.success) batch.errorMessage = "No se pudieron decodificar pinceles del archivo .abr v1/v2";
        else finalizeAbrBatchGroup(batch, "Paquete ABR");
        return batch;
    }

    if (majorVer < 6) {
        batch.errorMessage = "Versión de archivo .abr no soportada";
        return batch;
    }

    std::vector<AbrSampleTip> sampleTips;
    std::vector<PsPattern> patterns;
    std::vector<AbrParsedPreset> descPresets;

    std::size_t pos = 4;
    while (pos + 12 <= bytes.size()) {
        if (std::memcmp(&bytes[pos], "8BIM", 4) != 0) break;
        std::string key(reinterpret_cast<const char*>(&bytes[pos + 4]), 4);
        const std::uint32_t blockLen = readBe32(&bytes[pos + 8]);
        pos += 12;
        if (pos + blockLen > bytes.size()) break;

        if (key == "samp") {
            parseAbrSampBlock(&bytes[pos], blockLen, minorVer, sampleTips, 1024);
        } else if (key == "patt") {
            parsePsPatternBlock(&bytes[pos], blockLen, patterns);
        } else if (key == "desc") {
            AbrDescReader reader(&bytes[pos], blockLen);
            auto parsed = reader.parse();
            descPresets.insert(descPresets.end(), parsed.begin(), parsed.end());
        }

        const std::size_t padded = (static_cast<std::size_t>(blockLen) + 3ULL) & ~3ULL;
        pos += std::min(padded, bytes.size() - pos);
    }

    std::map<std::string, std::size_t> tipByUuid;
    for (std::size_t i = 0; i < sampleTips.size(); ++i) {
        if (!sampleTips[i].uuid.empty()) tipByUuid[toLower(sampleTips[i].uuid)] = i;
    }
    std::map<std::string, std::size_t> patByUuid;
    for (std::size_t i = 0; i < patterns.size(); ++i) {
        if (!patterns[i].uuid.empty()) patByUuid[toLower(patterns[i].uuid)] = i;
    }

    std::vector<bool> tipUsed(sampleTips.size(), false);
    int outSeq = 0;

    for (const auto& dp : descPresets) {
        BrushPreset p{};
        p.pressureToSize.enabled = false;
        p.pressureToOpacity.enabled = false;
        p.pressureToFlow.enabled = false;
        p.id = "imported_abr_" + std::to_string(++outSeq);
        p.name = dp.name.empty() ? ((fallbackName.empty() ? "ABR" : fallbackName) + " #" + std::to_string(outSeq)) : dp.name;
        p.category = "Importados";
        p.baseSizePx = std::clamp(dp.diameterPx, 1.0, 1000.0);
        p.spacingRatio = std::clamp(dp.spacingRatio, 0.01, 1.5);
        p.hardness = std::clamp(dp.hardness, 0.0, 1.0);
        p.angleDeg = std::clamp(dp.angleDeg, -180.0, 180.0);
        p.aspectRatio = std::clamp(dp.aspectRatio, 0.12, 1.0);
        p.opacity = std::clamp(dp.opacity, 0.01, 1.0);
        p.flow = std::clamp(dp.flow, 0.01, 1.0);
        p.isEraser = dp.isEraserMode;
        if (dp.hasColor && !dp.colorDisabledByFlag) {
            p.color = ColorRGBA8{dp.colorR, dp.colorG, dp.colorB, 255};
            p.hasPresetColor = true;
        }

        p.provenance.sourceFormat = "Photoshop ABR v6+";
        p.provenance.sourceName = p.name;
        p.provenance.sourceUuid = dp.sampledUuid;
        p.surfaceConfig.tipTextureAnchor = SurfaceAnchorMode::StampAnchored;
        p.surfaceConfig.materialAnchor = dp.hasTexture
            ? (dp.textureEachTip ? SurfaceAnchorMode::Rolling : SurfaceAnchorMode::DocumentAnchored)
            : SurfaceAnchorMode::Auto;
        p.surfaceConfig.documentSupport = DocumentSupportMode::Auto;

        PresetCompatibilityReport rep{};
        rep.sourceFormat = "Photoshop ABR v6+";
        rep.backendType = p.backendType;
        rep.presetId = p.id;
        rep.presetName = p.name;
        rep.conservedParams = {"diameter", "spacing", "angle", "roundness"};
        if (dp.hasOpacity) rep.conservedParams.push_back("opacity");
        if (dp.hasFlow) rep.conservedParams.push_back("flow");
        if (p.hasPresetColor) rep.conservedParams.push_back("foregroundColor");

        int matchedIdx = -1;
        if (!dp.sampledUuid.empty()) {
            const auto it = tipByUuid.find(toLower(dp.sampledUuid));
            if (it != tipByUuid.end()) {
                matchedIdx = static_cast<int>(it->second);
            }
        }
        if (matchedIdx >= 0) {
            tipUsed[static_cast<std::size_t>(matchedIdx)] = true;
            const auto& tip = sampleTips[static_cast<std::size_t>(matchedIdx)];
            p.tipKind = TipKind::CustomBitmap;
            p.family = (dp.hasTexture || dp.useDualBrush) ? BrushFamily::TexturedPencil : BrushFamily::Inking;
            p.customTipWidth = tip.width;
            p.customTipHeight = tip.height;
            p.customTipAlpha = tip.alpha;
            if (!dp.hasHardness) p.hardness = 1.0;
            rep.conservedParams.push_back("sampledTipBitmap (" + std::to_string(tip.width) + "x" + std::to_string(tip.height) + ")");
        } else {
            p.tipKind = (p.aspectRatio < 0.96) ? TipKind::ProceduralEllipse : TipKind::ProceduralCircle;
            p.family = (p.aspectRatio < 0.70) ? BrushFamily::Calligraphic : BrushFamily::Inking;
            p.canvasAbsorption = dp.hasTexture ? 1.0 : 0.0;
            if (dp.hasHardness) rep.conservedParams.push_back("hardness");
        }

        const bool tipDynActive = !dp.hasUseTipDynamicsFlag || dp.useTipDynamics;
        const bool transferActive = !dp.hasUseTransferFlag || dp.useTransfer;
        const bool scatterActive = !dp.hasUseScatterFlag || dp.useScatter;

        if (tipDynActive) {
            if (dp.pressureSize) {
                p.pressureToSize.enabled = true;
                p.pressureToSize.minOut = std::clamp(dp.minDiameterRatio, 0.0, 1.0);
                rep.conservedParams.push_back("pressureToSize");
            }
            if (dp.angleFollowDirection) {
                p.followStrokeDirection = true;
                rep.conservedParams.push_back(dp.angleDirectionControl == 7
                    ? "angleFollowDirection (bVTy=7)"
                    : "angleFollowDirection (bVTy=6)");
            }
            if (dp.tiltAngleDynamics || dp.tiltRoundnessDynamics || dp.tiltSizeDynamics) {
                if (dp.tiltRoundnessDynamics) p.tiltToAspect = 0.50;
                if (dp.tiltAngleDynamics) p.tiltToAngle = 0.70;
                if (dp.tiltSizeDynamics) p.tiltToSize = {true, 0.0, 65.0, 1.0, 0.35, 1.0, false};
                rep.approximatedParams.push_back("tiltDynamics");
            }
            p.minRoundness = std::clamp(dp.minRoundness, 0.08, 1.0);
            p.roundnessJitter = std::clamp(dp.roundnessJitter, 0.0, 1.0);
            p.sizeJitter = std::clamp(dp.sizeJitter, 0.0, 1.0);
            p.rotationJitter = std::clamp(dp.angleJitter, 0.0, 1.0);
        }

        if (transferActive) {
            if (dp.pressureOpacity) {
                p.pressureToOpacity.enabled = true;
                p.pressureToOpacity.minOut = std::clamp(dp.minOpacityRatio, 0.0, 0.95);
                rep.conservedParams.push_back("pressureToOpacity");
            }
            if (dp.pressureFlow) {
                p.pressureToFlow.enabled = true;
                p.pressureToFlow.minOut = std::clamp(dp.minFlowRatio, 0.0, 0.95);
                rep.conservedParams.push_back("pressureToFlow");
            }
            p.opacityJitter = std::clamp(dp.opacityJitter, 0.0, 1.0);
        }

        p.tipFlipX = dp.flipX;
        p.tipFlipY = dp.flipY;

        if (scatterActive) {
            p.scatterRatio = std::clamp(dp.scatterRatio, 0.0, 2.0);
            p.scatterCount = std::clamp(dp.scatterCount, 1, 8);
            p.scatterBothAxes = dp.scatterBothAxes;
            if (p.scatterRatio > 0.01) {
                rep.conservedParams.push_back("scatter");
            }
        }

        if (dp.hasTexture) {
            p.hasPaperGrain = true;
            p.canvasAbsorption = 1.0;
            p.tipGrainScale = dp.texScale;
            p.tipGrainContrast = dp.textureContrast;
            p.tipGrainBrightness = dp.textureBrightness;
            p.tipGrainStrength = 1.0;
            p.textureDepth = std::clamp(dp.textureDepth, 0.0, 1.0);
            p.textureMinDepth = std::clamp(dp.textureMinDepth, 0.0, 1.0);
            p.textureDepthJitter = std::clamp(dp.textureDepthJitter, 0.0, 1.0);
            p.texturePressureDepth = dp.texturePressureDepth;
            p.textureBlendMode = dp.textureBlendMode;
            p.softTexturing = true;
            p.grainMode = dp.textureEachTip ? GrainMode::Rolling : GrainMode::Texturized;
            p.protectTexture = dp.protectTexture;
            if (!dp.textureUuid.empty()) {
                const auto pit = patByUuid.find(toLower(dp.textureUuid));
                if (pit != patByUuid.end()) {
                    const auto& pat = patterns[pit->second];
                    p.customGrainWidth = pat.width;
                    p.customGrainHeight = pat.height;
                    p.customGrainAlpha = pat.alpha;
                    if (pat.scaleRatio > 0.05 && pat.scaleRatio < 0.999) {
                        p.tipGrainScale = std::clamp(p.tipGrainScale * pat.scaleRatio, 0.25, 4.0);
                    }
                    if (dp.invertTexture) {
                        for (float& v : p.customGrainAlpha) v = 1.0f - v;
                    }
                    rep.conservedParams.push_back("texturePattern (" + pat.name + ")");
                }
            }
            rep.conservedParams.push_back("photoshopTexture");
        } else {
            p.hasPaperGrain = false;
            p.canvasAbsorption = 0.0;
            p.tipGrainStrength = 0.0;
        }

        if (dp.useDualBrush) {
            p.dualBrushEnabled = true;
            p.dualBrushMode = dp.dualMode;
            p.dualSizeRatio = std::clamp(dp.dualDiameterPx / std::max(1.0, p.baseSizePx), 0.20, 5.0);
            p.dualHardness = dp.dualHardness;
            p.dualSpacingRatio = std::clamp(dp.dualSpacingRatio, 0.08, 2.0);
            p.dualAngleDeg = dp.dualAngleDeg;
            p.dualAngleJitter = dp.dualAngleJitter;
            p.dualAspectRatio = dp.dualAspectRatio;
            p.dualFlipX = dp.dualFlipX;
            p.dualRandomFlipY = dp.dualFlipY;
            p.dualBothAxes = dp.dualBothAxes;
            p.dualScatterRatio = dp.dualUseScatter ? dp.dualScatterRatio : 0.0;
            p.dualCount = dp.dualCount;
            if (!dp.dualSampledUuid.empty()) {
                const auto dit = tipByUuid.find(toLower(dp.dualSampledUuid));
                if (dit != tipByUuid.end()) {
                    const auto& dtip = sampleTips[dit->second];
                    p.dualTipKind = TipKind::CustomBitmap;
                    p.dualTipWidth = dtip.width;
                    p.dualTipHeight = dtip.height;
                    p.dualTipAlpha = dtip.alpha;
                } else {
                    p.dualTipKind = TipKind::ProceduralCircle;
                }
            } else {
                p.dualTipKind = TipKind::ProceduralCircle;
            }
            rep.conservedParams.push_back("dualBrush");
        }

        rep.success = true;
        p.approximatedParams = rep.approximatedParams;
        captureBrushDefaults(p);
        batch.presets.push_back(std::move(p));
        batch.reports.push_back(std::move(rep));
    }

    // Añadir cualquier punta muestreada que no tuviera entrada en desc
    for (std::size_t i = 0; i < sampleTips.size(); ++i) {
        if (tipUsed[i]) continue;
        const auto& tip = sampleTips[i];
        BrushPreset p{};
        p.pressureToSize.enabled = false;
        p.pressureToOpacity.enabled = false;
        p.pressureToFlow.enabled = false;
        p.id = "imported_abr_tip_" + std::to_string(++outSeq);
        p.name = (fallbackName.empty() ? "ABR" : fallbackName) + " Tip #" + std::to_string(i + 1);
        p.category = "Importados";
        p.family = BrushFamily::Inking;
        p.tipKind = TipKind::CustomBitmap;
        p.baseSizePx = std::clamp<double>(std::max(tip.width, tip.height), 1.0, 1000.0);
        p.spacingRatio = 0.14;
        p.opacity = 1.0;
        p.flow = 1.0;
        p.hardness = 1.0;
        p.hasPaperGrain = false;
        p.canvasAbsorption = 0.0;
        p.tipGrainStrength = 0.0;
        p.customTipWidth = tip.width;
        p.customTipHeight = tip.height;
        p.customTipAlpha = tip.alpha;
        p.provenance.sourceFormat = "Photoshop ABR v6+ (Sampled)";
        p.provenance.sourceName = p.name;
        p.provenance.sourceUuid = tip.uuid;
        captureBrushDefaults(p);

        PresetCompatibilityReport rep{};
        rep.success = true;
        rep.presetId = p.id;
        rep.presetName = p.name;
        rep.sourceFormat = "Photoshop ABR v6+ (Sampled)";
        rep.backendType = p.backendType;
        rep.conservedParams = {"sampledTipBitmap (" + std::to_string(tip.width) + "x" + std::to_string(tip.height) + ")"};
        rep.approximatedParams = {"spacing por defecto"};
        batch.presets.push_back(std::move(p));
        batch.reports.push_back(std::move(rep));
    }

    batch.success = !batch.presets.empty();
    if (!batch.success) {
        batch.errorMessage = "No se encontraron puntas ni descriptores de pincel legibles en el archivo .abr";
    } else {
        finalizeAbrBatchGroup(batch, "Paquete ABR");
    }
    return batch;
}

// =========================================================================
// 1b. ADOBE PHOTOSHOP TOOL PRESETS (.TPL / 8BTP)
// =========================================================================
namespace {

using TplPattern = PsPattern;

struct TplParsedTool {
    std::string name;
    std::string toolClass;
    std::string groupName;
    double opacity = 1.0;
    double flow = 1.0;

    // Punta principal
    double diameterPx = 24.0;
    double spacingRatio = 0.12;
    double hardness = 1.0;
    bool hasHardness = false;
    double angleDeg = 0.0;
    double aspectRatio = 1.0;
    bool flipX = false;
    bool flipY = false;
    std::string sampledUuid;
    std::string tipName;

    // Dinámicas
    bool hasUseTipDynamicsFlag = false;
    bool useTipDynamics = false;
    bool pressureSize = false;
    double minDiameterRatio = 0.0;
    double minRoundness = 0.08;
    double sizeJitter = 0.0;
    double roundnessJitter = 0.0;
    bool hasUseTransferFlag = false;
    bool useTransfer = false;
    bool pressureOpacity = false;
    double minOpacityRatio = 0.0;
    double opacityJitter = 0.0;
    bool pressureFlow = false;
    double minFlowRatio = 0.0;
    double angleJitter = 0.0;
    bool angleFollowDirection = false;
    int angleDirectionControl = 0;
    bool tiltSizeDynamics = false;
    bool tiltAngleDynamics = false;
    bool tiltRoundnessDynamics = false;
    bool hasUseScatterFlag = false;
    bool useScatter = false;
    double scatterRatio = 0.0;
    int scatterCount = 1;
    bool scatterBothAxes = true;

    // Textura embebida
    bool useTexture = false;
    bool invertTexture = false;
    bool textureEachTip = false;
    bool protectTexture = false;
    bool texturePressureDepth = false;
    TextureBlendMode textureBlendMode = TextureBlendMode::LinearHeight;
    std::string textureUuid;
    std::string textureName;
    double textureScale = 1.0;
    double textureDepth = 1.0;
    double textureMinDepth = 0.0;
    double textureDepthJitter = 0.0;
    double textureContrast = 1.0;
    double textureBrightness = 0.0;

    // Pincel Dual
    bool useDualBrush = false;
    DualBrushMode dualMode = DualBrushMode::Multiply;
    double dualDiameterPx = 32.0;
    double dualHardness = 0.25;
    double dualSpacingRatio = 0.80;
    double dualAngleDeg = 0.0;
    double dualAngleJitter = 0.0;
    double dualAspectRatio = 1.0;
    bool dualFlipX = false;
    bool dualFlipY = false;
    bool dualUseScatter = false;
    bool dualBothAxes = true;
    double dualScatterRatio = 0.0;
    int dualCount = 1;
    std::string dualSampledUuid;

    // Color incluido y modo de herramienta
    bool hasColor = false;
    bool colorDisabledByFlag = false;
    std::uint8_t colorR = 24;
    std::uint8_t colorG = 28;
    std::uint8_t colorB = 36;
    double colorH = 0.0;
    double colorS = 0.0;
    double colorV = 0.0;
    bool isHsbColor = false;
    bool isEraserMode = false;

    // Procedencia de valores originales y claves omitidas/no identificadas (Plan A)
    double rawDiameterPx = 24.0;
    double rawOpacity = 1.0;
    double rawFlow = 1.0;
    std::vector<RawParamRecord> skippedParams;
};

bool isKnownUnsupportedTplKey(const std::string& key) noexcept {
    static const std::array<const char*, 19> kUnsupported = {
        "useColorDynamics", "clVr", "hue", "saturation", "brightness", "purity",
        "colorDynamicsPerTip", "Wtdg", "Rpt ", "Nose", "useBrushPose",
        "smoothing", "smoothingValue", "bristleTip",
        "wet", "load", "mix", "cleanBrush", "sampleAllLayers"
    };
    for (const char* k : kUnsupported) {
        if (key == k) return true;
    }
    return false;
}

class TplDescReader {
public:
    TplDescReader(const std::uint8_t* data, std::size_t size) : m_d(data), m_n(size) {}

    std::vector<TplParsedTool> parseAll() {
        std::vector<TplParsedTool> out;
        if (m_n < 8) return out;
        const std::uint32_t count = readU32();
        for (std::uint32_t i = 0; i < count && m_pos + 8 <= m_n; ++i) {
            const std::string presetName = readUtf16();
            const std::uint32_t ver = readU32();
            if (ver != 16) break;

            TplParsedTool tool{};
            tool.name = presetName;
            parseObject(tool, "");
            if (!tool.toolClass.empty()) {
                out.push_back(std::move(tool));
            }
        }
        return out;
    }

private:
    std::uint32_t readU32() noexcept {
        if (m_pos + 4 > m_n) { m_pos = m_n; return 0; }
        const std::uint32_t v = readBe32(m_d + m_pos);
        m_pos += 4;
        return v;
    }

    std::int32_t readI32() noexcept {
        return static_cast<std::int32_t>(readU32());
    }

    double readF64() noexcept {
        if (m_pos + 8 > m_n) { m_pos = m_n; return 0.0; }
        const double v = readBeDouble(m_d + m_pos);
        m_pos += 8;
        return v;
    }

    bool readBool() noexcept {
        if (m_pos >= m_n) return false;
        return m_d[m_pos++] != 0;
    }

    std::string readTag4() {
        if (m_pos + 4 > m_n) { m_pos = m_n; return {}; }
        std::string s(reinterpret_cast<const char*>(m_d + m_pos), 4);
        m_pos += 4;
        return s;
    }

    std::string readKey() {
        const std::uint32_t len = readU32();
        if (len == 0) return readTag4();
        if (m_pos + len > m_n) { m_pos = m_n; return {}; }
        std::string s(reinterpret_cast<const char*>(m_d + m_pos), len);
        m_pos += len;
        return s;
    }

    std::string readUtf16() {
        const std::uint32_t chars = readU32();
        const std::size_t need = static_cast<std::size_t>(chars) * 2ULL;
        if (chars == 0 || m_pos + need > m_n) {
            if (m_pos + need > m_n) m_pos = m_n;
            return {};
        }
        std::string s;
        s.reserve(chars);
        for (std::uint32_t i = 0; i < chars; ++i) {
            const std::uint16_t ch = readBe16(m_d + m_pos);
            m_pos += 2;
            if (ch == 0) continue;
            s.push_back((ch < 128) ? static_cast<char>(ch) : '?');
        }
        return s;
    }

    double readNumVal(const std::string& type) noexcept {
        if (type == "UntF") {
            (void)readTag4();
            return readF64();
        }
        if (type == "doub") return readF64();
        if (type == "long") return static_cast<double>(readI32());
        return 0.0;
    }

    void skipClassId() {
        (void)readUtf16();
        (void)readKey();
    }

    void parseObject(TplParsedTool& t, const std::string& scope) {
        (void)readUtf16();
        const std::string classId = readKey();
        if (scope.empty()) {
            t.toolClass = classId;
        }
        const std::uint32_t cnt = readU32();
        for (std::uint32_t i = 0; i < cnt && m_pos < m_n; ++i) {
            const std::string key = readKey();
            const std::string type = readTag4();

            if (type == "Objc" || type == "GlbO") {
                if (scope.empty() && key == "Brsh") {
                    parseObject(t, "Brsh");
                } else if (scope.empty() && key == "dualBrush") {
                    parseObject(t, "dualBrush");
                } else if (scope == "dualBrush" && key == "Brsh") {
                    parseObject(t, "dualBrsh");
                } else if (scope.empty() && key == "Txtr") {
                    parseObject(t, "Txtr");
                } else if (scope.empty() && (key == "FrgC" || key == "foregroundColor" || key == "Clr ")) {
                    parseObject(t, "FrgC");
                } else if (scope.empty() && (key == "szVr" || key == "opVr" || key == "prVr" ||
                                             key == "angleDynamics" || key == "angD" ||
                                             key == "roundnessDynamics" || key == "rndD" ||
                                             key == "scatterDynamics" || key == "textureDepthDynamics")) {
                    const std::string mappedScope = (key == "angD")
                        ? "angleDynamics"
                        : ((key == "rndD") ? "roundnessDynamics" : key);
                    parseObject(t, mappedScope);
                } else if (scope == "dualBrush" && key == "scatterDynamics") {
                    parseObject(t, "dualScatter");
                } else if (scope == "dualBrush" && (key == "angleDynamics" || key == "angD")) {
                    parseObject(t, "dualAngle");
                } else {
                    if (t.skippedParams.size() < 128) {
                        t.skippedParams.push_back(RawParamRecord{scope, key, type, "Objc"});
                    }
                    skipObjectBody();
                }
                continue;
            }

            const bool isNum = (type == "long" || type == "doub" || type == "UntF");

            if (scope.empty()) {
                if ((key == "Opct" || key == "opacity") && isNum) {
                    const double v = readNumVal(type);
                    const double norm = (v > 1.0) ? (v / 100.0) : v;
                    t.rawOpacity = norm;
                    t.opacity = std::clamp(norm, 0.01, 1.0);
                } else if ((key == "flow" || key == "Flw " || key == "Flow") && isNum) {
                    const double v = readNumVal(type);
                    const double norm = (v > 1.0) ? (v / 100.0) : v;
                    t.rawFlow = norm;
                    t.flow = std::clamp(norm, 0.01, 1.0);
                } else if (key == "useTipDynamics" && type == "bool") {
                    t.hasUseTipDynamicsFlag = true;
                    t.useTipDynamics = readBool();
                } else if (key == "useTransfer" && type == "bool") {
                    t.hasUseTransferFlag = true;
                    t.useTransfer = readBool();
                } else if (key == "useScatter" && type == "bool") {
                    t.hasUseScatterFlag = true;
                    t.useScatter = readBool();
                } else if ((key == "includeColor" || key == "useForegroundColor") && type == "bool") {
                    if (!readBool()) t.colorDisabledByFlag = true;
                } else if (key == "useTexture" && type == "bool") {
                    t.useTexture = readBool();
                } else if ((key == "InvT" || key == "invertTexture") && type == "bool") {
                    t.invertTexture = readBool();
                } else if ((key == "TxtC" || key == "textureEachTip") && type == "bool") {
                    t.textureEachTip = readBool();
                } else if (key == "protectTexture" && type == "bool") {
                    t.protectTexture = readBool();
                } else if (key == "textureBlendMode" && type == "enum") {
                    (void)readKey();
                    const std::string val = readKey();
                    t.textureBlendMode = parsePsTextureBlendMode(val);
                } else if (key == "mode" && type == "enum") {
                    (void)readKey();
                    const std::string m = toLower(trim(readKey()));
                    if (m == "clr " || m == "clear") t.isEraserMode = true;
                } else if (key == "minimumDiameter" && isNum) {
                    t.minDiameterRatio = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                } else if (key == "minimumRoundness" && isNum) {
                    t.minRoundness = std::clamp(readNumVal(type) / 100.0, 0.08, 1.0);
                } else if (key == "flipX" && type == "bool") {
                    t.flipX = t.flipX || readBool();
                } else if (key == "flipY" && type == "bool") {
                    t.flipY = t.flipY || readBool();
                } else if (key == "bothAxes" && type == "bool") {
                    t.scatterBothAxes = readBool();
                } else if (key == "Cnt " && isNum) {
                    t.scatterCount = std::clamp(static_cast<int>(std::lround(readNumVal(type))), 1, 8);
                } else if ((key == "scatter" || key == "Sctr") && isNum) {
                    t.scatterRatio = std::clamp(readNumVal(type) / 100.0, 0.0, 2.0);
                } else if ((key == "textureScale" || key == "Scl ") && isNum) {
                    t.textureScale = std::clamp(readNumVal(type) / 100.0, 0.25, 4.0);
                } else if (key == "textureDepth" && isNum) {
                    t.textureDepth = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                } else if (key == "minimumDepth" && isNum) {
                    t.textureMinDepth = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                } else if (key == "textureContrast" && isNum) {
                    t.textureContrast = std::clamp(1.0 + readNumVal(type) / 100.0, 0.25, 2.5);
                } else if (key == "textureBrightness" && isNum) {
                    t.textureBrightness = std::clamp(readNumVal(type) / 200.0, -0.5, 0.5);
                } else if (type == "TEXT" &&
                           (key == "group" || key == "Grp " || key == "category" || key == "Cat " ||
                            key == "pack" || key == "set " || key == "collection" ||
                            key == "toolGroup" || key == "brushSet")) {
                    const std::string g = trim(readUtf16());
                    if (!g.empty() && t.groupName.empty()) {
                        t.groupName = g;
                    }
                } else {
                    if (t.skippedParams.size() < 128) {
                        t.skippedParams.push_back(RawParamRecord{scope, key, type, ""});
                    }
                    skipValue(type);
                }
            } else if (scope == "Brsh") {
                if (key == "Dmtr" && isNum) {
                    const double rawD = readNumVal(type);
                    t.rawDiameterPx = rawD;
                    t.diameterPx = std::clamp(rawD, 1.0, 1000.0);
                } else if (key == "Spcn" && isNum) {
                    t.spacingRatio = std::clamp(readNumVal(type) / 100.0, 0.01, 1.5);
                } else if (key == "Hrdn" && isNum) {
                    t.hardness = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                    t.hasHardness = true;
                } else if (key == "Angl" && isNum) {
                    t.angleDeg = std::clamp(readNumVal(type), -180.0, 180.0);
                } else if (key == "Rndn" && isNum) {
                    t.aspectRatio = std::clamp(readNumVal(type) / 100.0, 0.12, 1.0);
                } else if (key == "flipX" && type == "bool") {
                    t.flipX = t.flipX || readBool();
                } else if (key == "flipY" && type == "bool") {
                    t.flipY = t.flipY || readBool();
                } else if (key == "sampledData" && type == "TEXT") {
                    t.sampledUuid = trim(readUtf16());
                } else if (key == "Nm  " && type == "TEXT") {
                    t.tipName = readUtf16();
                } else {
                    skipValue(type);
                }
            } else if (scope == "Txtr") {
                if (key == "Idnt" && type == "TEXT") {
                    t.textureUuid = trim(readUtf16());
                } else if (key == "Nm  " && type == "TEXT") {
                    t.textureName = readUtf16();
                } else if ((key == "Scl " || key == "textureScale") && isNum) {
                    t.textureScale = std::clamp(readNumVal(type) / 100.0, 0.25, 4.0);
                } else {
                    skipValue(type);
                }
            } else if (scope == "FrgC") {
                if (classId == "HSBC" || classId == "HSBColor") t.isHsbColor = true;
                if (key == "Rd  " && isNum) {
                    t.colorR = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(readNumVal(type))), 0, 255));
                    t.hasColor = true;
                } else if (key == "Grn " && isNum) {
                    t.colorG = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(readNumVal(type))), 0, 255));
                    t.hasColor = true;
                } else if (key == "Bl  " && isNum) {
                    t.colorB = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(readNumVal(type))), 0, 255));
                    t.hasColor = true;
                } else if (key == "H   " && isNum) {
                    t.colorH = readNumVal(type);
                    t.isHsbColor = true;
                    t.hasColor = true;
                } else if (key == "Strt" && isNum) {
                    t.colorS = readNumVal(type);
                    t.isHsbColor = true;
                    t.hasColor = true;
                } else if (key == "Brgh" && isNum) {
                    t.colorV = readNumVal(type);
                    t.isHsbColor = true;
                    t.hasColor = true;
                } else if (key == "Gry " && isNum) {
                    const double gry = std::clamp(readNumVal(type), 0.0, 100.0);
                    const std::uint8_t lum = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround((1.0 - gry / 100.0) * 255.0)), 0, 255));
                    t.colorR = t.colorG = t.colorB = lum;
                    t.hasColor = true;
                } else {
                    skipValue(type);
                }
                if (t.hasColor && t.isHsbColor) {
                    hsbToRgb8(t.colorH, t.colorS, t.colorV, t.colorR, t.colorG, t.colorB);
                }
            } else if (scope == "szVr" || scope == "opVr" || scope == "prVr" ||
                       scope == "angleDynamics" || scope == "roundnessDynamics" ||
                       scope == "scatterDynamics" || scope == "dualScatter" ||
                       scope == "dualAngle" || scope == "textureDepthDynamics") {
                if (key == "bVTy" && type == "long") {
                    const int ctrl = readI32();
                    if (ctrl == 2) {
                        if (scope == "szVr") t.pressureSize = true;
                        else if (scope == "opVr") t.pressureOpacity = true;
                        else if (scope == "prVr") t.pressureFlow = true;
                        else if (scope == "textureDepthDynamics") t.texturePressureDepth = true;
                    } else if (ctrl == 3) {
                        if (scope == "angleDynamics") t.tiltAngleDynamics = true;
                        else if (scope == "roundnessDynamics") t.tiltRoundnessDynamics = true;
                        else if (scope == "szVr") t.tiltSizeDynamics = true;
                    } else if ((ctrl == 6 || ctrl == 7) && scope == "angleDynamics") {
                        t.angleFollowDirection = true;
                        t.angleDirectionControl = ctrl;
                    }
                } else if (key == "Mnm " && isNum) {
                    const double mn = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                    if (scope == "szVr") t.minDiameterRatio = mn;
                    else if (scope == "opVr") t.minOpacityRatio = mn;
                    else if (scope == "prVr") t.minFlowRatio = mn;
                    else if (scope == "roundnessDynamics") t.minRoundness = std::clamp(mn, 0.08, 1.0);
                } else if (key == "jitter" && isNum) {
                    const double j = std::clamp(readNumVal(type) / 100.0, 0.0, 2.0);
                    if (scope == "szVr") t.sizeJitter = std::clamp(j, 0.0, 1.0);
                    else if (scope == "opVr") t.opacityJitter = std::clamp(j, 0.0, 1.0);
                    else if (scope == "angleDynamics") t.angleJitter = std::clamp(j, 0.0, 1.0);
                    else if (scope == "roundnessDynamics") t.roundnessJitter = std::clamp(j, 0.0, 1.0);
                    else if (scope == "scatterDynamics") t.scatterRatio = std::max(t.scatterRatio, j);
                    else if (scope == "dualScatter") t.dualScatterRatio = std::max(t.dualScatterRatio, j);
                    else if (scope == "dualAngle") t.dualAngleJitter = std::clamp(j, 0.0, 1.0);
                    else if (scope == "textureDepthDynamics") t.textureDepthJitter = std::clamp(j, 0.0, 1.0);
                } else {
                    skipValue(type);
                }
            } else if (scope == "dualBrush") {
                if (key == "useDualBrush" && type == "bool") {
                    t.useDualBrush = readBool();
                } else if (key == "useScatter" && type == "bool") {
                    t.dualUseScatter = readBool();
                } else if (key == "bothAxes" && type == "bool") {
                    t.dualBothAxes = readBool();
                } else if (key == "Flip" && type == "bool") {
                    t.dualFlipX = t.dualFlipX || readBool();
                } else if (key == "BlnM" && type == "enum") {
                    (void)readKey();
                    const std::string val = readKey();
                    t.dualMode = parsePsDualBlendMode(val);
                } else if (key == "Cnt " && isNum) {
                    t.dualCount = std::clamp(static_cast<int>(std::lround(readNumVal(type))), 1, 6);
                } else if (key == "Spcn" && isNum) {
                    t.dualSpacingRatio = std::clamp(readNumVal(type) / 100.0, 0.08, 2.0);
                } else {
                    skipValue(type);
                }
            } else if (scope == "dualBrsh") {
                if (key == "Dmtr" && isNum) {
                    t.dualDiameterPx = std::clamp(readNumVal(type), 2.0, 1000.0);
                } else if (key == "Spcn" && isNum) {
                    t.dualSpacingRatio = std::clamp(readNumVal(type) / 100.0, 0.08, 2.0);
                } else if (key == "Hrdn" && isNum) {
                    t.dualHardness = std::clamp(readNumVal(type) / 100.0, 0.0, 1.0);
                } else if (key == "Angl" && isNum) {
                    t.dualAngleDeg = std::clamp(readNumVal(type), -180.0, 180.0);
                } else if (key == "Rndn" && isNum) {
                    t.dualAspectRatio = std::clamp(readNumVal(type) / 100.0, 0.12, 1.0);
                } else if (key == "flipX" && type == "bool") {
                    t.dualFlipX = t.dualFlipX || readBool();
                } else if (key == "flipY" && type == "bool") {
                    t.dualFlipY = t.dualFlipY || readBool();
                } else if (key == "sampledData" && type == "TEXT") {
                    t.dualSampledUuid = trim(readUtf16());
                } else {
                    skipValue(type);
                }
            } else {
                skipValue(type);
            }
        }
    }

    void skipObjectBody() {
        skipClassId();
        const std::uint32_t c = readU32();
        for (std::uint32_t i = 0; i < c && m_pos < m_n; ++i) {
            (void)readKey();
            skipValue(readTag4());
        }
    }

    void skipValue(const std::string& type) {
        if (m_pos >= m_n) return;
        if (type == "Objc" || type == "GlbO") {
            skipObjectBody();
        } else if (type == "VlLs") {
            const std::uint32_t c = readU32();
            for (std::uint32_t i = 0; i < c && m_pos < m_n; ++i) {
                skipValue(readTag4());
            }
        } else if (type == "doub") {
            (void)readF64();
        } else if (type == "UntF") {
            (void)readTag4();
            (void)readF64();
        } else if (type == "TEXT") {
            (void)readUtf16();
        } else if (type == "enum") {
            (void)readKey();
            (void)readKey();
        } else if (type == "long") {
            (void)readU32();
        } else if (type == "comp") {
            (void)readU32();
            (void)readU32();
        } else if (type == "bool") {
            ++m_pos;
        } else if (type == "tdta" || type == "alis") {
            const std::uint32_t len = readU32();
            m_pos += std::min<std::size_t>(len, m_n - m_pos);
        } else if (type == "ObAr") {
            (void)readU32();
            skipClassId();
            (void)readU32();
        } else if (type == "prop" || type == "Clss" || type == "type" || type == "GlbC") {
            skipClassId();
        } else {
            m_pos = m_n;
        }
    }

    const std::uint8_t* m_d = nullptr;
    std::size_t m_n = 0;
    std::size_t m_pos = 0;
};

bool isSupportedTplBrushClass(const std::string& toolClass) noexcept {
    return (toolClass == "PbTl" ||
            toolClass == "PcTl" ||
            toolClass == "ErTl" ||
            toolClass == "SmTl" ||
            toolClass == "MixB");
}

std::string cleanTplToolName(const std::string& raw) {
    // Convertir "$$$/Presets/.../Key=Visible Name" en "Visible Name"
    if (raw.rfind("$$$/", 0) == 0) {
        const auto eq = raw.find('=');
        if (eq != std::string::npos && eq + 1 < raw.size()) {
            return trim(raw.substr(eq + 1));
        }
    }
    return trim(raw);
}

std::string sanitizeImportGroupName(const std::string& raw) {
    std::string s = trim(raw);
    const auto lower = toLower(s);
    for (const std::string& ext : {std::string(".tpl"), std::string(".abr"), std::string(".bundle"),
                                   std::string(".kpp"), std::string(".sut"), std::string(".myb"),
                                   std::string(".gbr")}) {
        if (lower.size() > ext.size() && lower.substr(lower.size() - ext.size()) == ext) {
            s.resize(s.size() - ext.size());
            break;
        }
    }
    if (s.size() > 4) {
        const std::string tail = toLower(s.substr(s.size() - 4));
        if (tail == "_tpl" || tail == " tpl" || tail == "-tpl") {
            s.resize(s.size() - 4);
        }
    }
    std::string out;
    out.reserve(s.size());
    bool prevSpace = false;
    for (char ch : s) {
        if (ch == '_' || ch == '\t' || ch == '\r' || ch == '\n') ch = ' ';
        if (ch == ' ') {
            if (!prevSpace && !out.empty()) {
                out.push_back(' ');
                prevSpace = true;
            }
        } else {
            out.push_back(ch);
            prevSpace = false;
        }
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '-' || out.back() == '.')) {
        out.pop_back();
    }
    std::size_t start = 0;
    while (start < out.size() && (out[start] == ' ' || out[start] == '-' || out[start] == '.')) {
        ++start;
    }
    return out.substr(start);
}

std::string humanizeCamelPackName(const std::string& raw) {
    std::string cleaned = sanitizeImportGroupName(raw);
    std::string out;
    out.reserve(cleaned.size() + 8);
    for (std::size_t i = 0; i < cleaned.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(cleaned[i]);
        if (i > 0 && std::isupper(c)) {
            const unsigned char prev = static_cast<unsigned char>(cleaned[i - 1]);
            const bool nextLower = (i + 1 < cleaned.size() &&
                                    std::islower(static_cast<unsigned char>(cleaned[i + 1])));
            if (std::islower(prev) || std::isdigit(prev) || (std::isupper(prev) && nextLower)) {
                if (!out.empty() && out.back() != ' ') out.push_back(' ');
            }
        }
        out.push_back(cleaned[i]);
    }
    return sanitizeImportGroupName(out);
}

std::string inferTplGroupName(const std::vector<TplParsedTool>& tools,
                              const std::vector<std::size_t>& order,
                              const std::string& fallbackName) {
    // 1. Buscar metadato explícito de grupo/categoría/colección en los descriptores .tpl
    if (!order.empty()) {
        std::map<std::string, int> explicitCounts;
        int explicitTotal = 0;
        for (std::size_t idx : order) {
            const std::string g = sanitizeImportGroupName(tools[idx].groupName);
            if (!g.empty()) {
                explicitCounts[g]++;
                ++explicitTotal;
            }
        }
        if (explicitTotal > 0) {
            std::string best;
            int bestCount = 0;
            for (const auto& [k, v] : explicitCounts) {
                if (v > bestCount) { best = k; bestCount = v; }
            }
            if (!best.empty() && bestCount * 10 >= explicitTotal * 6) {
                return best;
            }
        }

        // 2. Buscar prefijo de paquete localizado de Photoshop: $$$/Presets/Tools/<PackName>/...
        std::map<std::string, int> locCounts;
        int locTotal = 0;
        constexpr const char* kPrefix = "$$$/Presets/Tools/";
        const std::size_t kPrefixLen = std::strlen(kPrefix);
        for (std::size_t idx : order) {
            const std::string& nm = tools[idx].name;
            if (nm.rfind(kPrefix, 0) == 0) {
                const std::size_t slash = nm.find('/', kPrefixLen);
                if (slash != std::string::npos && slash > kPrefixLen) {
                    const std::string packRaw = nm.substr(kPrefixLen, slash - kPrefixLen);
                    const std::string packName = humanizeCamelPackName(packRaw);
                    if (!packName.empty()) {
                        locCounts[packName]++;
                        ++locTotal;
                    }
                }
            }
        }
        if (locTotal > 0 && locTotal * 10 >= static_cast<int>(order.size()) * 6) {
            std::string best;
            int bestCount = 0;
            for (const auto& [k, v] : locCounts) {
                if (v > bestCount) { best = k; bestCount = v; }
            }
            if (!best.empty() && bestCount * 10 >= locTotal * 6) {
                return best;
            }
        }
    }

    // 3. Respaldo determinista: nombre legible del archivo .tpl
    const std::string stemGroup = sanitizeImportGroupName(fallbackName);
    if (!stemGroup.empty()) {
        return stemGroup;
    }
    return "Paquete TPL";
}

} // namespace

BrushImportBatch BrushImporter::importTplFile(const std::string& filePath) {
    BrushImportBatch batch{};
    batch.sourceFormat = "Photoshop Tool Presets (.tpl)";
    std::vector<std::uint8_t> bytes;
    if (!readFileBytes(filePath, bytes)) {
        batch.errorMessage = "No se pudo leer el archivo .tpl";
        return batch;
    }
    return importTplBytes(bytes, std::filesystem::path(filePath).stem().string());
}

BrushImportBatch BrushImporter::importTplBytes(const std::vector<std::uint8_t>& bytes,
                                               const std::string& fallbackName) {
    BrushImportBatch batch{};
    batch.sourceFormat = "Photoshop Tool Presets (.tpl)";
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "8BTP", 4) != 0) {
        batch.errorMessage = "El archivo .tpl no tiene una cabecera válida (8BTP)";
        return batch;
    }

    const std::uint32_t sectionCount = readBe32(&bytes[8]);
    std::size_t pos = 12;
    std::vector<AbrSampleTip> tips;
    std::vector<PsPattern> patterns;
    std::vector<TplParsedTool> tools;

    for (std::uint32_t i = 0; i < sectionCount && pos + 12 <= bytes.size(); ++i) {
        if (std::memcmp(&bytes[pos], "8BIM", 4) != 0) break;
        const std::string tag(reinterpret_cast<const char*>(&bytes[pos + 4]), 4);
        const std::uint32_t secLen = readBe32(&bytes[pos + 8]);
        pos += 12;
        if (pos + secLen > bytes.size()) break;

        if (tag == "tpbd") {
            parseAbrSampBlock(&bytes[pos], secLen, 1, tips, 1024);
        } else if (tag == "tppa") {
            parsePsPatternBlock(&bytes[pos], secLen, patterns);
        } else if (tag == "tptp") {
            TplDescReader reader(&bytes[pos], secLen);
            tools = reader.parseAll();
        }
        pos += secLen;
    }

    std::map<std::string, std::size_t> tipByUuid;
    for (std::size_t i = 0; i < tips.size(); ++i) {
        if (!tips[i].uuid.empty()) tipByUuid[toLower(tips[i].uuid)] = i;
    }
    std::map<std::string, std::size_t> patByUuid;
    for (std::size_t i = 0; i < patterns.size(); ++i) {
        if (!patterns[i].uuid.empty()) patByUuid[toLower(patterns[i].uuid)] = i;
    }

    // Priorizar pinceles (PbTl/PcTl) primero y deduplicar por nombre limpio + clase
    std::vector<std::size_t> order;
    order.reserve(tools.size());
    for (std::size_t i = 0; i < tools.size(); ++i) {
        if (isSupportedTplBrushClass(tools[i].toolClass)) {
            order.push_back(i);
        }
    }
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        const bool aMain = (tools[a].toolClass == "PbTl" || tools[a].toolClass == "PcTl");
        const bool bMain = (tools[b].toolClass == "PbTl" || tools[b].toolClass == "PcTl");
        if (aMain != bMain) return aMain;
        const bool aLocal = (tools[a].name.rfind("$$$/", 0) == 0);
        const bool bLocal = (tools[b].name.rfind("$$$/", 0) == 0);
        return !aLocal && bLocal;
    });

    const std::string resolvedTplGroup = inferTplGroupName(tools, order, fallbackName);
    batch.groupName = resolvedTplGroup;

    std::map<std::string, bool> seenKeys;
    int seq = 0;
    for (std::size_t idx : order) {
        const auto& t = tools[idx];
        std::string visibleName = cleanTplToolName(t.name);
        if (visibleName.empty()) {
            visibleName = (fallbackName.empty() ? "TPL" : fallbackName) + " #" + std::to_string(seq + 1);
        }
        const std::string dedupKey = toLower(t.toolClass) + "|" + toLower(visibleName);
        if (seenKeys.count(dedupKey)) continue;
        seenKeys[dedupKey] = true;

        BrushPreset p{};
        p.pressureToSize.enabled = false;
        p.pressureToOpacity.enabled = false;
        p.pressureToFlow.enabled = false;
        p.id = "imported_tpl_" + std::to_string(++seq);
        p.name = visibleName;
        p.category = resolvedTplGroup;
        p.backendType = "NativeRasterV3";
        p.baseSizePx = std::clamp(t.diameterPx, 1.0, 1000.0);
        p.opacity = t.opacity;
        p.flow = t.flow;
        p.spacingRatio = std::clamp(t.spacingRatio, 0.01, 1.5);
        p.hardness = t.hasHardness ? std::clamp(t.hardness, 0.0, 1.0) : 1.0;
        p.angleDeg = t.angleDeg;
        p.aspectRatio = t.aspectRatio;
        if (t.hasColor && !t.colorDisabledByFlag) {
            p.color = ColorRGBA8{t.colorR, t.colorG, t.colorB, 255};
            p.hasPresetColor = true;
        }

        p.provenance.sourceFormat = "Photoshop Tool Preset (.tpl)";
        p.provenance.sourceName = t.name;
        p.provenance.sourceUuid = t.sampledUuid;
        p.provenance.sourceToolClass = t.toolClass;
        p.surfaceConfig.tipTextureAnchor = SurfaceAnchorMode::StampAnchored;
        p.surfaceConfig.materialAnchor = t.useTexture
            ? (t.textureEachTip ? SurfaceAnchorMode::Rolling : SurfaceAnchorMode::DocumentAnchored)
            : SurfaceAnchorMode::Auto;
        p.surfaceConfig.documentSupport = DocumentSupportMode::Auto;
        p.rawSourceParams = t.skippedParams;

        PresetCompatibilityReport rep{};
        rep.success = true;
        rep.presetId = p.id;
        rep.presetName = p.name;
        rep.sourceFormat = p.provenance.sourceFormat;
        rep.backendType = p.backendType;

        auto auditParam = [&](const std::string& key,
                              ParamStatus status,
                              const std::string& rawVal,
                              const std::string& detail) {
            ParamCompatibilityEntry e{key, status, rawVal, detail};
            p.paramAudit.push_back(e);
            rep.entries.push_back(std::move(e));
            switch (status) {
                case ParamStatus::Exact:
                case ParamStatus::Transformed:
                    rep.conservedParams.push_back(key);
                    break;
                case ParamStatus::Approximated:
                    rep.approximatedParams.push_back(key);
                    p.approximatedParams.push_back(key);
                    break;
                case ParamStatus::Unsupported:
                case ParamStatus::Unidentified:
                    rep.unsupportedParams.push_back(key);
                    p.unsupportedParams.push_back(key);
                    break;
            }
        };

        const bool sizeClamped = (std::abs(t.rawDiameterPx - p.baseSizePx) > 0.01);
        auditParam("baseSizePx",
                   sizeClamped ? ParamStatus::Transformed : ParamStatus::Exact,
                   std::to_string(t.rawDiameterPx),
                   sizeClamped ? "Acotado a [1..1000] px" : "Conservado sin transformación");
        const bool opClamped = (std::abs(t.rawOpacity - p.opacity) > 0.001);
        auditParam("opacity",
                   opClamped ? ParamStatus::Transformed : ParamStatus::Exact,
                   std::to_string(t.rawOpacity),
                   opClamped ? "Acotado a [0.01..1.0]" : "Conservado");
        const bool flClamped = (std::abs(t.rawFlow - p.flow) > 0.001);
        auditParam("flow",
                   flClamped ? ParamStatus::Transformed : ParamStatus::Exact,
                   std::to_string(t.rawFlow),
                   flClamped ? "Acotado a [0.01..1.0]" : "Conservado");
        auditParam("spacingRatio", ParamStatus::Exact, std::to_string(p.spacingRatio), "Conservado");
        auditParam("hardness", ParamStatus::Approximated, std::to_string(p.hardness), "LUT smoothstep vs curva PS");
        if (p.hasPresetColor) {
            auditParam("foregroundColor", ParamStatus::Exact,
                       std::to_string(p.color.r) + "," + std::to_string(p.color.g) + "," + std::to_string(p.color.b),
                       "Color incluido del preset .tpl");
        }

        if (t.toolClass == "ErTl" || t.isEraserMode) {
            p.isEraser = true;
            p.family = BrushFamily::Inking;
        } else if (t.toolClass == "SmTl" || t.toolClass == "MixB") {
            p.family = BrushFamily::SmudgeMix;
            p.smudgeLength = 0.72;
            p.colorRate = (t.toolClass == "MixB") ? 0.30 : 0.0;
            p.wetDilution = 0.30;
            auditParam("Mixer/Smudge -> SmudgeMix", ParamStatus::Approximated, t.toolClass,
                       "Parámetros wet/load/mix aproximados con constantes");
        } else {
            p.family = (t.useTexture || t.useDualBrush) ? BrushFamily::TexturedPencil : BrushFamily::Inking;
        }

        // Vincular punta principal desde tpbd y conservar metadatos originales inmutables
        if (!t.sampledUuid.empty()) {
            const auto it = tipByUuid.find(toLower(t.sampledUuid));
            if (it != tipByUuid.end()) {
                const auto& tip = tips[it->second];
                p.tipKind = TipKind::CustomBitmap;
                p.customTipWidth = tip.width;
                p.customTipHeight = tip.height;
                p.customTipAlpha = tip.alpha;

                auto blob = std::make_shared<BrushResourceBlob>();
                blob->id = tip.uuid;
                blob->name = tip.name;
                blob->sourceFormat = "Photoshop tpbd";
                blob->kind = BrushResourceKind::PrimaryTip;
                blob->format = (tip.bitDepth == 16) ? ResourceFormat::AlphaMask16 : ResourceFormat::AlphaMask8;
                blob->width = tip.width;
                blob->height = tip.height;
                blob->originalWidth = (tip.originalWidth > 0) ? tip.originalWidth : tip.width;
                blob->originalHeight = (tip.originalHeight > 0) ? tip.originalHeight : tip.height;
                blob->channelCount = 1;
                blob->bitDepth = tip.bitDepth;
                blob->frameCount = 1;
                blob->downsampled = tip.downsampled;
                p.originalPrimaryTipResource = std::move(blob);

                auditParam("primaryTip (" + std::to_string(tip.width) + "x" + std::to_string(tip.height) + ")",
                           tip.downsampled ? ParamStatus::Transformed : ParamStatus::Exact,
                           std::to_string(p.originalPrimaryTipResource->originalWidth) + "x" +
                               std::to_string(p.originalPrimaryTipResource->originalHeight),
                           tip.downsampled ? "Redimensionada por límite de importador tpbd" : "Resolución nativa conservada");
            } else {
                p.tipKind = (p.aspectRatio < 0.96) ? TipKind::ProceduralEllipse : TipKind::ProceduralCircle;
                auditParam("primaryTipUuid", ParamStatus::Approximated, t.sampledUuid,
                           "UUID de punta principal no encontrado en tpbd; respaldo procedural");
            }
        } else {
            p.tipKind = (p.aspectRatio < 0.96) ? TipKind::ProceduralEllipse : TipKind::ProceduralCircle;
        }

        // Dinámicas respetando checkboxes reales de Photoshop (useTipDynamics, useTransfer, useScatter)
        const bool tipDynActive = !t.hasUseTipDynamicsFlag || t.useTipDynamics;
        const bool transferActive = !t.hasUseTransferFlag || t.useTransfer;
        const bool scatterActive = !t.hasUseScatterFlag || t.useScatter;

        if (tipDynActive) {
            if (t.pressureSize) {
                p.pressureToSize.enabled = true;
                p.pressureToSize.minOut = std::clamp(t.minDiameterRatio, 0.0, 1.0);
                const bool minClamped = (t.minDiameterRatio < 0.0 || t.minDiameterRatio > 1.0);
                auditParam("pressureToSize",
                           minClamped ? ParamStatus::Transformed : ParamStatus::Exact,
                           std::to_string(t.minDiameterRatio),
                           minClamped ? "minDiameterRatio acotado a [0.0..1.0]" : "Conservado");
            }
            if (t.angleFollowDirection) {
                p.followStrokeDirection = true;
                auditParam("angleFollowDirection", ParamStatus::Exact,
                           t.angleDirectionControl == 7 ? "bVTy=7" : "bVTy=6", "Conservado");
            }
            if (t.tiltAngleDynamics || t.tiltRoundnessDynamics || t.tiltSizeDynamics) {
                if (t.tiltRoundnessDynamics) p.tiltToAspect = 0.50;
                if (t.tiltAngleDynamics) p.tiltToAngle = 0.70;
                if (t.tiltSizeDynamics) p.tiltToSize = {true, 0.0, 65.0, 1.0, 0.35, 1.0, false};
                auditParam("tiltDynamics", ParamStatus::Approximated, "bVTy=3",
                           "Inclinación mapeada por subcanal");
            }
            p.minRoundness = std::clamp(t.minRoundness, 0.08, 1.0);
            p.roundnessJitter = std::clamp(t.roundnessJitter, 0.0, 1.0);
            p.sizeJitter = std::clamp(t.sizeJitter, 0.0, 1.0);
            p.rotationJitter = std::clamp(t.angleJitter, 0.0, 1.0);
        }

        if (transferActive) {
            if (t.pressureOpacity) {
                p.pressureToOpacity.enabled = true;
                p.pressureToOpacity.minOut = std::clamp(t.minOpacityRatio, 0.0, 0.95);
                auditParam("pressureToOpacity", ParamStatus::Exact, std::to_string(t.minOpacityRatio), "Conservado");
            }
            if (t.pressureFlow) {
                p.pressureToFlow.enabled = true;
                p.pressureToFlow.minOut = std::clamp(t.minFlowRatio, 0.0, 0.95);
                auditParam("pressureToFlow", ParamStatus::Exact, std::to_string(t.minFlowRatio), "Conservado");
            }
            p.opacityJitter = std::clamp(t.opacityJitter, 0.0, 1.0);
        }

        p.tipFlipX = t.flipX;
        p.tipFlipY = t.flipY;

        if (scatterActive) {
            p.scatterRatio = std::clamp(t.scatterRatio, 0.0, 2.0);
            p.scatterCount = std::clamp(t.scatterCount, 1, 8);
            p.scatterBothAxes = t.scatterBothAxes;
            if (p.scatterRatio > 0.01) {
                auditParam("scatter", ParamStatus::Exact, std::to_string(t.scatterRatio), "Conservado");
            }
        }

        // Textura embebida desde tppa -> grano propio del material (profundidad fiel sin doble atenuación)
        if (t.useTexture) {
            p.hasPaperGrain = true;
            p.canvasAbsorption = 1.0;
            p.tipGrainScale = t.textureScale;
            p.tipGrainContrast = t.textureContrast;
            p.tipGrainBrightness = t.textureBrightness;
            p.tipGrainStrength = 1.0;
            p.textureDepth = std::clamp(t.textureDepth, 0.0, 1.0);
            p.textureMinDepth = std::clamp(t.textureMinDepth, 0.0, 1.0);
            p.textureDepthJitter = std::clamp(t.textureDepthJitter, 0.0, 1.0);
            p.texturePressureDepth = t.texturePressureDepth;
            p.textureBlendMode = t.textureBlendMode;
            p.softTexturing = true;
            p.grainMode = t.textureEachTip ? GrainMode::Rolling : GrainMode::Texturized;
            p.protectTexture = t.protectTexture;
            if (t.protectTexture) {
                auditParam("protectTexture", ParamStatus::Unsupported, "true",
                           "Almacenado en BrushPreset pero aún no aplicado en ejecución");
            }
            const bool depthClamped = (t.textureDepth < 0.0 || t.textureDepth > 1.0);
            auditParam("textureDepth",
                       depthClamped ? ParamStatus::Transformed : ParamStatus::Exact,
                       std::to_string(t.textureDepth),
                       depthClamped ? "Acotado a [0.0..1.0]" : "Conservado sin doble atenuación");
            if (!t.textureUuid.empty()) {
                const auto pit = patByUuid.find(toLower(t.textureUuid));
                if (pit != patByUuid.end()) {
                    const auto& pat = patterns[pit->second];
                    p.customGrainWidth = pat.width;
                    p.customGrainHeight = pat.height;
                    p.customGrainAlpha = pat.alpha;

                    auto gblob = std::make_shared<BrushResourceBlob>();
                    gblob->id = pat.uuid;
                    gblob->name = pat.name;
                    gblob->sourceFormat = "Photoshop tppa";
                    gblob->kind = BrushResourceKind::MaterialTexture;
                    const bool isRgb = (pat.colorMode == 3 && pat.channelCount >= 3);
                    gblob->format = isRgb
                        ? ResourceFormat::Rgb8
                        : ((pat.bitDepth == 16) ? ResourceFormat::Grayscale16 : ResourceFormat::Grayscale8);
                    gblob->width = pat.width;
                    gblob->height = pat.height;
                    gblob->originalWidth = (pat.originalWidth > 0) ? pat.originalWidth : pat.width;
                    gblob->originalHeight = (pat.originalHeight > 0) ? pat.originalHeight : pat.height;
                    gblob->channelCount = pat.channelCount;
                    gblob->bitDepth = pat.bitDepth;
                    gblob->frameCount = 1;
                    gblob->downsampled = pat.downsampled;
                    gblob->convertedToGrayscale = isRgb;
                    p.originalGrainResource = std::move(gblob);

                    if (pat.scaleRatio > 0.05 && pat.scaleRatio < 0.999) {
                        p.tipGrainScale = std::clamp(p.tipGrainScale * pat.scaleRatio, 0.25, 4.0);
                    }
                    if (t.invertTexture) {
                        for (float& v : p.customGrainAlpha) v = 1.0f - v;
                    }
                    auditParam("texturePattern (" + pat.name + ")",
                               (pat.downsampled || isRgb) ? ParamStatus::Transformed : ParamStatus::Exact,
                               std::to_string(p.originalGrainResource->originalWidth) + "x" +
                                   std::to_string(p.originalGrainResource->originalHeight),
                               (pat.downsampled || isRgb)
                                   ? "Patrón reescalado y/o promediado RGB->gris"
                                   : "Resolución nativa conservada");
                }
            }
            auditParam(std::string("textureBlendMode (") + toString(p.textureBlendMode) + ")",
                       ParamStatus::Approximated, toString(p.textureBlendMode),
                       "Fórmula adaptada para textura intrínseca");
            if (t.textureEachTip) {
                auditParam("textureEachTip -> Rolling", ParamStatus::Exact, "TxtC=true",
                           "Modo de grano rodante continuo");
            }
        } else {
            p.hasPaperGrain = false;
            p.canvasAbsorption = 0.0;
            p.tipGrainStrength = 0.0;
        }

        // Pincel Dual (segunda punta desde tpbd o procedural)
        if (t.useDualBrush) {
            p.dualBrushEnabled = true;
            p.dualBrushMode = t.dualMode;
            p.dualSizeRatio = std::clamp(t.dualDiameterPx / std::max(1.0, p.baseSizePx), 0.20, 5.0);
            p.dualHardness = t.dualHardness;
            p.dualSpacingRatio = std::clamp(t.dualSpacingRatio, 0.08, 2.0);
            p.dualAngleDeg = t.dualAngleDeg;
            p.dualAngleJitter = t.dualAngleJitter;
            p.dualAspectRatio = t.dualAspectRatio;
            p.dualFlipX = t.dualFlipX;
            p.dualRandomFlipY = t.dualFlipY;
            p.dualBothAxes = t.dualBothAxes;
            p.dualScatterRatio = t.dualUseScatter ? t.dualScatterRatio : 0.0;
            p.dualCount = t.dualCount;

            if (!t.dualSampledUuid.empty()) {
                const auto dit = tipByUuid.find(toLower(t.dualSampledUuid));
                if (dit != tipByUuid.end()) {
                    const auto& dtip = tips[dit->second];
                    p.dualTipKind = TipKind::CustomBitmap;
                    p.dualTipWidth = dtip.width;
                    p.dualTipHeight = dtip.height;
                    p.dualTipAlpha = dtip.alpha;

                    auto dblob = std::make_shared<BrushResourceBlob>();
                    dblob->id = dtip.uuid;
                    dblob->name = dtip.name;
                    dblob->sourceFormat = "Photoshop tpbd";
                    dblob->kind = BrushResourceKind::SecondaryTip;
                    dblob->format = (dtip.bitDepth == 16) ? ResourceFormat::AlphaMask16 : ResourceFormat::AlphaMask8;
                    dblob->width = dtip.width;
                    dblob->height = dtip.height;
                    dblob->originalWidth = (dtip.originalWidth > 0) ? dtip.originalWidth : dtip.width;
                    dblob->originalHeight = (dtip.originalHeight > 0) ? dtip.originalHeight : dtip.height;
                    dblob->channelCount = 1;
                    dblob->bitDepth = dtip.bitDepth;
                    dblob->frameCount = 1;
                    dblob->downsampled = dtip.downsampled;
                    p.originalDualTipResource = std::move(dblob);

                    auditParam("dualBrushTip (" + std::to_string(dtip.width) + "x" + std::to_string(dtip.height) + ")",
                               dtip.downsampled ? ParamStatus::Transformed : ParamStatus::Approximated,
                               std::to_string(p.originalDualTipResource->originalWidth) + "x" +
                                   std::to_string(p.originalDualTipResource->originalHeight),
                               "Punta dual conservada; mezcla dual aproximada");
                } else {
                    p.dualTipKind = TipKind::ProceduralCircle;
                    auditParam("dualBrushTipUuid", ParamStatus::Approximated, t.dualSampledUuid,
                               "UUID de punta dual no encontrado en tpbd");
                }
            } else {
                p.dualTipKind = TipKind::ProceduralCircle;
                auditParam("dualBrush (Procedural)", ParamStatus::Approximated, toString(p.dualBrushMode),
                           "Acumulación/mezcla dual aproximada");
            }
        }

        // Registrar claves omitidas como Unsupported o Unidentified (sin falsos positivos)
        for (const auto& rawRec : t.skippedParams) {
            const std::string fq = rawRec.scope.empty() ? rawRec.key : (rawRec.scope + "." + rawRec.key);
            const ParamStatus st = isKnownUnsupportedTplKey(rawRec.key)
                ? ParamStatus::Unsupported
                : ParamStatus::Unidentified;
            auditParam(fq, st, rawRec.rawType,
                       (st == ParamStatus::Unsupported)
                           ? "Propiedad reconocida en .tpl pero aún no ejecutada"
                           : "Clave no identificada en el lector .tpl actual");
        }

        captureBrushDefaults(p);
        batch.presets.push_back(std::move(p));
        batch.reports.push_back(std::move(rep));
    }

    batch.success = !batch.presets.empty();
    if (!batch.success) {
        batch.errorMessage = "No se encontraron pinceles de pintura legibles en el archivo .tpl";
    }
    return batch;
}

// =========================================================================
// 2. KRITA (.KPP y .BUNDLE)
// =========================================================================
PresetCompatibilityReport BrushImporter::importKppFile(const std::string& filePath, BrushPreset& outPreset) {
    std::vector<std::uint8_t> bytes;
    if (!readFileBytes(filePath, bytes)) {
        PresetCompatibilityReport rep{};
        rep.success = false;
        rep.sourceFormat = "Krita Preset (.kpp)";
        rep.errorMessage = "No se pudo abrir el archivo .kpp";
        return rep;
    }
    return importKppBytes(bytes, std::filesystem::path(filePath).stem().string(), outPreset);
}

PresetCompatibilityReport BrushImporter::importKppBytes(const std::vector<std::uint8_t>& pngBytes,
                                                      const std::string& fallbackName,
                                                      BrushPreset& outPreset) {
    PresetCompatibilityReport rep{};
    rep.sourceFormat = "Krita Preset (.kpp)";
    rep.backendType = "NativeRasterV3";

    static constexpr std::uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (pngBytes.size() < 33 || std::memcmp(pngBytes.data(), kPngSig, 8) != 0) {
        rep.success = false;
        rep.errorMessage = "El archivo .kpp no es un PNG válido con metadatos de pincel";
        return rep;
    }

    std::string xmlStr;
    std::size_t pos = 8;
    while (pos + 12 <= pngBytes.size()) {
        const std::uint32_t len = readBe32(&pngBytes[pos]);
        const std::uint32_t type = readBe32(&pngBytes[pos + 4]);
        pos += 8;
        if (pos + len + 4 > pngBytes.size()) break;
        const std::uint8_t* chunk = &pngBytes[pos];

        auto matchKey = [&](const char* key) -> std::size_t {
            const std::size_t klen = std::strlen(key);
            if (len <= klen + 1) return std::string::npos;
            if (std::memcmp(chunk, key, klen) == 0 && chunk[klen] == '\0') return klen + 1;
            return std::string::npos;
        };

        if (type == 0x74455874u) { // tEXt
            std::size_t off = matchKey("preset");
            if (off == std::string::npos) off = matchKey("Preset");
            if (off != std::string::npos) {
                xmlStr.assign(reinterpret_cast<const char*>(chunk + off), len - off);
                break;
            }
        } else if (type == 0x7A545874u) { // zTXt
            std::size_t off = matchKey("preset");
            if (off == std::string::npos) off = matchKey("Preset");
            if (off != std::string::npos && off + 1 < len) {
                std::vector<std::uint8_t> dec;
                if (zlibDecompress(chunk + off + 1, len - (off + 1), dec)) {
                    xmlStr.assign(reinterpret_cast<const char*>(dec.data()), dec.size());
                    break;
                }
            }
        } else if (type == 0x69545874u) { // iTXt
            std::size_t off = matchKey("preset");
            if (off == std::string::npos) off = matchKey("Preset");
            if (off != std::string::npos && off + 2 < len) {
                const bool compressed = (chunk[off] == 1);
                std::size_t p = off + 2;
                while (p < len && chunk[p] != '\0') ++p;
                if (p < len) ++p;
                while (p < len && chunk[p] != '\0') ++p;
                if (p < len) ++p;
                if (p < len) {
                    if (compressed) {
                        std::vector<std::uint8_t> dec;
                        if (zlibDecompress(chunk + p, len - p, dec)) {
                            xmlStr.assign(reinterpret_cast<const char*>(dec.data()), dec.size());
                            break;
                        }
                    } else {
                        xmlStr.assign(reinterpret_cast<const char*>(chunk + p), len - p);
                        break;
                    }
                }
            }
        } else if (type == 0x49454E44u) {
            break;
        }
        pos += len + 4;
    }

    if (xmlStr.empty()) {
        rep.success = false;
        rep.errorMessage = "No se encontró el bloque XML 'preset' dentro del .kpp";
        return rep;
    }

    outPreset = BrushPreset{};
    outPreset.pressureToSize.enabled = false;
    outPreset.pressureToOpacity.enabled = false;
    outPreset.pressureToFlow.enabled = false;
    outPreset.id = "imported_kpp_" + (fallbackName.empty() ? "brush" : fallbackName);
    outPreset.name = fallbackName.empty() ? "Krita Preset" : fallbackName;
    outPreset.category = "Usuario";
    outPreset.backendType = "NativeRasterV3";
    outPreset.family = BrushFamily::Inking;
    outPreset.tipKind = TipKind::ProceduralCircle;

    const auto presetTagEnd = xmlStr.find('>');
    std::string painterEngine;
    if (presetTagEnd != std::string::npos) {
        const std::string headerTag = xmlStr.substr(0, presetTagEnd);
        const std::string pName = extractAttr(headerTag, "name");
        if (!pName.empty()) outPreset.name = pName;
        painterEngine = toLower(extractAttr(headerTag, "painter"));
    }

    if (painterEngine.find("smudge") != std::string::npos) {
        outPreset.family = BrushFamily::SmudgeMix;
        outPreset.tipKind = TipKind::BitmapBristle;
        outPreset.smudgeLength = 0.72;
        outPreset.colorRate = 0.35;
        outPreset.wetDilution = 0.28;
        rep.conservedParams.push_back("painter:colorsmudge");
    } else if (painterEngine.find("hairy") != std::string::npos || painterEngine.find("bristle") != std::string::npos) {
        outPreset.family = BrushFamily::SmudgeMix;
        outPreset.tipKind = TipKind::BitmapBristle;
        outPreset.colorRate = 0.78;
        outPreset.smudgeLength = 0.42;
        rep.conservedParams.push_back("painter:bristle");
    } else if (painterEngine.find("sketch") != std::string::npos || painterEngine.find("chalk") != std::string::npos) {
        outPreset.family = BrushFamily::Charcoal;
        outPreset.tipKind = TipKind::BitmapChalk;
        outPreset.hasPaperGrain = true;
        outPreset.tipGrainStrength = 0.55;
        rep.conservedParams.push_back("painter:sketch/chalk");
    } else {
        rep.conservedParams.push_back("painter:pixelbrush");
    }

    // Leer todos los <param name="...">valor</param>
    std::map<std::string, std::string> params;
    std::size_t scan = 0;
    while ((scan = xmlStr.find("<param", scan)) != std::string::npos) {
        const std::size_t tagClose = xmlStr.find('>', scan);
        if (tagClose == std::string::npos) break;
        const std::string attrs = xmlStr.substr(scan, tagClose - scan);
        const std::string pName = extractAttr(attrs, "name");
        if (tagClose > 0 && xmlStr[tagClose - 1] == '/') {
            scan = tagClose + 1;
            continue;
        }
        const std::size_t endTag = xmlStr.find("</param>", tagClose + 1);
        if (endTag == std::string::npos) break;
        const std::string val = trim(xmlStr.substr(tagClose + 1, endTag - (tagClose + 1)));
        if (!pName.empty()) {
            params[pName] = val;
        }
        scan = endTag + 8;
    }

    auto readNum = [&](const std::string& key, double& outV) -> bool {
        auto it = params.find(key);
        if (it == params.end()) return false;
        // A veces viene como XML anidado o valor simple; intentar parsear si empieza por número
        try {
            std::size_t idx = 0;
            double v = std::stod(it->second, &idx);
            if (idx > 0) {
                outV = v;
                return true;
            }
        } catch (...) {}
        return false;
    };

    double nv = 0.0;
    // Diámetro / tamaño (en Krita suele aparecer en BrushDefinition XML o param size/brush_definition)
    if (readNum("size", nv) || readNum("diameter", nv)) {
        outPreset.baseSizePx = std::clamp(nv, 1.0, 1000.0);
        rep.conservedParams.push_back("size");
    }
    if (auto itDef = params.find("brush_definition"); itDef != params.end()) {
        const std::string& defXml = itDef->second;
        const std::string dStr = extractAttr(defXml, "diameter");
        const std::string sStr = extractAttr(defXml, "spacing");
        const std::string rStr = extractAttr(defXml, "ratio");
        const std::string aStr = extractAttr(defXml, "angle");
        const std::string fStr = extractAttr(defXml, "fade");
        try {
            if (!dStr.empty()) { outPreset.baseSizePx = std::clamp(std::stod(dStr), 1.0, 1000.0); rep.conservedParams.push_back("brush_definition.diameter"); }
            if (!sStr.empty()) { outPreset.spacingRatio = std::clamp(std::stod(sStr), 0.01, 1.5); rep.conservedParams.push_back("brush_definition.spacing"); }
            if (!rStr.empty()) { outPreset.aspectRatio = std::clamp(std::stod(rStr), 0.12, 1.0); }
            if (!aStr.empty()) { outPreset.angleDeg = std::stod(aStr) * 180.0 / 3.14159265; }
            if (!fStr.empty()) { outPreset.hardness = std::clamp(std::stod(fStr), 0.0, 1.0); }
        } catch (...) {}
    }

    if (readNum("OpacityValue", nv) || readNum("opacity", nv)) {
        const double norm = (nv > 1.0) ? (nv / 100.0) : nv;
        outPreset.opacity = std::clamp(norm, 0.01, 1.0);
        rep.conservedParams.push_back("opacity");
    }
    if (readNum("FlowValue", nv) || readNum("flow", nv)) {
        const double norm = (nv > 1.0) ? (nv / 100.0) : nv;
        outPreset.flow = std::clamp(norm, 0.01, 1.0);
        rep.conservedParams.push_back("flow");
    }
    if (readNum("spacing", nv)) {
        outPreset.spacingRatio = std::clamp(nv, 0.01, 1.5);
        rep.conservedParams.push_back("spacing");
    }
    if (readNum("SmudgeRate", nv) || readNum("smudgeRate", nv)) {
        outPreset.smudgeLength = std::clamp(nv, 0.0, 0.96);
        rep.conservedParams.push_back("smudgeLength");
    }
    if (readNum("ColorRate", nv) || readNum("colorRate", nv)) {
        outPreset.colorRate = std::clamp(nv, 0.0, 1.0);
        rep.conservedParams.push_back("colorRate");
    }
    bool invertKppPattern = false;
    if (params.count("Texture/Pattern/Enabled") && params["Texture/Pattern/Enabled"] == "true") {
        outPreset.hasPaperGrain = true;
        outPreset.canvasAbsorption = 1.0;
        outPreset.tipGrainStrength = 1.0;
        if (readNum("Texture/Pattern/Scale", nv)) outPreset.tipGrainScale = std::clamp(nv, 0.25, 4.0);
        if (readNum("Texture/Pattern/Strength", nv)) outPreset.textureDepth = std::clamp(nv, 0.0, 1.0);
        if (readNum("Texture/Pattern/Contrast", nv)) outPreset.tipGrainContrast = std::clamp(nv, 0.25, 2.5);
        if (readNum("Texture/Pattern/Brightness", nv)) outPreset.tipGrainBrightness = std::clamp(nv, -0.5, 0.5);
        if (auto itSoft = params.find("Texture/Pattern/SoftTexturing"); itSoft != params.end()) {
            outPreset.softTexturing = (toLower(itSoft->second) == "true" || itSoft->second == "1");
        }
        if (auto itInv = params.find("Texture/Pattern/Invert"); itInv != params.end()) {
            invertKppPattern = (toLower(itInv->second) == "true" || itInv->second == "1");
        }
        if (auto itMode = params.find("Texture/Pattern/TexturingMode"); itMode != params.end()) {
            const std::string tm = toLower(itMode->second);
            if (tm == "0" || tm == "multiply") outPreset.textureBlendMode = TextureBlendMode::Multiply;
            else if (tm == "1" || tm == "subtract") outPreset.textureBlendMode = TextureBlendMode::Subtract;
            else if (tm == "2" || tm == "lightnessmap" || tm == "linearheight") outPreset.textureBlendMode = TextureBlendMode::LinearHeight;
            else if (tm == "3" || tm == "gradient" || tm == "height") outPreset.textureBlendMode = TextureBlendMode::Height;
            else if (tm == "4" || tm == "colorburn") outPreset.textureBlendMode = TextureBlendMode::ColorBurn;
            else if (tm == "5" || tm == "overlay") outPreset.textureBlendMode = TextureBlendMode::Overlay;
            else if (tm == "6" || tm == "colordodge") outPreset.textureBlendMode = TextureBlendMode::ColorDodge;
        }
        if ((params.count("Texture/Pattern/isRandomOffsetX") && toLower(params["Texture/Pattern/isRandomOffsetX"]) == "true") ||
            (params.count("Texture/Pattern/isRandomOffsetY") && toLower(params["Texture/Pattern/isRandomOffsetY"]) == "true")) {
            outPreset.grainMode = GrainMode::Rolling;
        }
        rep.conservedParams.push_back("texturePatternSettings");
    }

    // Orientación siguiendo dirección del trazo en Krita (DrawingAngle / Rotation)
    if (auto itRot = params.find("RotationValue"); itRot != params.end()) {
        if (toLower(itRot->second).find("drawingangle") != std::string::npos) {
            outPreset.followStrokeDirection = true;
            rep.conservedParams.push_back("followStrokeDirection");
        }
    }
    if ((params.count("Rotation/Enabled") && toLower(params["Rotation/Enabled"]) == "true") ||
        params.count("curveRotation")) {
        auto itSensors = params.find("Rotation/sensors");
        auto itCurveRot = params.find("curveRotation");
        if ((itSensors != params.end() && toLower(itSensors->second).find("drawingangle") != std::string::npos) ||
            (itCurveRot != params.end() && toLower(itCurveRot->second).find("drawingangle") != std::string::npos) ||
            (params.count("DrawingAngle") && toLower(params["DrawingAngle"]) == "true")) {
            outPreset.followStrokeDirection = true;
            rep.conservedParams.push_back("followStrokeDirection");
        }
    }

    // Curvas de presión / sensores
    if (auto itSc = params.find("PressureSize"); itSc != params.end() && itSc->second == "true") {
        outPreset.pressureToSize.enabled = true;
        if (auto itCurve = params.find("curveSize"); itCurve != params.end()) {
            parseCurveStringInto(itCurve->second, outPreset.pressureToSize);
        }
        rep.conservedParams.push_back("pressureToSizeCurve");
    }
    if (auto itOp = params.find("PressureOpacity"); itOp != params.end() && itOp->second == "true") {
        outPreset.pressureToOpacity.enabled = true;
        if (auto itCurve = params.find("curveOpacity"); itCurve != params.end()) {
            parseCurveStringInto(itCurve->second, outPreset.pressureToOpacity);
        }
        rep.conservedParams.push_back("pressureToOpacityCurve");
    }
    if (auto itFl = params.find("PressureFlow"); itFl != params.end() && itFl->second == "true") {
        outPreset.pressureToFlow.enabled = true;
        if (auto itCurve = params.find("curveFlow"); itCurve != params.end()) {
            parseCurveStringInto(itCurve->second, outPreset.pressureToFlow);
        }
        rep.conservedParams.push_back("pressureToFlowCurve");
    }

    // Recursos Base64 embebidos (<resource type="tip|pattern">...</resource>)
    std::size_t rScan = 0;
    while ((rScan = xmlStr.find("<resource", rScan)) != std::string::npos) {
        const std::size_t tagClose = xmlStr.find('>', rScan);
        if (tagClose == std::string::npos) break;
        const std::string attrs = xmlStr.substr(rScan, tagClose - rScan);
        const std::string rType = toLower(extractAttr(attrs, "type"));
        const std::size_t endTag = xmlStr.find("</resource>", tagClose + 1);
        if (endTag == std::string::npos) break;
        const std::string b64 = xmlStr.substr(tagClose + 1, endTag - (tagClose + 1));
        const std::vector<std::uint8_t> rawRes = base64Decode(b64);
        if (!rawRes.empty()) {
            std::vector<float> alpha;
            int rw = 0, rh = 0;
            if (decodePngToAlpha(rawRes.data(), rawRes.size(), alpha, rw, rh)) {
                if (rType == "pattern" || rType == "texture") {
                    outPreset.customGrainWidth = rw;
                    outPreset.customGrainHeight = rh;
                    outPreset.customGrainAlpha = std::move(alpha);
                    if (invertKppPattern) {
                        for (float& gv : outPreset.customGrainAlpha) gv = 1.0f - gv;
                    }
                    outPreset.tipGrainStrength = 1.0;
                    rep.conservedParams.push_back("embeddedPatternTexture (" + std::to_string(rw) + "x" + std::to_string(rh) + ")");
                } else if (outPreset.customTipAlpha.empty()) {
                    outPreset.tipKind = TipKind::CustomBitmap;
                    outPreset.customTipWidth = rw;
                    outPreset.customTipHeight = rh;
                    outPreset.customTipAlpha = std::move(alpha);
                    rep.conservedParams.push_back("embeddedTipBitmap (" + std::to_string(rw) + "x" + std::to_string(rh) + ")");
                }
            }
        }
        rScan = endTag + 11;
    }

    outPreset.provenance.sourceFormat = "Krita Preset (.kpp)";
    outPreset.provenance.sourceName = outPreset.name;
    captureBrushDefaults(outPreset);
    rep.success = true;
    rep.presetId = outPreset.id;
    rep.presetName = outPreset.name;
    return rep;
}

BrushImportBatch BrushImporter::importKritaBundleFile(const std::string& filePath) {
    BrushImportBatch batch{};
    batch.sourceFormat = "Krita Bundle (.bundle)";

    mz_zip_archive zip{};
    if (!mz_zip_reader_init_file(&zip, filePath.c_str(), 0)) {
        batch.errorMessage = "No se pudo abrir el paquete .bundle (ZIP inválido)";
        return batch;
    }

    std::string bundleGroup = sanitizeImportGroupName(std::filesystem::path(filePath).stem().string());
    const mz_uint count = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat st{};
        if (!mz_zip_reader_file_stat(&zip, i, &st)) continue;
        const std::string fname = toLower(st.m_filename);
        if (fname == "meta.xml" || fname.ends_with("/meta.xml")) {
            std::size_t sz = 0;
            void* mem = mz_zip_reader_extract_to_heap(&zip, i, &sz, 0);
            if (mem && sz > 0) {
                const std::string xml(static_cast<const char*>(mem), sz);
                const std::string metaTitle = extractAttr(xml, "name");
                const auto tStart = xml.find("<dc:title>");
                const auto tEnd = (tStart != std::string::npos) ? xml.find("</dc:title>", tStart + 10) : std::string::npos;
                if (tStart != std::string::npos && tEnd != std::string::npos) {
                    const std::string g = sanitizeImportGroupName(xml.substr(tStart + 10, tEnd - (tStart + 10)));
                    if (!g.empty()) bundleGroup = g;
                } else if (!metaTitle.empty()) {
                    const std::string g = sanitizeImportGroupName(metaTitle);
                    if (!g.empty()) bundleGroup = g;
                }
            }
            if (mem) mz_free(mem);
            continue;
        }
        if (fname.size() < 4 || fname.substr(fname.size() - 4) != ".kpp") continue;

        std::size_t sz = 0;
        void* mem = mz_zip_reader_extract_to_heap(&zip, i, &sz, 0);
        if (!mem || sz == 0) {
            if (mem) mz_free(mem);
            continue;
        }
        std::vector<std::uint8_t> kppBytes(static_cast<const std::uint8_t*>(mem),
                                           static_cast<const std::uint8_t*>(mem) + sz);
        mz_free(mem);

        BrushPreset p{};
        const PresetCompatibilityReport rep = importKppBytes(
            kppBytes, std::filesystem::path(st.m_filename).stem().string(), p);
        if (rep.success) {
            batch.presets.push_back(std::move(p));
            batch.reports.push_back(rep);
        }
    }
    mz_zip_reader_end(&zip);

    batch.success = !batch.presets.empty();
    if (!batch.success) {
        batch.errorMessage = "El archivo .bundle no contiene pinceles .kpp válidos";
    } else {
        batch.groupName = bundleGroup.empty() ? "Paquete Krita" : bundleGroup;
        for (auto& p : batch.presets) {
            p.category = batch.groupName;
        }
    }
    return batch;
}

// =========================================================================
// 3. CLIP STUDIO PAINT (.SUT SQLITE)
// =========================================================================
PresetCompatibilityReport BrushImporter::importSutFile(const std::string& filePath, BrushPreset& outPreset) {
    PresetCompatibilityReport rep{};
    rep.sourceFormat = "Clip Studio SubTool (.sut)";
    rep.backendType = "NativeRasterV3";

    sqlite3* db = nullptr;
    if (sqlite3_open_v2(filePath.c_str(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK || !db) {
        if (db) sqlite3_close_v2(db);
        rep.success = false;
        rep.errorMessage = "No se pudo abrir el archivo .sut como base SQLite";
        return rep;
    }

    outPreset = BrushPreset{};
    outPreset.pressureToSize.enabled = false;
    outPreset.pressureToOpacity.enabled = false;
    outPreset.pressureToFlow.enabled = false;
    const std::string stem = std::filesystem::path(filePath).stem().string();
    outPreset.id = "imported_sut_" + (stem.empty() ? "brush" : stem);
    outPreset.name = stem.empty() ? "CSP SubTool" : stem;
    outPreset.category = "Usuario";
    outPreset.family = BrushFamily::TexturedPencil;
    outPreset.tipKind = TipKind::ProceduralCircle;

    sqlite3_int64 variantId = -1;
    {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db, "SELECT NodeName, NodeVariantId FROM Node LIMIT 1;", -1, &stmt, nullptr) == SQLITE_OK) {
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                const char* nm = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                if (nm && nm[0] != '\0') outPreset.name = nm;
                variantId = sqlite3_column_int64(stmt, 1);
                rep.conservedParams.push_back("Node.NodeName");
            }
            sqlite3_finalize(stmt);
        }
    }

    {
        const char* varSql = (variantId >= 0)
            ? "SELECT * FROM Variant WHERE VariantId = ? LIMIT 1;"
            : "SELECT * FROM Variant LIMIT 1;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db, varSql, -1, &stmt, nullptr) == SQLITE_OK) {
            if (variantId >= 0) sqlite3_bind_int64(stmt, 1, variantId);
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                const int cols = sqlite3_column_count(stmt);
                for (int c = 0; c < cols; ++c) {
                    const char* rawCol = sqlite3_column_name(stmt, c);
                    if (!rawCol) continue;
                    const std::string col = toLower(rawCol);
                    const int cType = sqlite3_column_type(stmt, c);
                    if (cType != SQLITE_FLOAT && cType != SQLITE_INTEGER) continue;
                    const double val = sqlite3_column_double(stmt, c);

                    if (col == "brushsize" || col == "size") {
                        outPreset.baseSizePx = std::clamp(val, 1.0, 1000.0);
                        rep.conservedParams.push_back("Variant.BrushSize");
                    } else if (col == "brushinterval" || col == "brushspacing") {
                        const double sp = (val > 2.0) ? (val / 100.0) : val;
                        outPreset.spacingRatio = std::clamp(sp, 0.01, 1.5);
                        rep.conservedParams.push_back("Variant.BrushInterval");
                    } else if (col == "brushopacity" || col == "opacity") {
                        const double op = (val > 1.0) ? (val / 100.0) : val;
                        outPreset.opacity = std::clamp(op, 0.01, 1.0);
                        rep.conservedParams.push_back("Variant.BrushOpacity");
                    } else if (col == "brushflow" || col == "flow") {
                        const double fl = (val > 1.0) ? (val / 100.0) : val;
                        outPreset.flow = std::clamp(fl, 0.01, 1.0);
                        rep.conservedParams.push_back("Variant.BrushFlow");
                    } else if (col == "brushhardness" || col == "hardness") {
                        const double hd = (val > 1.0) ? (val / 100.0) : val;
                        outPreset.hardness = std::clamp(hd, 0.0, 1.0);
                        rep.conservedParams.push_back("Variant.BrushHardness");
                    } else if (col == "brushdirection" || col == "brushangle") {
                        outPreset.angleDeg = std::clamp(val, -180.0, 180.0);
                    } else if (col == "brushdirectiontype" && (val == 1.0 || val == 2.0)) {
                        outPreset.followStrokeDirection = true;
                        rep.conservedParams.push_back("Variant.BrushDirectionType");
                    } else if (col == "brushflatness" || col == "brushthickness") {
                        const double ar = (val > 1.0) ? (val / 100.0) : val;
                        outPreset.aspectRatio = std::clamp(ar, 0.12, 1.0);
                    } else if (col == "brushmixcolor" && val > 0.0) {
                        outPreset.family = BrushFamily::SmudgeMix;
                        outPreset.smudgeLength = 0.70;
                        outPreset.colorRate = 0.35;
                        rep.approximatedParams.push_back("BrushMixColor -> SmudgeMix");
                    } else if (col == "brushusepattern" && val > 0.5) {
                        outPreset.hasPaperGrain = true;
                        outPreset.canvasAbsorption = 1.0;
                        outPreset.tipGrainStrength = 1.0;
                        rep.conservedParams.push_back("BrushUsePattern");
                    } else if (col == "brushpatternscale" || col == "texturescale") {
                        const double sc = (val > 4.0) ? (val / 100.0) : val;
                        outPreset.tipGrainScale = std::clamp(sc, 0.25, 4.0);
                    } else if (col == "brushpatternstrength" || col == "brushpatterndensity" || col == "texturedepth") {
                        const double dp = (val > 1.0) ? (val / 100.0) : val;
                        outPreset.textureDepth = std::clamp(dp, 0.0, 1.0);
                    }
                }
            }
            sqlite3_finalize(stmt);
        }
    }

    // Buscar bitmaps PNG dentro de MaterialFile.FileData (PNG directo o empaquetado en tar sin cifrar)
    {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db, "SELECT FileData FROM MaterialFile;", -1, &stmt, nullptr) == SQLITE_OK) {
            bool sawEncryptedC2F = false;
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const void* blob = sqlite3_column_blob(stmt, 0);
                const int blobLen = sqlite3_column_bytes(stmt, 0);
                if (!blob || blobLen < 16) continue;
                const auto* b = static_cast<const std::uint8_t*>(blob);
                const std::size_t n = static_cast<std::size_t>(blobLen);

                // Detectar encabezado propietario cifrado C2F
                if (n >= 4 && (std::memcmp(b, "C2F", 3) == 0 || std::memcmp(b, "CFSF", 4) == 0)) {
                    sawEncryptedC2F = true;
                }

                // Buscar firma PNG 89 50 4E 47 0D 0A 1A 0A dentro del blob / tar
                static constexpr std::uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
                for (std::size_t i = 0; i + 33 <= n; ++i) {
                    if (std::memcmp(b + i, kPngSig, 8) == 0) {
                        std::vector<float> alpha;
                        int pw = 0, ph = 0;
                        if (decodePngToAlpha(b + i, n - i, alpha, pw, ph)) {
                            if (outPreset.customTipAlpha.empty()) {
                                outPreset.tipKind = TipKind::CustomBitmap;
                                outPreset.customTipWidth = pw;
                                outPreset.customTipHeight = ph;
                                outPreset.customTipAlpha = std::move(alpha);
                                rep.conservedParams.push_back("MaterialFile.TipPNG (" + std::to_string(pw) + "x" + std::to_string(ph) + ")");
                            } else if (outPreset.customGrainAlpha.empty()) {
                                outPreset.customGrainWidth = pw;
                                outPreset.customGrainHeight = ph;
                                outPreset.customGrainAlpha = std::move(alpha);
                                outPreset.tipGrainStrength = 1.0;
                                rep.conservedParams.push_back("MaterialFile.GrainPNG (" + std::to_string(pw) + "x" + std::to_string(ph) + ")");
                            }
                            break;
                        }
                    }
                }
            }
            if (sawEncryptedC2F && outPreset.customTipAlpha.empty()) {
                outPreset.unsupportedParams.push_back("MaterialFile .c2f cifrado propietario (punta adaptada)");
                rep.unsupportedParams.push_back("MaterialFile .c2f cifrado propietario (punta adaptada)");
            }
            sqlite3_finalize(stmt);
        }
    }

    sqlite3_close_v2(db);
    outPreset.provenance.sourceFormat = "Clip Studio SubTool (.sut)";
    outPreset.provenance.sourceName = outPreset.name;
    captureBrushDefaults(outPreset);
    rep.success = true;
    rep.presetId = outPreset.id;
    rep.presetName = outPreset.name;
    outPreset.approximatedParams = rep.approximatedParams;
    return rep;
}

// =========================================================================
// 4. MYPAINT (.MYB) ACTUALIZADO CON CURVAS MULTIPUNTO
// =========================================================================
PresetCompatibilityReport BrushImporter::importMyPaintJsonString(const std::string& jsonText,
                                                                 const std::string& fallbackName,
                                                                 BrushPreset& outPreset) {
    PresetCompatibilityReport rep{};
    rep.sourceFormat = "MyPaint (.myb)";
    rep.backendType = "NativeRasterV3";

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
    outPreset.pressureToSize.enabled = false;
    outPreset.pressureToOpacity.enabled = false;
    outPreset.pressureToFlow.enabled = false;
    outPreset.id = "imported_myb_" + (fallbackName.empty() ? "brush" : fallbackName);
    outPreset.name = fallbackName.empty() ? "MyPaint Importado" : fallbackName;
    outPreset.category = "Usuario";
    if (auto itN = rootObj->find("parent_brush_name"); itN != rootObj->end() && itN->second.isString()) {
        const std::string pn = itN->second.asString();
        if (!pn.empty()) outPreset.name = pn;
    }
    outPreset.backendType = "NativeRasterV3";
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

    auto applyMybCurve = [&](const JsonObject* inputsObj, const std::string& axis, ResponseCurve& curve) -> bool {
        if (!inputsObj) return false;
        auto it = inputsObj->find(axis);
        if (it == inputsObj->end() || !it->second.isArray()) return false;
        const auto* ptsArr = it->second.asArray();
        if (!ptsArr || ptsArr->size() < 2) return false;
        std::vector<std::pair<double, double>> pts;
        for (const auto& pt : *ptsArr) {
            const auto* pair = pt.asArray();
            if (pair && pair->size() >= 2 && (*pair)[0].isNumber() && (*pair)[1].isNumber()) {
                pts.emplace_back((*pair)[0].asNumber(), (*pair)[1].asNumber());
            }
        }
        if (pts.size() < 2) return false;
        double minY = pts.front().second, maxY = pts.front().second;
        for (const auto& kv : pts) {
            minY = std::min(minY, kv.second);
            maxY = std::max(maxY, kv.second);
        }
        curve.enabled = true;
        if (maxY - minY > 1e-4) {
            const int n = static_cast<int>(std::min<std::size_t>(pts.size(), 8));
            curve.pointCount = n;
            for (int i = 0; i < n; ++i) {
                curve.ptsX[static_cast<std::size_t>(i)] = clamp01f(static_cast<float>(pts[static_cast<std::size_t>(i)].first));
                curve.ptsY[static_cast<std::size_t>(i)] = clamp01f(static_cast<float>((pts[static_cast<std::size_t>(i)].second - minY) / (maxY - minY)));
            }
        }
        return true;
    };

    double v = 0.0;
    bool ok = false;
    const JsonObject* inputs = nullptr;

    if (readSetting("radius_logarithmic", v, ok, &inputs); ok) {
        outPreset.baseSizePx = std::clamp(std::exp(v) * 2.0, 1.0, 1000.0);
        rep.conservedParams.push_back("radius_logarithmic -> baseSizePx");
        if (applyMybCurve(inputs, "pressure", outPreset.pressureToSize)) {
            outPreset.pressureToSize.minOut = 0.18;
            outPreset.pressureToSize.maxOut = 1.15;
            rep.conservedParams.push_back("radius_logarithmic.inputs.pressure -> curva");
        }
    }

    inputs = nullptr;
    if (readSetting("opaque", v, ok, &inputs); ok) {
        outPreset.opacity = std::clamp(v, 0.01, 1.0);
        rep.conservedParams.push_back("opaque -> opacity");
        if (applyMybCurve(inputs, "pressure", outPreset.pressureToFlow)) {
            outPreset.pressureToFlow.minOut = 0.15;
            rep.conservedParams.push_back("opaque.inputs.pressure -> flowCurve");
        }
    }
    if (readSetting("opaque_multiply", v, ok); ok) {
        outPreset.flow = std::clamp(v > 0.0 ? v : 0.7, 0.01, 1.0);
        rep.conservedParams.push_back("opaque_multiply -> flow");
    }

    if (readSetting("hardness", v, ok); ok) {
        outPreset.hardness = std::clamp(v, 0.0, 1.0);
        rep.conservedParams.push_back("hardness");
    }
    if (readSetting("dabs_per_basic_radius", v, ok); ok && v > 0.01) {
        outPreset.spacingRatio = std::clamp(1.0 / v, 0.01, 1.5);
        rep.conservedParams.push_back("dabs_per_basic_radius -> spacingRatio");
    } else if (readSetting("dabs_per_actual_radius", v, ok); ok && v > 0.01) {
        outPreset.spacingRatio = std::clamp(1.0 / v, 0.01, 1.5);
        rep.conservedParams.push_back("dabs_per_actual_radius -> spacingRatio");
    }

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

    if (readSetting("offset_by_random", v, ok); ok && v > 0.0) {
        outPreset.scatterRatio = std::clamp(v * 0.25, 0.0, 1.5);
        rep.approximatedParams.push_back("offset_by_random -> scatterRatio");
    }

    double smudgeVal = 0.0;
    if (readSetting("smudge", smudgeVal, ok); ok && smudgeVal > 0.05) {
        outPreset.family = BrushFamily::SmudgeMix;
        outPreset.tipKind = TipKind::BitmapBristle;
        outPreset.colorRate = std::clamp(1.0 - smudgeVal, 0.05, 1.0);
        outPreset.wetDilution = 0.25;
        rep.conservedParams.push_back("smudge -> colorRate");
        if (readSetting("smudge_length", v, ok); ok) {
            outPreset.smudgeLength = std::clamp(v, 0.0, 0.98);
            rep.conservedParams.push_back("smudge_length");
        } else {
            outPreset.smudgeLength = 0.72;
        }
    }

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

    outPreset.provenance.sourceFormat = "MyPaint (.myb)";
    outPreset.provenance.sourceName = outPreset.name;
    outPreset.approximatedParams = rep.approximatedParams;
    captureBrushDefaults(outPreset);
    rep.presetId = outPreset.id;
    rep.presetName = outPreset.name;
    rep.success = true;
    return rep;
}

// =========================================================================
// 5. GIMP (.GBR)
// =========================================================================
PresetCompatibilityReport BrushImporter::importGimpGbrFile(const std::string& filePath, BrushPreset& outPreset) {
    PresetCompatibilityReport rep{};
    rep.sourceFormat = "GIMP Brush (.gbr)";
    rep.backendType = "NativeRasterV3";

    std::vector<std::uint8_t> bytes;
    if (!readFileBytes(filePath, bytes) || bytes.size() < 28) {
        rep.success = false;
        rep.errorMessage = "Archivo .gbr inválido o demasiado pequeño";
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
        if (magic == 0x47494D50u) {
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
    outPreset.pressureToSize.enabled = false;
    outPreset.pressureToOpacity.enabled = false;
    outPreset.pressureToFlow.enabled = false;
    outPreset.id = "imported_gbr_" + brushName;
    outPreset.name = brushName;
    outPreset.category = "Usuario";
    outPreset.backendType = "NativeRasterV3";
    outPreset.family = BrushFamily::Inking;
    outPreset.tipKind = TipKind::CustomBitmap;
    outPreset.hasPaperGrain = false;
    outPreset.canvasAbsorption = 0.0;
    outPreset.tipGrainStrength = 0.0;
    outPreset.baseSizePx = std::clamp(static_cast<double>(std::max(width, height)), 1.0, 1000.0);
    outPreset.spacingRatio = std::clamp(static_cast<double>(spacingPct) / 100.0, 0.01, 1.5);
    outPreset.opacity = 1.0;
    outPreset.flow = 1.0;
    outPreset.hardness = 1.0;

    std::vector<float> rawAlpha(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    const std::uint8_t* pix = &bytes[headerSize];
    for (std::size_t i = 0; i < rawAlpha.size(); ++i) {
        if (bpp == 1) {
            rawAlpha[i] = static_cast<float>(pix[i]) / 255.0f;
        } else {
            rawAlpha[i] = static_cast<float>(pix[i * 4 + 3]) / 255.0f;
        }
    }
    downsampleMaskMax256(rawAlpha, static_cast<int>(width), static_cast<int>(height),
                         outPreset.customTipAlpha, outPreset.customTipWidth, outPreset.customTipHeight);

    outPreset.provenance.sourceFormat = "GIMP Brush (.gbr)";
    outPreset.provenance.sourceName = outPreset.name;
    captureBrushDefaults(outPreset);

    rep.success = true;
    rep.presetId = outPreset.id;
    rep.presetName = outPreset.name;
    rep.conservedParams = {"customBitmapTip (" + std::to_string(outPreset.customTipWidth) + "x" + std::to_string(outPreset.customTipHeight) + ")",
                           "spacing (" + std::to_string(spacingPct) + "%)",
                           "brushName"};
    if (bpp == 4) {
        rep.approximatedParams.push_back("Punta RGBA convertida a máscara adaptativa al color activo");
    }
    return rep;
}

} // namespace studio
