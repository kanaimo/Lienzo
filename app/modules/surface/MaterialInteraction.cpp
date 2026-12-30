#include "MaterialInteraction.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace studio {

namespace {

inline float clamp01(float v) noexcept {
    return (v < 0.0f) ? 0.0f : ((v > 1.0f) ? 1.0f : v);
}

inline std::uint32_t hash2DSeed(int x, int y, std::uint32_t seed) noexcept {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u +
                      static_cast<std::uint32_t>(y) * 668265263u +
                      seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float hash01(int x, int y, std::uint32_t seed) noexcept {
    return static_cast<float>(hash2DSeed(x, y, seed) & 0xFFFFu) / 65535.0f;
}

std::string toLowerCopy(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

// 1. Perfil neutro: mantiene compatibilidad con la modulación estándar de superficie.
class DefaultMaterialModel final : public IMaterialInteractionModel {
public:
    MaterialKind kind() const noexcept override { return MaterialKind::Default; }
    const char* name() const noexcept override { return "Default"; }
    SurfaceInteractionScope scope() const noexcept override { return SurfaceInteractionScope::Both; }
    bool usesLoadChannel() const noexcept override { return false; }

    MaterialSampleResult evaluate(const MaterialSampleContext& ctx) const noexcept override {
        const float strength = clamp01(ctx.interactionStrength);
        const float h = clamp01(ctx.surfaceHeight);
        const float press = clamp01(ctx.pressure01);
        const float cutoff = (1.0f - ctx.rawMask) * (1.05f - press * 0.30f);
        const float rawTooth = clamp01((h - cutoff) * 2.35f);
        const float valleyLeak = clamp01(1.0f - strength * 1.45f);
        const float factor = valleyLeak + (1.0f - valleyLeak) * rawTooth;
        return MaterialSampleResult{clamp01(ctx.rawMask * factor), 1.0f, ctx.rawMask * ctx.flow01 * 0.25f};
    }
};

// 2. Grafito: atrapa pigmento en las crestas a baja presión; los valles se rellenan
//    progresivamente al aumentar presión o acumulación de pasadas (accumDensity).
class GraphiteModel final : public IMaterialInteractionModel {
public:
    MaterialKind kind() const noexcept override { return MaterialKind::Graphite; }
    const char* name() const noexcept override { return "Graphite"; }
    SurfaceInteractionScope scope() const noexcept override { return SurfaceInteractionScope::Both; }
    bool usesLoadChannel() const noexcept override { return true; }

    MaterialSampleResult evaluate(const MaterialSampleContext& ctx) const noexcept override {
        const float str = clamp01(ctx.interactionStrength * (0.55f + 0.65f * ctx.surfaceRoughness));
        const float h = clamp01(ctx.surfaceHeight);
        const float press = clamp01(ctx.pressure01);
        const float load = clamp01(ctx.accumDensity);

        // El umbral de agarre baja al aumentar presión o densidad acumulada de pasadas.
        const float ridgeThreshold = clamp01(0.62f - press * 0.34f - load * 0.38f + (1.0f - ctx.rawMask) * 0.30f);
        const float slopeBoost = clamp01(ctx.surfaceSlope * 1.8f) * 0.14f;
        const float tooth = clamp01((h + slopeBoost - ridgeThreshold) / 0.38f);

        // Grano mineral fino en bordes.
        const float micro = (hash01(ctx.docX, ctx.docY, ctx.seed ^ 0x19B1u) - 0.5f) * 0.12f * (1.0f - press * 0.5f);
        const float factor = (1.0f - str) + str * clamp01(tooth + micro * (1.0f - load));

        // Techo de diente: impide rellenar valles profundos de golpe en una sola pasada suave,
        // pero sube paulatinamente conforme se acumulan pasadas y presión.
        const float baseCeil = clamp01(0.10f + h * 1.15f + press * 0.32f + load * 0.42f);
        const float ceilVal = (1.0f - str) + str * baseCeil;

        return MaterialSampleResult{
            clamp01(ctx.rawMask * factor),
            clamp01(ceilVal),
            clamp01(ctx.rawMask * ctx.flow01 * (0.28f + 0.32f * press))
        };
    }
};

// 3. Carboncillo: polvo seco poroso, fuerte rotura en papel verjurado/rugoso,
//    deposición aterciopelada que penetra gradualmente en los poros con presión.
class CharcoalModel final : public IMaterialInteractionModel {
public:
    MaterialKind kind() const noexcept override { return MaterialKind::Charcoal; }
    const char* name() const noexcept override { return "Charcoal"; }
    SurfaceInteractionScope scope() const noexcept override { return SurfaceInteractionScope::Both; }
    bool usesLoadChannel() const noexcept override { return true; }

    MaterialSampleResult evaluate(const MaterialSampleContext& ctx) const noexcept override {
        const float porosity = clamp01(ctx.surfacePorosity);
        const float str = clamp01(ctx.interactionStrength * (0.60f + 0.65f * porosity));
        const float h = clamp01(ctx.surfaceHeight);
        const float press = clamp01(ctx.pressure01);
        const float load = clamp01(ctx.accumDensity);

        const float grain = hash01(ctx.docX, ctx.docY, ctx.seed ^ 0x4C0Au);
        const float dustyThreshold = clamp01(0.56f - press * 0.38f - load * 0.40f + (1.0f - ctx.rawMask) * 0.28f);
        const float ridge = clamp01((h - dustyThreshold) / 0.46f);
        const float dustySpeckle = (grain < 0.15f + 0.25f * porosity * (1.0f - h))
            ? (0.30f + 0.70f * press)
            : 1.0f;
        const float factor = (1.0f - str) + str * clamp01(ridge * dustySpeckle + ctx.surfaceSlope * 0.20f);
        const float ceilVal = (1.0f - str) + str * clamp01(0.18f + h * 1.10f + press * 0.28f + load * 0.45f);

        return MaterialSampleResult{
            clamp01(ctx.rawMask * factor),
            clamp01(ceilVal),
            clamp01(ctx.rawMask * ctx.flow01 * (0.34f + 0.28f * press))
        };
    }
};

// 4. Tiza / Pastel: distribución irregular mineral (parches + saltos en valles),
//    contraste marcado entre la primera pasada y la saturación por pasadas múltiples.
class ChalkPastelModel final : public IMaterialInteractionModel {
public:
    MaterialKind kind() const noexcept override { return MaterialKind::ChalkPastel; }
    const char* name() const noexcept override { return "ChalkPastel"; }
    SurfaceInteractionScope scope() const noexcept override { return SurfaceInteractionScope::Both; }
    bool usesLoadChannel() const noexcept override { return true; }

    MaterialSampleResult evaluate(const MaterialSampleContext& ctx) const noexcept override {
        const float str = clamp01(ctx.interactionStrength * (0.65f + 0.70f * ctx.surfaceRoughness));
        const float h = clamp01(ctx.surfaceHeight);
        const float press = clamp01(ctx.pressure01);
        const float load = clamp01(ctx.accumDensity);

        // Coherencia mineral en pequeñas celdas (parches de 2 px) + micro ruido.
        const float patch = hash01(ctx.docX >> 1, ctx.docY >> 1, ctx.seed ^ 0xC4A1u);
        const float speck = hash01(ctx.docX, ctx.docY, ctx.seed ^ 0x7A2Du);
        const float mineral = 0.65f * patch + 0.35f * speck;

        // En pasada 1 los valles quedan casi limpios; en pasadas repetidas el pastel va compactando.
        const float cutoff = clamp01(0.66f - press * 0.26f - load * 0.48f + (1.0f - ctx.rawMask) * 0.36f);
        const float grab = clamp01(((h * 0.80f + mineral * 0.34f) - cutoff) / 0.24f);
        const float factor = (1.0f - str) + str * grab;

        const float ceilVal = (1.0f - str) + str * clamp01(0.06f + h * 1.18f + load * 0.56f + press * 0.20f);
        return MaterialSampleResult{
            clamp01(ctx.rawMask * factor),
            clamp01(ceilVal),
            clamp01(ctx.rawMask * ctx.flow01 * (0.30f + 0.25f * grab))
        };
    }
};

// 5. Tinta: borde nítido en papel liso; en papel poroso/absorbente produce micro-sangrado
//    y ligera absorción de borde sin generar huecos secos de tiza.
class InkModel final : public IMaterialInteractionModel {
public:
    MaterialKind kind() const noexcept override { return MaterialKind::Ink; }
    const char* name() const noexcept override { return "Ink"; }
    SurfaceInteractionScope scope() const noexcept override { return SurfaceInteractionScope::EdgesOnly; }
    bool usesLoadChannel() const noexcept override { return false; }

    MaterialSampleResult evaluate(const MaterialSampleContext& ctx) const noexcept override {
        const float absrb = clamp01(ctx.surfaceAbsorption);
        const float por = clamp01(ctx.surfacePorosity);
        const float str = clamp01(ctx.interactionStrength);
        const float h = clamp01(ctx.surfaceHeight);

        // Interior saturado casi intacto: la tinta no deja poros blancos en el centro del trazo.
        if (ctx.rawMask >= 0.72f || (absrb * str) <= 0.08f) {
            return MaterialSampleResult{ctx.rawMask, 1.0f, 0.0f};
        }

        // En bordes de papel absorbente, los valles capilares (1 - h) absorben tinta hacia afuera.
        const float capillary = (1.0f - h) * 0.65f + (1.0f - absrb) * 0.15f + ctx.surfaceSlope * 0.45f;
        const float feather = (hash01(ctx.docX, ctx.docY, ctx.seed ^ 0x1A47u) - 0.35f) * 0.35f;
        const float bleedAmt = absrb * (0.50f + 0.50f * por) * str;
        const float edgeMask = 1.0f - std::abs(ctx.rawMask - 0.36f) / 0.36f;
        const float spread = std::max(0.0f, edgeMask) * bleedAmt * (0.42f * capillary + 0.25f * feather);

        return MaterialSampleResult{clamp01(ctx.rawMask + spread), 1.0f, 0.0f};
    }
};

// 6. Cerdas / Pincel plano seco: las crestas transversales a la dirección del trazo
//    abren estrías direccionales entre pelos cuando la presión no aplasta totalmente la brocha.
class BristleModel final : public IMaterialInteractionModel {
public:
    MaterialKind kind() const noexcept override { return MaterialKind::Bristle; }
    const char* name() const noexcept override { return "Bristle"; }
    SurfaceInteractionScope scope() const noexcept override { return SurfaceInteractionScope::Both; }
    bool usesLoadChannel() const noexcept override { return true; }

    MaterialSampleResult evaluate(const MaterialSampleContext& ctx) const noexcept override {
        const float str = clamp01(ctx.interactionStrength * (0.50f + 0.65f * ctx.surfaceRoughness));
        const float h = clamp01(ctx.surfaceHeight);
        const float press = clamp01(ctx.pressure01);
        const float load = clamp01(ctx.accumDensity);

        // Alineación entre la pendiente del papel y la dirección de arrastre del pincel.
        const float dirDot = std::abs(ctx.gradX * ctx.strokeDirX + ctx.gradY * ctx.strokeDirY);
        const float perpDrag = std::clamp(ctx.surfaceSlope * 1.4f + dirDot * 2.2f, 0.0f, 1.0f);

        // Estrías finas de cerdas en papel rugoso con poca carga.
        const float coordPerp = static_cast<float>(ctx.docX) * (-ctx.strokeDirY) +
                                static_cast<float>(ctx.docY) * (ctx.strokeDirX);
        const float streak = 0.55f + 0.45f * std::sin(coordPerp * 0.95f);

        const float skipThresh = clamp01(0.50f - press * 0.30f - load * 0.35f + perpDrag * 0.22f);
        const float contact = clamp01(((h * 0.72f + streak * 0.35f) - skipThresh) / 0.34f);
        const float factor = (1.0f - str) + str * contact;
        const float ceilVal = (1.0f - str) + str * clamp01(0.28f + h * 0.95f + press * 0.30f + load * 0.35f);

        return MaterialSampleResult{
            clamp01(ctx.rawMask * factor),
            clamp01(ceilVal),
            clamp01(ctx.rawMask * ctx.flow01 * (0.26f + 0.36f * press))
        };
    }
};

const DefaultMaterialModel kDefaultModel;
const GraphiteModel kGraphiteModel;
const CharcoalModel kCharcoalModel;
const ChalkPastelModel kChalkModel;
const InkModel kInkModel;
const BristleModel kBristleModel;

} // namespace

MaterialKind materialKindFromId(const std::string& materialId) noexcept {
    if (materialId.empty()) return MaterialKind::Default;
    const std::string lo = toLowerCopy(materialId);
    if (lo == "graphite" || lo == "pencil" || lo == "grafito" || lo == "lapiz") {
        return MaterialKind::Graphite;
    }
    if (lo == "charcoal" || lo == "carboncillo") {
        return MaterialKind::Charcoal;
    }
    if (lo == "chalk" || lo == "pastel" || lo == "tiza" || lo == "crayon") {
        return MaterialKind::ChalkPastel;
    }
    if (lo == "ink" || lo == "tinta" || lo == "pen" || lo == "gpen") {
        return MaterialKind::Ink;
    }
    if (lo == "bristle" || lo == "cerdas" || lo == "oil" || lo == "oleo") {
        return MaterialKind::Bristle;
    }
    return MaterialKind::Default;
}

bool materialNeedsLoadChannel(MaterialKind kind) noexcept {
    return MaterialInteractionRegistry::modelFor(kind).usesLoadChannel();
}

const IMaterialInteractionModel& MaterialInteractionRegistry::modelFor(MaterialKind kind) noexcept {
    switch (kind) {
        case MaterialKind::Graphite: return kGraphiteModel;
        case MaterialKind::Charcoal: return kCharcoalModel;
        case MaterialKind::ChalkPastel: return kChalkModel;
        case MaterialKind::Ink: return kInkModel;
        case MaterialKind::Bristle: return kBristleModel;
        case MaterialKind::Default:
        default: return kDefaultModel;
    }
}

const IMaterialInteractionModel& MaterialInteractionRegistry::modelForId(const std::string& materialId) noexcept {
    return modelFor(materialKindFromId(materialId));
}

} // namespace studio
