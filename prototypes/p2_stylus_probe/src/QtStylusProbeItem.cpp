#include "QtStylusProbeItem.hpp"
#include "platform/Win32RawProbe.hpp" // solo utilidades o separación limpia

#include <QDir>
#include <QEventPoint>
#include <QInputDevice>
#include <QPointerEvent>
#include <QPointingDevice>
#include <QQuickWindow>
#include <QSGFlatColorMaterial>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <QTabletEvent>
#include <chrono>
#include <cmath>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace p2 {

namespace {

std::int64_t nowUs() noexcept {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string queryOsLabel() {
#ifdef _WIN32
    OSVERSIONINFOEXW osvi{};
    osvi.dwOSVersionInfoSize = sizeof(osvi);
    using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOEXW);
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        if (auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"))) {
            if (fn(&osvi) == 0) {
                return "Windows " + std::to_string(osvi.dwMajorVersion) + "." +
                       std::to_string(osvi.dwMinorVersion) + " Build " +
                       std::to_string(osvi.dwBuildNumber);
            }
        }
    }
    return "Windows";
#else
    return "POSIX";
#endif
}

CapabilitiesFlags mapCapabilities(const QInputDevice* dev) {
    CapabilitiesFlags c{};
    if (!dev) return c;
    const auto caps = dev->capabilities();
    c.hasPressure = caps.testFlag(QInputDevice::Capability::Pressure);
    c.hasTiltX = caps.testFlag(QInputDevice::Capability::XTilt);
    c.hasTiltY = caps.testFlag(QInputDevice::Capability::YTilt);
    c.hasTwist = caps.testFlag(QInputDevice::Capability::Rotation);
    c.hasHoverDistance = caps.testFlag(QInputDevice::Capability::ZPosition) ||
                         caps.testFlag(QInputDevice::Capability::Hover);
    c.hasTangentialPressure = caps.testFlag(QInputDevice::Capability::TangentialPressure);
    c.hasAzimuth = c.hasTiltX && c.hasTiltY; // Qt 6 entrega xTilt/yTilt; azimuth se deriva si ambos existen
    c.hasButtons = true;
    return c;
}

ToolType mapPointerType(QPointingDevice::PointerType pt) {
    switch (pt) {
        case QPointingDevice::PointerType::Pen: return ToolType::Stylus;
        case QPointingDevice::PointerType::Eraser: return ToolType::Eraser;
        case QPointingDevice::PointerType::Finger: return ToolType::Touch;
        case QPointingDevice::PointerType::Generic: return ToolType::Mouse;
        default: return ToolType::Unknown;
    }
}

} // namespace

QtStylusProbeItem::QtStylusProbeItem(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setAcceptTouchEvents(true);
    m_vertices.reserve(65536);
}

void QtStylusProbeItem::setLogger(InputSessionLogger* logger, InputRoute qtRoute) {
    m_logger = logger;
    m_qtRoute = qtRoute;
}

void QtStylusProbeItem::connectWindowSignals() {
    if (!m_windowConnected && window()) {
        m_windowConnected = true;
        connect(window(), &QQuickWindow::frameSwapped,
                this, &QtStylusProbeItem::onFrameSwapped,
                Qt::DirectConnection);
    }
}

void QtStylusProbeItem::setCurrentTestTag(const QString& tag) {
    if (m_testTag == tag) return;
    m_testTag = tag;
    emit hudChanged();
    emit testTagChanged(tag);
}

void QtStylusProbeItem::clearStrokes() {
    m_vertices.clear();
    m_hasPrevPoint = false;
    if (m_logger) {
        m_logger->clear();
    }
    m_sampleCount = 0;
    update();
    emit hudChanged();
}

QString QtStylusProbeItem::exportResults(const QString& outDir, const QString& activeBackend) {
    if (!m_logger) {
        return QStringLiteral("Sin logger");
    }
    QDir().mkpath(outDir);
    const QString csvPath = outDir + QStringLiteral("/p2_samples_%1.csv").arg(activeBackend);
    const QString jsonPath = outDir + QStringLiteral("/p2_summary_%1.json").arg(activeBackend);
    const bool okCsv = m_logger->exportCsv(csvPath.toStdString());
    const bool okJson = m_logger->exportSummaryJson(jsonPath.toStdString(), queryOsLabel(), activeBackend.toStdString());
    if (okCsv && okJson) {
        return QStringLiteral("Exportado: %1 y %2 (%3 muestras)")
            .arg(csvPath, jsonPath)
            .arg(m_logger->count());
    }
    return QStringLiteral("Error al escribir archivos en %1").arg(outDir);
}

