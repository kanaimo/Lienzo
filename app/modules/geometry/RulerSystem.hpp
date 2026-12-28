#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace studio {

enum class RulerType {
    None = 0,
    Linear = 1,
    Parallel = 2,
    Ellipse = 3,
    Symmetry = 4
};

inline const char* toString(RulerType t) noexcept {
    switch (t) {
        case RulerType::None: return "None";
        case RulerType::Linear: return "Linear";
        case RulerType::Parallel: return "Parallel";
        case RulerType::Ellipse: return "Ellipse";
        case RulerType::Symmetry: return "Symmetry";
        default: return "None";
    }
}

struct RulerSpec {
    int version = 1;
    RulerType type = RulerType::None;
    bool enabled = true;
    double anchorX = 1024.0;
    double anchorY = 640.0;
    double angleDeg = 0.0;
    double radiusX = 320.0;
    double radiusY = 200.0;
    bool concentricEllipse = true;
    int symmetryAxes = 1;      // 1 = espejo bilateral; 2..8 = simetría radial
    bool symmetryMirror = true;
};

struct ConstrainedPoint {
    double x = 0.0;
    double y = 0.0;
};

struct GuideSegment {
    double x1 = 0.0;
    double y1 = 0.0;
    double x2 = 0.0;
    double y2 = 0.0;
    bool primary = true;
};

struct GuideEllipse {
    double cx = 0.0;
    double cy = 0.0;
    double rx = 0.0;
    double ry = 0.0;
    double angleDeg = 0.0;
};

// Sistema modular de reglas y geometría (Documento 06):
// Puro C++20 sin dependencias de UI. Separa geometría, snapping, guías visuales y serialización.
class RulerSystem {
public:
    void setSpec(const RulerSpec& spec) noexcept;
    const RulerSpec& spec() const noexcept { return m_spec; }
    bool isActive() const noexcept { return m_spec.enabled && m_spec.type != RulerType::None; }

    // Reinicia el anclaje temporal del trazo (usado en Paralelas y Elipse concéntrica)
    void beginStroke(double docX, double docY, std::vector<ConstrainedPoint>& outPaths);
    void mapStrokePoint(double docX, double docY, std::vector<ConstrainedPoint>& outPaths) const;
    int expectedPathCount() const noexcept;

    void buildVisualGuides(int docWidthPx,
                           int docHeightPx,
                           std::vector<GuideSegment>& outSegments,
                           std::vector<GuideEllipse>& outEllipses) const;

    std::string serialize() const;
    static bool deserialize(const std::string& data, RulerSpec& outSpec);

private:
    ConstrainedPoint projectOntoLine(double px, double py, double ox, double oy, double angleRad) const noexcept;
    ConstrainedPoint projectOntoEllipse(double px, double py, double scaleFactor) const noexcept;
    void emitSymmetryPoints(double docX, double docY, std::vector<ConstrainedPoint>& outPaths) const;

    RulerSpec m_spec{};
    double m_strokeOriginX = 0.0;
    double m_strokeOriginY = 0.0;
    double m_activeEllipseScale = 1.0;
};

} // namespace studio
