#pragma once

#include <cstdint>
#include <string>

namespace studio {

enum class MaterialKind : std::uint8_t {
    Default = 0,
    Graphite = 1,
    Charcoal = 2,
    ChalkPastel = 3,
    Ink = 4,
    Bristle = 5
};

inline const char* toString(MaterialKind k) noexcept {
    switch (k) {
        case MaterialKind::Graphite: return "graphite";
        case MaterialKind::Charcoal: return "charcoal";
        case MaterialKind::ChalkPastel: return "chalk";
        case MaterialKind::Ink: return "ink";
        case MaterialKind::Bristle: return "bristle";
        case MaterialKind::Default:
        default: return "default";
    }
}

MaterialKind materialKindFromId(const std::string& materialId) noexcept;
bool materialNeedsLoadChannel(MaterialKind kind) noexcept;

enum class SurfaceInteractionScope : std::uint8_t {
    None = 0,
    EdgesOnly = 1,
    DepositOnly = 2,
    Both = 3
};

struct MaterialSampleContext {
    float rawMask = 0.0f;            // Máscara base del pincel (punta + textura propia) [0..1]
    float pressure01 = 0.75f;        // Presión normalizada [0..1]
    float flow01 = 1.0f;             // Flujo efectivo [0..1]
    float accumDensity = 0.0f;       // Carga acumulada previa del material en este píxel [0..1]
    float surfaceHeight = 1.0f;      // Altura calibrada del soporte [0..1] (1 = cresta, 0 = valle)
    float surfaceSlope = 0.0f;       // Magnitud del gradiente local derivada al vuelo
    float gradX = 0.0f;              // Derivada dH/dx
    float gradY = 0.0f;              // Derivada dH/dy
    float strokeDirX = 1.0f;         // Vector dirección unitario del trazo
    float strokeDirY = 0.0f;
    float surfaceRoughness = 0.5f;   // Rugosidad física del soporte [0..1]
    float surfacePorosity = 0.5f;    // Porosidad física del soporte [0..1]
    float surfaceAbsorption = 0.5f;  // Absorción física del soporte [0..1]
    float interactionStrength = 1.0f;// Fuerza efectiva de interacción [0..1]
    float interactionDepth = 0.75f;  // Profundidad de penetración en valles [0..1]
    int docX = 0;
    int docY = 0;
    int dabIndex = 0;
    std::uint32_t seed = 0;
};

struct MaterialSampleResult {
    float depositAlpha = 0.0f; // Máscara modulada final para depositar este dab [0..1]
    float toothCeiling = 1.0f; // Techo de acumulación física en este píxel [0..1]
    float loadDelta = 0.0f;    // Incremento de carga en el canal opcional materialLoad [0..1]
};

// Interfaz modular de interacción material-soporte (sin cadenas de `if` en BrushEngine).
class IMaterialInteractionModel {
public:
    virtual ~IMaterialInteractionModel() = default;
    virtual MaterialKind kind() const noexcept = 0;
    virtual const char* name() const noexcept = 0;
    virtual SurfaceInteractionScope scope() const noexcept = 0;
    virtual bool usesLoadChannel() const noexcept = 0;
    virtual MaterialSampleResult evaluate(const MaterialSampleContext& ctx) const noexcept = 0;
};

// Registro estático sin asignaciones en heap por píxel (hot-loop friendly).
class MaterialInteractionRegistry {
public:
    static const IMaterialInteractionModel& modelFor(MaterialKind kind) noexcept;
    static const IMaterialInteractionModel& modelForId(const std::string& materialId) noexcept;
};

} // namespace studio