bool QtStylusProbeItem::event(QEvent* ev) {
    connectWindowSignals();
    const std::int64_t rxUs = nowUs();

    switch (ev->type()) {
        case QEvent::TabletPress:
        case QEvent::TabletMove:
        case QEvent::TabletRelease:
        case QEvent::TabletEnterProximity:
        case QEvent::TabletLeaveProximity: {
            auto* te = static_cast<QTabletEvent*>(ev);
            handleTabletEvent(te, rxUs);
            te->accept();
            return true;
        }
        default:
            if (ev->isPointerEvent()) {
                auto* pe = static_cast<QPointerEvent*>(ev);
                if (pe->pointingDevice() &&
                    pe->pointingDevice()->type() == QInputDevice::DeviceType::Stylus) {
                    handlePointerEvent(pe, rxUs);
                    pe->accept();
                    return true;
                }
            }
            break;
    }
    return QQuickItem::event(ev);
}

void QtStylusProbeItem::handleTabletEvent(QTabletEvent* te, std::int64_t rxUs) {
    if (!m_logger || !te) return;

    const QPointingDevice* dev = te->pointingDevice();
    const CapabilitiesFlags caps = mapCapabilities(dev);

    RawInputSample s{};
    s.route = m_qtRoute;
    s.testTag = m_testTag.toStdString();
    s.tool = mapPointerType(te->pointerType());
    s.deviceId = dev ? static_cast<std::uint64_t>(dev->systemId()) : 0ull;
    s.deviceName = dev ? dev->name().toStdString() : "QtTabletDevice";
    s.caps = caps;

    const QPointF pos = te->position();
    s.x = pos.x();
    s.y = pos.y();
    s.buttonsMask = static_cast<std::uint32_t>(te->buttons().toInt());
    s.eventTimestampUs = static_cast<std::int64_t>(te->timestamp()) * 1000LL;
    s.receivedTimestampUs = rxUs;

    switch (te->type()) {
        case QEvent::TabletPress: s.kind = EventKind::Down; break;
        case QEvent::TabletMove: s.kind = (te->pressure() > 0.0 || te->buttons() != Qt::NoButton) ? EventKind::Move : EventKind::HoverMove; break;
        case QEvent::TabletRelease: s.kind = EventKind::Up; break;
        case QEvent::TabletEnterProximity: s.kind = EventKind::HoverEnter; break;
        case QEvent::TabletLeaveProximity: s.kind = EventKind::HoverExit; break;
        default: s.kind = EventKind::Unknown; break;
    }

    // Regla estricta: solo poblar si la capacidad existe realmente
    if (caps.hasPressure) {
        s.pressure = te->pressure();
    }
    if (caps.hasTiltX) {
        s.tiltXDeg = te->xTilt();
    }
    if (caps.hasTiltY) {
        s.tiltYDeg = te->yTilt();
    }
    if (caps.hasAzimuth && s.tiltXDeg.has_value() && s.tiltYDeg.has_value()) {
        const double az = std::atan2(*s.tiltXDeg, *s.tiltYDeg) * 180.0 / 3.14159265358979323846;
        s.azimuthDeg = (az < 0.0) ? (az + 360.0) : az;
    }
    if (caps.hasTwist) {
        s.twistDeg = te->rotation();
    }
    if (caps.hasHoverDistance) {
        s.hoverDistance = te->z();
    }
    if (caps.hasTangentialPressure) {
        s.tangentialPressure = te->tangentialPressure();
    }

    s.processedTimestampUs = nowUs();

    // Dibujo visual directo sin suavizado
    if (s.kind == EventKind::Down) {
        m_prevPoint = pos;
        m_hasPrevPoint = true;
    } else if (s.kind == EventKind::Move && m_hasPrevPoint) {
        const float p = static_cast<float>(s.pressure.value_or(0.5));
        const float r = 0.25f + 0.75f * p;
        const float g = 0.85f - 0.50f * p;
        const float b = 0.95f - 0.65f * p;
        m_vertices.push_back(StrokeVertex{static_cast<float>(m_prevPoint.x()), static_cast<float>(m_prevPoint.y()), r, g, b, 1.0f});
        m_vertices.push_back(StrokeVertex{static_cast<float>(pos.x()), static_cast<float>(pos.y()), r, g, b, 1.0f});
        m_prevPoint = pos;
        s.renderQueuedTimestampUs = nowUs();
        update();
    } else if (s.kind == EventKind::Up) {
        m_hasPrevPoint = false;
    }

    m_logger->append(std::move(s));

    // Actualizar HUD
    m_sampleCount = m_logger->count();
    m_pressureAvailable = caps.hasPressure;
    m_livePressure = s.pressure.value_or(0.0);
    m_tiltAvailable = caps.hasTiltX || caps.hasTiltY;
    m_liveTiltX = s.tiltXDeg.value_or(0.0);
    m_liveTiltY = s.tiltYDeg.value_or(0.0);
    m_twistAvailable = caps.hasTwist;
    m_liveTwist = s.twistDeg.value_or(0.0);
    m_lastTool = QString::fromUtf8(toString(s.tool));

    m_deviceSummary = QStringLiteral("%1 (ID: %2)")
        .arg(QString::fromStdString(s.deviceName))
        .arg(s.deviceId);
    m_liveCapabilities = QStringLiteral("Presión:%1 | TiltX:%2 | TiltY:%3 | Twist:%4 | HoverZ:%5 | Tang:%6")
        .arg(caps.hasPressure ? QStringLiteral("Sí") : QStringLiteral("N/A"))
        .arg(caps.hasTiltX ? QStringLiteral("Sí") : QStringLiteral("N/A"))
        .arg(caps.hasTiltY ? QStringLiteral("Sí") : QStringLiteral("N/A"))
        .arg(caps.hasTwist ? QStringLiteral("Sí") : QStringLiteral("N/A"))
        .arg(caps.hasHoverDistance ? QStringLiteral("Sí") : QStringLiteral("N/A"))
        .arg(caps.hasTangentialPressure ? QStringLiteral("Sí") : QStringLiteral("N/A"));

    emit hudChanged();
}

