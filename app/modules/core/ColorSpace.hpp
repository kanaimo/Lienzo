#pragma once

#include "Types.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace studio {

// Conversiones de espacio de color, IEEE-754 half-float (RGBA16F) y fórmulas
// W3C Compositing & Blending Level 1 para composición de CAPAS.
// Nota arquitectónica: los modos de capa (BlendMode) están estrictamente separados
// de DualBrushMode y TextureBlendMode del motor de pinceles.
namespace color {

inline float clamp01(float v) noexcept {
    return (v < 0.0f) ? 0.0f : ((v > 1.0f) ? 1.0f : v);
}

inline float srgbToLinear(float c) noexcept {
    const float v = clamp01(c);
    if (v <= 0.04045f) {
        return v * (1.0f / 12.92f);
    }
    return std::pow((v + 0.055f) * (1.0f / 1.055f), 2.4f);
}

inline float linearToSrgb(float c) noexcept {
    const float v = clamp01(c);
    if (v <= 0.0031308f) {
        return v * 12.92f;
    }
    return 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}

inline const std::array<float, 256>& srgb8ToLinearLut() noexcept {
    static const std::array<float, 256> kLut = []() {
        std::array<float, 256> t{};
        for (int i = 0; i < 256; ++i) {
            t[static_cast<std::size_t>(i)] = srgbToLinear(static_cast<float>(i) * (1.0f / 255.0f));
        }
        return t;
    }();
    return kLut;
}

inline float srgb8ToLinear(std::uint8_t c) noexcept {
    return srgb8ToLinearLut()[c];
}

inline std::uint8_t linearToSrgb8(float c) noexcept {
    const float s = linearToSrgb(c);
    return static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(s * 255.0f)), 0, 255));
}

inline std::uint8_t unormToU8(float c) noexcept {
    return static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(clamp01(c) * 255.0f)), 0, 255));
}

// Conversión IEEE-754 binary32 -> binary16 (round-to-nearest-even simplificado seguro)
inline std::uint16_t floatToHalf(float value) noexcept {
    std::uint32_t f = 0;
    std::memcpy(&f, &value, sizeof(f));

    const std::uint32_t sign = (f >> 16) & 0x8000u;
    std::int32_t exp = static_cast<std::int32_t>((f >> 23) & 0xFFu) - 127 + 15;
    std::uint32_t mant = f & 0x007FFFFFu;

    if (exp <= 0) {
        if (exp < -10) {
            return static_cast<std::uint16_t>(sign);
        }
        mant |= 0x00800000u;
        const std::uint32_t shift = static_cast<std::uint32_t>(14 - exp);
        std::uint32_t halfMant = mant >> shift;
        if ((mant >> (shift - 1)) & 1u) {
            halfMant += 1u;
        }
        return static_cast<std::uint16_t>(sign | halfMant);
    }
    if (exp >= 31) {
        if (mant != 0 && ((f >> 23) & 0xFFu) == 0xFFu) {
            return static_cast<std::uint16_t>(sign | 0x7E00u); // NaN
        }
        return static_cast<std::uint16_t>(sign | 0x7C00u); // Inf
    }
    const std::uint32_t roundBit = (mant >> 12) & 1u;
    std::uint32_t h = sign | (static_cast<std::uint32_t>(exp) << 10) | (mant >> 13);
    h += roundBit;
    return static_cast<std::uint16_t>(h);
}

// Conversión IEEE-754 binary16 -> binary32
inline float halfToFloat(std::uint16_t h) noexcept {
    const std::uint32_t sign = (static_cast<std::uint32_t>(h) & 0x8000u) << 16;
    std::uint32_t exp = (static_cast<std::uint32_t>(h) >> 10) & 0x1Fu;
    std::uint32_t mant = static_cast<std::uint32_t>(h) & 0x03FFu;

    std::uint32_t f = 0;
    if (exp == 0) {
        if (mant == 0) {
            f = sign;
        } else {
            // Subnormal -> normal
            exp = 1;
            while ((mant & 0x0400u) == 0) {
                mant <<= 1;
                --exp;
            }
            mant &= 0x03FFu;
            f = sign | ((exp + 127 - 15) << 23) | (mant << 13);
        }
    } else if (exp == 31) {
        f = sign | 0x7F800000u | (mant << 13);
    } else {
        f = sign | ((exp + 127 - 15) << 23) | (mant << 13);
    }

    float out = 0.0f;
    std::memcpy(&out, &f, sizeof(out));
    return out;
}

