#pragma once

#include "../core/BrushTypes.hpp"

#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QQuickItem>
#include <QString>
#include <functional>

namespace p3 {

// Captura directa de WM_POINTER* + GetPointerPenInfoHistory (400 Hz en UGEE 1600)
// evitando que QML procese cada muestra individual.
class Win32StylusFeeder : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
public:
    using SampleCallback = std::function<void(const RawInputSample&)>;

    explicit Win32StylusFeeder(QObject* parent = nullptr);
    ~Win32StylusFeeder() override = default;

    void attachCanvasItem(QQuickItem* canvasItem, SampleCallback callback);
    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

    bool isActive() const noexcept { return m_hasSeenPen; }
    QString statusLabel() const { return m_status; }

private:
    QQuickItem* m_canvasItem = nullptr;
    SampleCallback m_callback;
    bool m_hasSeenPen = false;
    bool m_capturingStroke = false;
    std::uint32_t m_activePointerId = 0;
    std::uint32_t m_lastMsgId = 0;
    std::uintptr_t m_lastWParam = 0;
    std::intptr_t m_lastLParam = 0;
    std::uint32_t m_lastMsgTime = 0;
    QString m_status = QStringLiteral("Esperando stylus WM_POINTER");
};

} // namespace p3