void QtStylusProbeItem::handlePointerEvent(QPointerEvent* pe, std::int64_t rxUs) {
    if (!m_logger || !pe || pe->pointCount() == 0) return;

    const QPointingDevice* dev = pe->pointingDevice();
    const CapabilitiesFlags caps = mapCapabilities(dev);
    const QEventPoint& pt = pe->point(0);

    RawInputSample s{};
    s.route = m_qtRoute;
    s.testTag = m_testTag.toStdString();
    s.tool = mapPointerType(dev ? dev->pointerType() : QPointingDevice::PointerType::Unknown);
    s.deviceId = dev ? static_cast<std::uint64_t>(dev->systemId()) : 0ull;
    s.deviceName = dev ? dev->name().toStdString() : "QtPointerDevice";
    s.caps = caps;
    s.x = pt.position().x();
    s.y = pt.position().y();
    s.eventTimestampUs = static_cast<std::int64_t>(pt.timestamp()) * 1000LL;
    s.receivedTimestampUs = rxUs;

    switch (pt.state()) {
        case QEventPoint::State::Pressed: s.kind = EventKind::Down; break;
        case QEventPoint::State::Updated: s.kind = (pt.pressure() > 0.0) ? EventKind::Move : EventKind::HoverMove; break;
        case QEventPoint::State::Released: s.kind = EventKind::Up; break;
        default: s.kind = EventKind::HoverMove; break;
    }

    if (caps.hasPressure) s.pressure = pt.pressure();
    if (caps.hasTwist) s.twistDeg = pt.rotation();
    s.processedTimestampUs = nowUs();

    if (s.kind == EventKind::Down) {
        m_prevPoint = pt.position();
        m_hasPrevPoint = true;
    } else if (s.kind == EventKind::Move && m_hasPrevPoint) {
        const float p = static_cast<float>(s.pressure.value_or(0.5));
        m_vertices.push_back(StrokeVertex{static_cast<float>(m_prevPoint.x()), static_cast<float>(m_prevPoint.y()), 0.25f + 0.75f * p, 0.85f - 0.5f * p, 0.95f - 0.65f * p, 1.0f});
        m_vertices.push_back(StrokeVertex{static_cast<float>(pt.position().x()), static_cast<float>(pt.position().y()), 0.25f + 0.75f * p, 0.85f - 0.5f * p, 0.95f - 0.65f * p, 1.0f});
        m_prevPoint = pt.position();
        s.renderQueuedTimestampUs = nowUs();
        update();
    } else if (s.kind == EventKind::Up) {
        m_hasPrevPoint = false;
    }

    m_logger->append(std::move(s));
    m_sampleCount = m_logger->count();
    emit hudChanged();
}

QSGNode* QtStylusProbeItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGGeometryNode*>(oldNode);
    if (!node) {
        node = new QSGGeometryNode();
        auto* geom = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0);
        geom->setDrawingMode(QSGGeometry::DrawLines);
        geom->setLineWidth(2.0f);
        node->setGeometry(geom);
        node->setFlag(QSGNode::OwnsGeometry);

        auto* mat = new QSGVertexColorMaterial();
        node->setMaterial(mat);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    QSGGeometry* geom = node->geometry();
    const int vertCount = static_cast<int>(m_vertices.size());
    geom->allocate(vertCount);
    auto* dst = geom->vertexDataAsColoredPoint2D();
    for (int i = 0; i < vertCount; ++i) {
        const auto& v = m_vertices[static_cast<std::size_t>(i)];
        dst[i].set(v.x, v.y,
                   static_cast<uchar>(std::clamp(v.r * 255.0f, 0.0f, 255.0f)),
                   static_cast<uchar>(std::clamp(v.g * 255.0f, 0.0f, 255.0f)),
                   static_cast<uchar>(std::clamp(v.b * 255.0f, 0.0f, 255.0f)),
                   255);
    }
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}

void QtStylusProbeItem::onFrameSwapped() {
    if (m_logger) {
        m_logger->markPresentedForPending(nowUs());
    }
}

} // namespace p2
