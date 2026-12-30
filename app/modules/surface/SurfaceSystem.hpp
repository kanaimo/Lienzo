#pragma once

#include "../core/Types.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace studio {

enum class PaperSurfaceType {
    None = 0,
    FineBristol = 1,
    ColdPressWatercolor = 2,
    LinenCanvas = 3,
    CharcoalLaid = 4
};

inline const char* toString(PaperSurfaceType t) noexcept {
    switch (t) {
        case PaperSurfaceType::None: return "None";
        case PaperSurfaceType::FineBristol: return "FineBristol";
        case PaperSurfaceType::ColdPressWatercolor: return "ColdPressWatercolor";
        case PaperSurfaceType::LinenCanvas: return "LinenCanvas";
        case PaperSurfaceType::CharcoalLaid: return "CharcoalLaid";
        default: return "None";
    }
}

inline const char* displayName(PaperSurfaceType t) noexcept {
    switch (t) {
        case PaperSurfaceType::None: return "Liso (Sin textura)";
        case PaperSurfaceType::FineBristol: return "Bristol Grano Fino";
        case PaperSurfaceType::ColdPressWatercolor: return "Acuarela Prensado Frío";
        case PaperSurfaceType::LinenCanvas: return "Lienzo Lino";
        case PaperSurfaceType::CharcoalLaid: return "Verjurado Carboncillo";
        default: return "Liso (Sin textura)";
    }
}

inline PaperSurfaceType paperSurfaceFromString(const std::string& s) noexcept {
    if (s == "FineBristol") return PaperSurfaceType::FineBristol;
    if (s == "ColdPressWatercolor") return PaperSurfaceType::ColdPressWatercolor;
    if (s == "LinenCanvas") return PaperSurfaceType::LinenCanvas;
    if (s == "CharcoalLaid") return PaperSurfaceType::CharcoalLaid;
    return PaperSurfaceType::None;
}

// Sistema de Superficies y Materiales (Documento 05):
// - Mapas periódicos seamless de 256x256 precalculados por tipo de soporte.
// - Muestreo determinista anclado en coordenadas de DOCUMENTO (docX, docY) para que
//   el grano del papel jamás nade ni derive al desplazar/rotar/hacer zoom en la vista.
class SurfaceSystem {
public:
    static constexpr int kTileDim = 256;

    SurfaceSystem();

    // Altura normalizada [0..1] en coordenadas de documento.
    float sampleHeight(PaperSurfaceType type, double docX, double docY, double scale = 1.0) const noexcept;

    // Aplica contraste y desplazamiento de neutro/brillo estilo calibración física de papel.
    static float calibrateHeight(float rawHeight, double contrast, double brightness) noexcept;

    // Modula la máscara del pincel según relieve del soporte (las presiones bajas
    // atrapan pigmento en las crestas del papel; presiones altas llenan los valles).
    float modulateMask(PaperSurfaceType type,
                       double docX,
                       double docY,
                       double scale,
                       float rawMask,
                       double grainStrength) const noexcept;

    float modulateMask(PaperSurfaceType type,
                       double docX,
                       double docY,
                       double scale,
                       float rawMask,
                       double grainStrength,
                       bool isWetMedium,
                       float pressure01) const noexcept;

    float modulateMask(PaperSurfaceType type,
                       double docX,
                       double docY,
                       double scale,
                       float rawMask,
                       double grainStrength,
                       double contrast,
                       double brightness,
                       bool isWetMedium,
                       float pressure01) const noexcept;

    // Tinte y micro-relieve sutil del papel físico para la capa base de papel.
    ColorRGBA8 applySubtlePaperGrain(PaperSurfaceType type,
                                     int docX,
                                     int docY,
                                     ColorRGBA8 baseColor,
                                     double visualStrength = 0.08,
                                     double scale = 1.0,
                                     double contrast = 1.0,
                                     double brightness = 0.0) const noexcept;

private:
    const std::array<float, kTileDim * kTileDim>& bufferFor(PaperSurfaceType type) const noexcept;
};

} // namespace studio
