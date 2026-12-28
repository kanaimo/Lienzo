#include "RulerSystem.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace studio {

namespace {
constexpr double kPi = 3.14159265358979323846;

inline double degToRad(double deg) noexcept {
    return deg * kPi / 180.0;
}
} // namespace

void RulerSystem::setSpec(const RulerSpec& spec) noexcept {
    m_spec = spec;
    m_spec.radiusX = std::max(12.0, m_spec.radiusX);
    m_spec.radiusY = std::max(12.0, m_spec.radiusY);
    m_spec.symmetryAxes = std::clamp(m_spec.symmetryAxes, 1, 8);
}

int RulerSystem::expectedPathCount() const noexcept {
    if (!isActive() || m_spec.type != RulerType::Symmetry) {
        return 1;
    }
    if (m_spec.symmetryAxes <= 1) {
        return 2;
    }
    return m_spec.symmetryMirror ? (m_spec.symmetryAxes * 2) : m_spec.symmetryAxes;
}

ConstrainedPoint RulerSystem::projectOntoLine(double px, double py, double ox, double oy, double angleRad) const noexcept {
    const double ux = std::cos(angleRad);
    const double uy = std::sin(angleRad);
    const double t = (px - ox) * ux + (py - oy) * uy;
    return ConstrainedPoint{ox + ux * t, oy + uy * t};
}

ConstrainedPoint RulerSystem::projectOntoEllipse(double px, double py, double scaleFactor) const noexcept {
    const double a = std::max(8.0, m_spec.radiusX * scaleFactor);
    const double b = std::max(8.0, m_spec.radiusY * scaleFactor);
    const double rad = degToRad(m_spec.angleDeg);
    const double c = std::cos(rad);
    const double s = std::sin(rad);

    const double dx = px - m_spec.anchorX;
    const double dy = py - m_spec.anchorY;
    const double lx = dx * c + dy * s;
    const double ly = -dx * s + dy * c;

    // Proyección angular paramétrica refinada (estable y sin saltos en excentricidades altas)
    double theta = std::atan2(ly / b, lx / a);
    for (int iter = 0; iter < 3; ++iter) {
        const double ct = std::cos(theta);
        const double st = std::sin(theta);
        const double ex = a * ct;
        const double ey = b * st;
        const double fx = (ex - lx) * (-a * st) + (ey - ly) * (b * ct);
        const double dfx = (a * st) * (a * st) + (b * ct) * (b * ct) - (ex - lx) * (a * ct) - (ey - ly) * (b * st);
        if (std::abs(dfx) > 1e-6) {
            theta -= std::clamp(fx / dfx, -0.35, 0.35);
        }
    }

    const double ex = a * std::cos(theta);
    const double ey = b * std::sin(theta);
    return ConstrainedPoint{
        m_spec.anchorX + ex * c - ey * s,
        m_spec.anchorY + ex * s + ey * c
    };
}

void RulerSystem::emitSymmetryPoints(double docX, double docY, std::vector<ConstrainedPoint>& outPaths) const {
    outPaths.clear();
    const double dx = docX - m_spec.anchorX;
    const double dy = docY - m_spec.anchorY;
    // En Simetria, 0 grados corresponde al eje vertical clasico (espejo izquierda <-> derecha)
    const double baseRad = degToRad(m_spec.angleDeg + 90.0);

    if (m_spec.symmetryAxes <= 1) {
        outPaths.push_back(ConstrainedPoint{docX, docY});
        // Reflexión bilateral respecto al eje baseRad
        const double ux = std::cos(baseRad);
        const double uy = std::sin(baseRad);
        const double proj = dx * ux + dy * uy;
        const double mx = 2.0 * proj * ux - dx;
        const double my = 2.0 * proj * uy - dy;
        outPaths.push_back(ConstrainedPoint{m_spec.anchorX + mx, m_spec.anchorY + my});
        return;
    }

    const int n = m_spec.symmetryAxes;
    const double step = (2.0 * kPi) / static_cast<double>(n);

    // Coordenadas locales respecto al eje base
    const double cb = std::cos(baseRad);
    const double sb = std::sin(baseRad);
    const double lx = dx * cb + dy * sb;
    const double ly = -dx * sb + dy * cb;

    for (int k = 0; k < n; ++k) {
        const double ang = static_cast<double>(k) * step + baseRad;
        const double ca = std::cos(ang);
        const double sa = std::sin(ang);
        outPaths.push_back(ConstrainedPoint{
            m_spec.anchorX + lx * ca - ly * sa,
            m_spec.anchorY + lx * sa + ly * ca
        });
        if (m_spec.symmetryMirror) {
            outPaths.push_back(ConstrainedPoint{
                m_spec.anchorX + lx * ca - (-ly) * sa,
                m_spec.anchorY + lx * sa + (-ly) * ca
            });
        }
    }
}

void RulerSystem::beginStroke(double docX, double docY, std::vector<ConstrainedPoint>& outPaths) {
    m_strokeOriginX = docX;
    m_strokeOriginY = docY;
    m_activeEllipseScale = 1.0;

    if (isActive() && m_spec.type == RulerType::Ellipse && m_spec.concentricEllipse) {
        const double rad = degToRad(m_spec.angleDeg);
        const double c = std::cos(rad);
        const double s = std::sin(rad);
        const double dx = docX - m_spec.anchorX;
        const double dy = docY - m_spec.anchorY;
        const double lx = dx * c + dy * s;
        const double ly = -dx * s + dy * c;
        const double normR = std::hypot(lx / m_spec.radiusX, ly / m_spec.radiusY);
        m_activeEllipseScale = std::clamp(normR, 0.08, 6.0);
    }

    mapStrokePoint(docX, docY, outPaths);
}

