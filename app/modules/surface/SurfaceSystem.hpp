#pragma once

#include "../core/Types.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace studio {

enum class PaperSurfaceType {
    None = 0,
    FineBristol = 1,
    ColdPressWatercolor = 2,
    LinenCanvas = 3,
    CharcoalLaid = 4,
    RoughPaper = 5,
    CustomTexture = 6
};

inline const char* toString(PaperSurfaceType t) noexcept {
    switch (t) {
        case PaperSurfaceType::None: return "None";
        case PaperSurfaceType::FineBristol: return "FineBristol";
        case PaperSurfaceType::ColdPressWatercolor: return "ColdPressWatercolor";
        case PaperSurfaceType::LinenCanvas: return "LinenCanvas";
        case PaperSurfaceType::CharcoalLaid: return "CharcoalLaid";
        case PaperSurfaceType::RoughPaper: return "RoughPaper";
        case PaperSurfaceType::CustomTexture: return "CustomTexture";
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
        case PaperSurfaceType::RoughPaper: return "Papel Rugoso";
        case PaperSurfaceType::CustomTexture: return "Textura Personalizada";
        default: return "Liso (Sin textura)";
    }
}

inline PaperSurfaceType paperSurfaceFromString(const std::string& s) noexcept {
    if (s == "FineBristol") return PaperSurfaceType::FineBristol;
    if (s == "ColdPressWatercolor") return PaperSurfaceType::ColdPressWatercolor;
    if (s == "LinenCanvas") return PaperSurfaceType::LinenCanvas;
    if (s == "CharcoalLaid") return PaperSurfaceType::CharcoalLaid;
    if (s == "RoughPaper") return PaperSurfaceType::RoughPaper;
    if (s == "CustomTexture") return PaperSurfaceType::CustomTexture;
    return PaperSurfaceType::None;
}

struct SurfacePhysicalProps {
    double porosity = 0.5;   // [0..1] tendencia a retener polvo/carbón en valles
    double absorption = 0.5; // [0..1] absorción/sangrado de tinta y medios húmedos
    double roughness = 0.5;  // [0..1] relieve físico / diente del soporte
};

SurfacePhysicalProps defaultPhysicalProps(PaperSurfaceType type) noexcept;

// Parámetros persistentes de la superficie del documento (anclada al espacio de documento).
struct SurfaceParams {
    PaperSurfaceType type = PaperSurfaceType::None;
    double scale = 1.0;        // [0.1..8.0] escala en píxeles de documento por texel
    double rotationDeg = 0.0;  // rotación del patrón de papel en grados
    double offsetX = 0.0;      // desplazamiento X en píxeles de documento
    double offsetY = 0.0;      // desplazamiento Y en píxeles de documento
    double strength = 0.65;    // [0..1] intensidad global de la superficie
    double contrast = 1.0;     // [0.25..2.5] contraste de calibración
    double brightness = 0.0;   // [-0.5..0.5] desplazamiento de altura neutra
    bool invert = false;       // invertir crestas <-> valles
    double porosity = 0.5;     // [0..1]
    double absorption = 0.5;   // [0..1]
    double roughness = 0.5;    // [0..1]
};

// Parámetros independientes de apariencia visual del papel (separados de la física del soporte).
struct VisualPaperParams {
    bool enabled = true;
    bool usePhysicalPattern = true; // true = usa el mismo patrón base que el soporte físico
    PaperSurfaceType type = PaperSurfaceType::None;
    double scale = 1.0;
    double rotationDeg = 0.0;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double strength = 0.08;    // Intensidad sutil por defecto (0..0.45)
    double contrast = 1.0;
    double brightness = 0.0;
    bool invert = false;
};

// Sistema de Superficies y Materiales (Plan C):
// - Almacena un único canal de altura por soporte (float 0..1) con pirámide mip para anti-aliasing.
// - Reutiliza pirámides mip entre documentos mediante caché compartida (sin duplicar RAM).
// - Derivadas/pendientes/normales calculadas al vuelo (ahorra 3x RAM por documento).
// - Muestreo determinista anclado en coordenadas de DOCUMENTO (docX, docY) con precisión segura a grandes coordenadas.
// - Separa textura visual de textura física de interacción.
class SurfaceSystem {
public:
    static constexpr int kTileDim = 256;

    SurfaceSystem();