struct ColorRGBA16F {
    std::uint16_t r = 0;
    std::uint16_t g = 0;
    std::uint16_t b = 0;
    std::uint16_t a = 0x3C00u; // 1.0f

    static ColorRGBA16F fromLinearPremul(float lr, float lg, float lb, float alpha) noexcept {
        return ColorRGBA16F{
            floatToHalf(lr * alpha),
            floatToHalf(lg * alpha),
            floatToHalf(lb * alpha),
            floatToHalf(clamp01(alpha))
        };
    }

    static ColorRGBA16F fromSrgb8(ColorRGBA8 c, bool premultiply = true) noexcept {
        const float lr = srgb8ToLinear(c.r);
        const float lg = srgb8ToLinear(c.g);
        const float lb = srgb8ToLinear(c.b);
        const float a = static_cast<float>(c.a) * (1.0f / 255.0f);
        if (premultiply) {
            return fromLinearPremul(lr, lg, lb, a);
        }
        return ColorRGBA16F{floatToHalf(lr), floatToHalf(lg), floatToHalf(lb), floatToHalf(a)};
    }

    ColorRGBA8 toSrgb8(bool unpremultiply = true) const noexcept {
        const float alpha = clamp01(halfToFloat(this->a));
        if (alpha <= 1e-6f) {
            return ColorRGBA8{0, 0, 0, 0};
        }
        float lr = halfToFloat(r);
        float lg = halfToFloat(g);
        float lb = halfToFloat(b);
        if (unpremultiply) {
            const float invA = 1.0f / alpha;
            lr *= invA;
            lg *= invA;
            lb *= invA;
        }
        return ColorRGBA8{
            linearToSrgb8(lr),
            linearToSrgb8(lg),
            linearToSrgb8(lb),
            unormToU8(alpha)
        };
    }
};

// Función separable de mezcla por canal B(cb, cs), valores straight en [0..1].
inline float blendChannel(BlendMode mode, float cb, float cs) noexcept {
    cb = clamp01(cb);
    cs = clamp01(cs);
    switch (mode) {
        case BlendMode::Normal:
            return cs;
        case BlendMode::Multiply:
            return cb * cs;
        case BlendMode::Add:
            return std::min(1.0f, cb + cs);
        case BlendMode::Screen:
            return cb + cs - cb * cs;
        case BlendMode::Overlay:
            return (cb <= 0.5f)
                ? (2.0f * cb * cs)
                : (1.0f - 2.0f * (1.0f - cb) * (1.0f - cs));
        case BlendMode::Darken:
            return std::min(cb, cs);
        case BlendMode::Lighten:
            return std::max(cb, cs);
        case BlendMode::ColorDodge:
            // W3C Compositing & Blending Level 1
            if (cb <= 1e-6f) return 0.0f;
            if (cs >= 1.0f - 1e-6f) return 1.0f;
            return std::min(1.0f, cb / (1.0f - cs));
        case BlendMode::ColorBurn:
            // W3C Compositing & Blending Level 1
            if (cb >= 1.0f - 1e-6f) return 1.0f;
            if (cs <= 1e-6f) return 0.0f;
            return 1.0f - std::min(1.0f, (1.0f - cb) / cs);
        case BlendMode::LinearBurn:
            return clamp01(cb + cs - 1.0f);
        default:
            return cs;
    }
}