void RulerSystem::mapStrokePoint(double docX, double docY, std::vector<ConstrainedPoint>& outPaths) const {
    outPaths.clear();
    if (!isActive()) {
        outPaths.push_back(ConstrainedPoint{docX, docY});
        return;
    }

    switch (m_spec.type) {
        case RulerType::Linear:
            outPaths.push_back(projectOntoLine(docX, docY, m_spec.anchorX, m_spec.anchorY, degToRad(m_spec.angleDeg)));
            break;
        case RulerType::Parallel:
            outPaths.push_back(projectOntoLine(docX, docY, m_strokeOriginX, m_strokeOriginY, degToRad(m_spec.angleDeg)));
            break;
        case RulerType::Ellipse:
            outPaths.push_back(projectOntoEllipse(docX, docY, m_activeEllipseScale));
            break;
        case RulerType::Symmetry:
            emitSymmetryPoints(docX, docY, outPaths);
            break;
        case RulerType::None:
        default:
            outPaths.push_back(ConstrainedPoint{docX, docY});
            break;
    }
}

void RulerSystem::buildVisualGuides(int docWidthPx,
                                    int docHeightPx,
                                    std::vector<GuideSegment>& outSegments,
                                    std::vector<GuideEllipse>& outEllipses) const {
    outSegments.clear();
    outEllipses.clear();
    if (!isActive()) return;

    const double span = std::hypot(static_cast<double>(docWidthPx), static_cast<double>(docHeightPx)) * 1.4;
    const double rad = degToRad(m_spec.angleDeg);
    const double ux = std::cos(rad);
    const double uy = std::sin(rad);

    if (m_spec.type == RulerType::Linear) {
        outSegments.push_back(GuideSegment{
            m_spec.anchorX - ux * span, m_spec.anchorY - uy * span,
            m_spec.anchorX + ux * span, m_spec.anchorY + uy * span,
            true
        });
    } else if (m_spec.type == RulerType::Parallel) {
        const double nx = -uy;
        const double ny = ux;
        for (int k = -4; k <= 4; ++k) {
            const double ox = m_spec.anchorX + nx * (static_cast<double>(k) * 160.0);
            const double oy = m_spec.anchorY + ny * (static_cast<double>(k) * 160.0);
            outSegments.push_back(GuideSegment{
                ox - ux * span, oy - uy * span,
                ox + ux * span, oy + uy * span,
                k == 0
            });
        }
    } else if (m_spec.type == RulerType::Ellipse) {
        outEllipses.push_back(GuideEllipse{
            m_spec.anchorX, m_spec.anchorY,
            m_spec.radiusX, m_spec.radiusY,
            m_spec.angleDeg
        });
    } else if (m_spec.type == RulerType::Symmetry) {
        const double symRad = degToRad(m_spec.angleDeg + 90.0);
        const double sx = std::cos(symRad);
        const double sy = std::sin(symRad);
        if (m_spec.symmetryAxes <= 1) {
            outSegments.push_back(GuideSegment{
                m_spec.anchorX - sx * span, m_spec.anchorY - sy * span,
                m_spec.anchorX + sx * span, m_spec.anchorY + sy * span,
                true
            });
        } else {
            const double step = (2.0 * kPi) / static_cast<double>(m_spec.symmetryAxes);
            for (int k = 0; k < m_spec.symmetryAxes; ++k) {
                const double a = symRad + static_cast<double>(k) * step;
                const double ax = std::cos(a);
                const double ay = std::sin(a);
                outSegments.push_back(GuideSegment{
                    m_spec.anchorX, m_spec.anchorY,
                    m_spec.anchorX + ax * span, m_spec.anchorY + ay * span,
                    k == 0
                });
            }
        }
    }
}

std::string RulerSystem::serialize() const {
    std::ostringstream oss;
    oss << "v=" << m_spec.version
        << ";type=" << static_cast<int>(m_spec.type)
        << ";en=" << (m_spec.enabled ? 1 : 0)
        << ";ax=" << m_spec.anchorX
        << ";ay=" << m_spec.anchorY
        << ";ang=" << m_spec.angleDeg
        << ";rx=" << m_spec.radiusX
        << ";ry=" << m_spec.radiusY
        << ";conc=" << (m_spec.concentricEllipse ? 1 : 0)
        << ";axes=" << m_spec.symmetryAxes
        << ";mir=" << (m_spec.symmetryMirror ? 1 : 0);
    return oss.str();
}

bool RulerSystem::deserialize(const std::string& data, RulerSpec& outSpec) {
    if (data.empty()) return false;
    RulerSpec spec{};
    std::istringstream iss(data);
    std::string token;
    while (std::getline(iss, token, ';')) {
        const auto eq = token.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = token.substr(0, eq);
        const std::string v = token.substr(eq + 1);
        try {
            if (k == "v") spec.version = std::stoi(v);
            else if (k == "type") spec.type = static_cast<RulerType>(std::stoi(v));
            else if (k == "en") spec.enabled = (std::stoi(v) != 0);
            else if (k == "ax") spec.anchorX = std::stod(v);
            else if (k == "ay") spec.anchorY = std::stod(v);
            else if (k == "ang") spec.angleDeg = std::stod(v);
            else if (k == "rx") spec.radiusX = std::stod(v);
            else if (k == "ry") spec.radiusY = std::stod(v);
            else if (k == "conc") spec.concentricEllipse = (std::stoi(v) != 0);
            else if (k == "axes") spec.symmetryAxes = std::stoi(v);
            else if (k == "mir") spec.symmetryMirror = (std::stoi(v) != 0);
        } catch (...) {
            return false;
        }
    }
    outSpec = spec;
    return true;
}

} // namespace studio
