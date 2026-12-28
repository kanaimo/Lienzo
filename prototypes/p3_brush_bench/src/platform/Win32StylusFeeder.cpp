#include "Win32StylusFeeder.hpp"

#include <QQuickWindow>
#include <chrono>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {
std::int64_t nowUs() noexcept {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
} // namespace
#endif

namespace p3 {

Win32StylusFeeder::Win32StylusFeeder(QObject* parent) : QObject(parent) {}

void Win32StylusFeeder::attachCanvasItem(QQuickItem* canvasItem, SampleCallback callback) {
    m_canvasItem = canvasItem;
    m_callback = std::move(callback);
}

bool Win32StylusFeeder::nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) {
    Q_UNUSED(result);
#ifdef _WIN32
    if (!m_canvasItem || !m_callback || eventType != "windows_generic_MSG" || !message) {
        return false;
    }
    QQuickWindow* win = m_canvasItem->window();
    if (!win) {
        return false;
    }

    MSG* msg = static_cast<MSG*>(message);
    if (msg->hwnd != reinterpret_cast<HWND>(win->winId())) {
        return false;
    }

    if (msg->message == WM_POINTERCAPTURECHANGED && m_capturingStroke) {
        m_capturingStroke = false;
        return false;
    }

    if (msg->message != WM_POINTERDOWN &&
        msg->message != WM_POINTERUPDATE &&
        msg->message != WM_POINTERUP) {
        return false;
    }

    // Qt en Windows puede invocar nativeEventFilter dos veces por el mismo MSG; deduplicar aquí
    if (msg->message == m_lastMsgId &&
        static_cast<std::uintptr_t>(msg->wParam) == m_lastWParam &&
        static_cast<std::intptr_t>(msg->lParam) == m_lastLParam &&
        msg->time == m_lastMsgTime) {
        return false;
    }
    m_lastMsgId = msg->message;
    m_lastWParam = static_cast<std::uintptr_t>(msg->wParam);
    m_lastLParam = static_cast<std::intptr_t>(msg->lParam);
    m_lastMsgTime = msg->time;

    const UINT32 ptrId = GET_POINTERID_WPARAM(msg->wParam);
    POINTER_INPUT_TYPE ptrType = PT_POINTER;
    if (!GetPointerType(ptrId, &ptrType) || ptrType != PT_PEN) {
        return false;
    }

    const std::int64_t rxUs = nowUs();
    const qreal dpr = win->effectiveDevicePixelRatio() > 0.0 ? win->effectiveDevicePixelRatio() : 1.0;

    std::vector<POINTER_PEN_INFO> samples;
    UINT32 historyCount = 0;
    GetPointerPenInfoHistory(ptrId, &historyCount, nullptr);
    if (historyCount > 0) {
        samples.resize(historyCount);
        if (!GetPointerPenInfoHistory(ptrId, &historyCount, samples.data())) {
            samples.clear();
        }
    }
    if (samples.empty()) {
        POINTER_PEN_INFO single{};
        if (!GetPointerPenInfo(ptrId, &single)) {
            return false;
        }
        samples.push_back(single);
    }

    auto mapToItem = [&](const POINT& screenPt) -> QPointF {
        POINT clientPt = screenPt;
        ScreenToClient(msg->hwnd, &clientPt);
        const QPointF winLogical(static_cast<qreal>(clientPt.x) / dpr,
                                 static_cast<qreal>(clientPt.y) / dpr);
        return m_canvasItem->mapFromScene(winLogical);
    };

    if (msg->message == WM_POINTERDOWN) {
        const auto& oldest = samples.back();
        const QPointF itemPos = mapToItem(oldest.pointerInfo.ptPixelLocation);
        if (!m_canvasItem->isVisible() || !m_canvasItem->contains(itemPos)) {
            m_capturingStroke = false;
            return false; // Permitir clics en barra superior QML con el lápiz
        }
        m_capturingStroke = true;
        m_activePointerId = ptrId;
        m_hasSeenPen = true;
        m_status = QStringLiteral("Win32 WM_POINTER activo (400 Hz historia)");
    } else if (!m_capturingStroke || ptrId != m_activePointerId) {
        return false;
    }

    // GetPointerPenInfoHistory devuelve del más reciente [0] al más antiguo [N-1]
    const int n = static_cast<int>(samples.size());
    for (int i = n - 1; i >= 0; --i) {
        const auto& info = samples[static_cast<std::size_t>(i)];
        const QPointF itemPos = mapToItem(info.pointerInfo.ptPixelLocation);

        const bool inContact = (info.pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT) != 0;
        const bool isCanceled = (info.pointerInfo.pointerFlags & POINTER_FLAG_CANCELED) != 0;

        InputPhase phase = InputPhase::Move;
        if (msg->message == WM_POINTERDOWN && i == n - 1) {
            phase = InputPhase::Down;
        } else if (msg->message == WM_POINTERUP && i == 0) {
            phase = InputPhase::Up;
        } else if (!inContact || isCanceled) {
            phase = InputPhase::Up;
        }

        RawInputSample raw{};
        raw.source = InputSource::Win32_WM_POINTER_History;
        raw.phase = phase;
        raw.x = itemPos.x();
        raw.y = itemPos.y();
        raw.eventTimestampUs = static_cast<std::int64_t>(info.pointerInfo.dwTime) * 1000LL;
        raw.receivedTimestampUs = rxUs;
        raw.isHistorical = (i > 0);

        if (info.penMask & PEN_MASK_PRESSURE) {
            raw.caps.hasPressure = true;
            raw.pressure = static_cast<double>(info.pressure) / 1024.0;
        }
        if (info.penMask & PEN_MASK_TILT_X) {
            raw.caps.hasTiltX = true;
            raw.tiltXDeg = static_cast<double>(info.tiltX);
        }
        if (info.penMask & PEN_MASK_TILT_Y) {
            raw.caps.hasTiltY = true;
            raw.tiltYDeg = static_cast<double>(info.tiltY);
        }
        if (info.penMask & PEN_MASK_ROTATION) {
            raw.caps.hasTwist = true;
            raw.twistDeg = static_cast<double>(info.rotation);
        }

        m_callback(raw);

        if (phase == InputPhase::Up) {
            m_capturingStroke = false;
            break;
        }
    }

    if (msg->message == WM_POINTERUP) {
        m_capturingStroke = false;
    }

    return false;
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
    return false;
#endif
}

} // namespace p3