// Composición Porter-Duff / W3C separable para píxeles straight RGBA en [0..1]:
// Premultiplica internamente, aplica B(cb, cs) en la región solapada y devuelve straight RGBA.
// Soporta espacio lineal (exactitud fotométrica) o sRGB directo (compatibilidad/velocidad RGBA8).
inline void compositePixelStraight(BlendMode mode,
                                   float& dstR,
                                   float& dstG,
                                   float& dstB,
                                   float& dstA,
                                   float srcR,
                                   float srcG,
                                   float srcB,
                                   float srcA) noexcept {
    const float sa = clamp01(srcA);
    if (sa <= 1e-6f) return;

    const float da = clamp01(dstA);
    const float outA = sa + da * (1.0f - sa);
    if (outA <= 1e-6f) {
        dstR = dstG = dstB = dstA = 0.0f;
        return;
    }

    if (da <= 1e-6f) {
        dstR = clamp01(srcR);
        dstG = clamp01(srcG);
        dstB = clamp01(srcB);
        dstA = outA;
        return;
    }

    const float br = blendChannel(mode, dstR, srcR);
    const float bg = blendChannel(mode, dstG, srcG);
    const float bb = blendChannel(mode, dstB, srcB);

    // W3C §9.1 Non-separable / separable generalized compositing in premultiplied space:
    // co = (1 - ab)*as*cs + (1 - as)*ab*cb + as*ab*B(cb, cs)
    const float wSrc = (1.0f - da) * sa;
    const float wDst = (1.0f - sa) * da;
    const float wBld = sa * da;
    const float invOutA = 1.0f / outA;

    dstR = clamp01((wSrc * srcR + wDst * dstR + wBld * br) * invOutA);
    dstG = clamp01((wSrc * srcG + wDst * dstG + wBld * bg) * invOutA);
    dstB = clamp01((wSrc * srcB + wDst * dstB + wBld * bb) * invOutA);
    dstA = outA;
}

// Punto de entrada para bytes RGBA8 con opción de mezcla en luz lineal o sRGB.
inline void compositeLayerRgba8(BlendMode mode,
                                std::uint8_t* dstRgba,
                                float srcR8,
                                float srcG8,
                                float srcB8,
                                float srcA01,
                                bool linearLight) noexcept {
    const float sa = clamp01(srcA01);
    if (sa <= 1e-5f) return;

    if (linearLight) {
        float dr = srgb8ToLinear(dstRgba[0]);
        float dg = srgb8ToLinear(dstRgba[1]);
        float db = srgb8ToLinear(dstRgba[2]);
        float da = static_cast<float>(dstRgba[3]) * (1.0f / 255.0f);
        const float sr = srgbToLinear(srcR8 * (1.0f / 255.0f));
        const float sg = srgbToLinear(srcG8 * (1.0f / 255.0f));
        const float sb = srgbToLinear(srcB8 * (1.0f / 255.0f));
        compositePixelStraight(mode, dr, dg, db, da, sr, sg, sb, sa);
        dstRgba[0] = linearToSrgb8(dr);
        dstRgba[1] = linearToSrgb8(dg);
        dstRgba[2] = linearToSrgb8(db);
        dstRgba[3] = unormToU8(da);
    } else {
        float dr = static_cast<float>(dstRgba[0]) * (1.0f / 255.0f);
        float dg = static_cast<float>(dstRgba[1]) * (1.0f / 255.0f);
        float db = static_cast<float>(dstRgba[2]) * (1.0f / 255.0f);
        float da = static_cast<float>(dstRgba[3]) * (1.0f / 255.0f);
        const float sr = srcR8 * (1.0f / 255.0f);
        const float sg = srcG8 * (1.0f / 255.0f);
        const float sb = srcB8 * (1.0f / 255.0f);
        compositePixelStraight(mode, dr, dg, db, da, sr, sg, sb, sa);
        dstRgba[0] = unormToU8(dr);
        dstRgba[1] = unormToU8(dg);
        dstRgba[2] = unormToU8(db);
        dstRgba[3] = unormToU8(da);
    }
}

} // namespace color
} // namespace studio