    // Textura personalizada por documento (en escala de grises 0..1, 1 canal, compartida si coincide contenido).
    bool setCustomTexture(int width,
                          int height,
                          const std::vector<float>& grayscale01,
                          const std::string& name = "CustomSurface",
                          bool makeSeamless = false,
                          bool approximatedFromRgb = false);

    // Importa imagen RGB/RGBA8 como textura personalizada de superficie.
    // Si tiene información cromática RGB (no puramente gris), calcula una aproximación de luminancia
    // para el canal de grano/altura y marca outApproximatedFromRgb = true.
    bool importCustomTextureFromRgba8(int width,
                                      int height,
                                      const std::uint8_t* rgba,
                                      const std::string& name = "CustomSurface",
                                      bool makeSeamless = true,
                                      bool* outApproximatedFromRgb = nullptr);

    void clearCustomTexture() noexcept;
    bool hasCustomTexture() const noexcept;
    bool isCustomTextureApproximatedFromRgb() const noexcept { return m_customApproximatedFromRgb; }
    int customTextureWidth() const noexcept { return m_customWidth; }
    int customTextureHeight() const noexcept { return m_customHeight; }
    const std::string& customTextureName() const noexcept { return m_customName; }
    const std::vector<float>& customTexturePixels() const noexcept;
    std::size_t allocatedCustomBytes() const noexcept;
    long customPyramidUseCount() const noexcept { return m_customPyramid ? m_customPyramid.use_count() : 0; }

    // Altura normalizada [0..1] en coordenadas de documento (API compatible previa).
    float sampleHeight(PaperSurfaceType type, double docX, double docY, double scale = 1.0) const noexcept;

    // Altura normalizada [0..1] con parámetros completos (escala, rotación, offset, inversión, mip LOD).
    float sampleHeight(const SurfaceParams& params,
                       double docX,
                       double docY,
                       double extraScale = 1.0,
                       double viewZoom = 1.0) const noexcept;

    // Altura calibrada [0..1] (contraste + brillo + inversión) en coordenadas de documento.
    float sampleCalibratedHeight(const SurfaceParams& params,
                                 double docX,
                                 double docY,
                                 double extraScale = 1.0,
                                 double viewZoom = 1.0) const noexcept;

    // Gradiente / pendiente local derivada al vuelo desde el único canal de altura.
    void sampleGradient(const SurfaceParams& params,
                        double docX,
                        double docY,
                        double extraScale,
                        float& outGx,
                        float& outGy,
                        float& outSlope) const noexcept;

    // Aplica contraste y desplazamiento de neutro/brillo estilo calibración física de papel.
    static float calibrateHeight(float rawHeight, double contrast, double brightness) noexcept;

    // Modulación legacy compatible hacia atrás.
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

    ColorRGBA8 applySubtlePaperGrain(const SurfaceParams& params,
                                     int docX,
                                     int docY,
                                     ColorRGBA8 baseColor,
                                     double visualStrength = 0.08) const noexcept;

    // Aplica únicamente textura visual desacoplada de la física de interacción.
    ColorRGBA8 applyVisualPaperTexture(const SurfaceParams& physicalParams,
                                       const VisualPaperParams& visualParams,
                                       int docX,
                                       int docY,
                                       ColorRGBA8 baseColor) const noexcept;

    // Memoria compartida de los mapas built-in (diagnóstico/benchmark).
    static std::size_t sharedBuiltInBytes() noexcept;

private:
    struct MipLevel {
        int width = 0;
        int height = 0;
        std::vector<float> data;
    };

    struct MipPyramid {
        std::vector<MipLevel> levels;
        bool empty() const noexcept { return levels.empty(); }
    };

    static void buildMipPyramid(const float* src, int w, int h, MipPyramid& out);
    static float samplePyramidLevel(const MipLevel& lvl, double sx, double sy) noexcept;
    static float samplePyramidTrilinear(const MipPyramid& pyr, double sx, double sy, float lod) noexcept;
    static std::vector<float> synthesizeSeamlessPeriodic(int w, int h, const std::vector<float>& src);

    const MipPyramid* pyramidFor(PaperSurfaceType type) const noexcept;

    int m_customWidth = 0;
    int m_customHeight = 0;
    std::string m_customName;
    bool m_customApproximatedFromRgb = false;
    std::shared_ptr<const MipPyramid> m_customPyramid;
};

} // namespace studio
