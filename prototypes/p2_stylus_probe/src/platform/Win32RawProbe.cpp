#include "Win32RawProbe.hpp"

#include <chrono>
#include <cmath>
#include <cstring>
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

// Definiciones mínimas estándar de Wintab 1.4 para carga dinámica sin SDK propietario
using WTPKT = DWORD;
using FIX32 = DWORD;
using HCTX = HANDLE;

constexpr UINT kWT_PACKET = 0x7FF0;
constexpr UINT kWTI_DEFSYSCTX = 4;
constexpr UINT kWTI_DEVICES = 100;
constexpr UINT kDVC_NAME = 1;
constexpr UINT kDVC_PKTRATE = 12;
constexpr UINT kDVC_NPRESSURE = 15;
constexpr UINT kDVC_TPRESSURE = 16;
constexpr UINT kDVC_ORIENTATION = 17;
constexpr UINT kDVC_ROTATION = 18;

constexpr DWORD kPK_CONTEXT = 0x0001;
constexpr DWORD kPK_STATUS = 0x0002;
constexpr DWORD kPK_TIME = 0x0004;
constexpr DWORD kPK_CHANGED = 0x0008;
constexpr DWORD kPK_SERIAL_NUMBER = 0x0010;
constexpr DWORD kPK_CURSOR = 0x0020;
constexpr DWORD kPK_BUTTONS = 0x0040;
constexpr DWORD kPK_X = 0x0080;
constexpr DWORD kPK_Y = 0x0100;
constexpr DWORD kPK_Z = 0x0200;
constexpr DWORD kPK_NORMAL_PRESSURE = 0x0400;
constexpr DWORD kPK_TANGENT_PRESSURE = 0x0800;
constexpr DWORD kPK_ORIENTATION = 0x1000;
constexpr DWORD kPK_ROTATION = 0x2000;

constexpr UINT kCXO_SYSTEM = 0x0001;
constexpr UINT kCXO_MESSAGES = 0x0004;

struct WtAxis {
    LONG axMin;
    LONG axMax;
    UINT axUnits;
    FIX32 axResolution;
};

struct WtOrientation {
    int orAzimuth;
    int orAltitude;
    int orTwist;
};

struct WtLogContextA {
    char lcName[40];
    UINT lcOptions;
    UINT lcStatus;
    UINT lcLocks;
    UINT lcMsgBase;
    UINT lcDevice;
    UINT lcPktRate;
    WTPKT lcPktData;
    WTPKT lcPktMode;
    WTPKT lcMoveMask;
    DWORD lcBtnDnMask;
    DWORD lcBtnUpMask;
    LONG lcInOrgX;
    LONG lcInOrgY;
    LONG lcInOrgZ;
    LONG lcInExtX;
    LONG lcInExtY;
    LONG lcInExtZ;
    LONG lcOutOrgX;
    LONG lcOutOrgY;
    LONG lcOutOrgZ;
    LONG lcOutExtX;
    LONG lcOutExtY;
    LONG lcOutExtZ;
    FIX32 lcSensX;
    FIX32 lcSensY;
    FIX32 lcSensZ;
    BOOL lcSysMode;
    int lcSysOrgX;
    int lcSysOrgY;
    int lcSysExtX;
    int lcSysExtY;
    FIX32 lcSysSensX;
    FIX32 lcSysSensY;
};

// Paquete Wintab con los campos solicitados en lcPktData en orden exacto de bits PK_*
struct WtProbePacket {
    DWORD pkTime;
    UINT pkCursor;
    DWORD pkButtons;
    LONG pkX;
    LONG pkY;
    UINT pkNormalPressure;
    UINT pkTangentPressure;
    WtOrientation pkOrientation;
    UINT pkRotation;
};

using WTInfoAFn = UINT(WINAPI*)(UINT, UINT, LPVOID);
using WTOpenAFn = HCTX(WINAPI*)(HWND, WtLogContextA*, BOOL);
using WTCloseFn = BOOL(WINAPI*)(HCTX);
using WTPacketFn = BOOL(WINAPI*)(HCTX, UINT, LPVOID);

} // namespace
#endif

namespace p2 {

struct Win32RawProbe::Impl {
#ifdef _WIN32
    HMODULE wintabDll = nullptr;
    WTInfoAFn wtInfo = nullptr;
    WTOpenAFn wtOpen = nullptr;
    WTCloseFn wtClose = nullptr;
    WTPacketFn wtPacket = nullptr;
    HCTX wtCtx = nullptr;
    WtAxis pressureAxis{};
    WtAxis tangPressureAxis{};
    WtAxis orientAxes[3]{};
    WtAxis rotAxis{};
    bool hasWtPressure = false;
    bool hasWtTangPressure = false;
    bool hasWtOrient = false;
    bool hasWtTwist = false;
    std::string wtDeviceName = "WintabDevice";
#endif
};

Win32RawProbe::Win32RawProbe(InputSessionLogger* logger, QObject* parent)
    : QObject(parent), m_impl(std::make_unique<Impl>()), m_logger(logger) {}

Win32RawProbe::~Win32RawProbe() {
#ifdef _WIN32
    if (m_impl->wtCtx && m_impl->wtClose) {
        m_impl->wtClose(m_impl->wtCtx);
        m_impl->wtCtx = nullptr;
    }
    if (m_impl->wintabDll) {
        FreeLibrary(m_impl->wintabDll);
        m_impl->wintabDll = nullptr;
    }
#endif
}

bool Win32RawProbe::initForWindow(quintptr hwndValue, bool enableWintabProbe) {
#ifndef _WIN32
    Q_UNUSED(hwndValue);
    Q_UNUSED(enableWintabProbe);
    m_summary = QStringLiteral("No es Windows: sonda Win32 deshabilitada");
    return false;
#else
    if (!enableWintabProbe) {
        m_summary = QStringLiteral("WM_POINTER activo (Wintab probe no solicitado)");
        return true;
    }

    m_impl->wintabDll = LoadLibraryW(L"Wintab32.dll");
    if (!m_impl->wintabDll) {
        m_wintabLoaded = false;
        m_summary = QStringLiteral("Wintab32.dll no encontrada en el sistema");
        return false;
    }

    m_wintabLoaded = true;
    m_impl->wtInfo = reinterpret_cast<WTInfoAFn>(GetProcAddress(m_impl->wintabDll, "WTInfoA"));
    m_impl->wtOpen = reinterpret_cast<WTOpenAFn>(GetProcAddress(m_impl->wintabDll, "WTOpenA"));
    m_impl->wtClose = reinterpret_cast<WTCloseFn>(GetProcAddress(m_impl->wintabDll, "WTClose"));
    m_impl->wtPacket = reinterpret_cast<WTPacketFn>(GetProcAddress(m_impl->wintabDll, "WTPacket"));

    if (!m_impl->wtInfo || !m_impl->wtOpen || !m_impl->wtClose || !m_impl->wtPacket) {
        m_summary = QStringLiteral("Wintab32.dll incompleta (faltan símbolos WT*)");
        return false;
    }

    const UINT ctxSize = m_impl->wtInfo(kWTI_DEFSYSCTX, 0, nullptr);
    if (ctxSize == 0 || ctxSize > sizeof(WtLogContextA)) {
        m_summary = QStringLiteral("Wintab32.dll: no hay tableta/contexto activo (%1 bytes)").arg(ctxSize);
        return false;
    }

    char nameBuf[128] = {};
    if (m_impl->wtInfo(kWTI_DEVICES, kDVC_NAME, nameBuf) > 0) {
        m_impl->wtDeviceName = nameBuf;
    }
    UINT pktRate = 0;
    m_impl->wtInfo(kWTI_DEVICES, kDVC_PKTRATE, &pktRate);
    m_impl->hasWtPressure = (m_impl->wtInfo(kWTI_DEVICES, kDVC_NPRESSURE, &m_impl->pressureAxis) > 0);
    m_impl->hasWtTangPressure = (m_impl->wtInfo(kWTI_DEVICES, kDVC_TPRESSURE, &m_impl->tangPressureAxis) > 0);
    m_impl->hasWtOrient = (m_impl->wtInfo(kWTI_DEVICES, kDVC_ORIENTATION, m_impl->orientAxes) > 0);
    m_impl->hasWtTwist = (m_impl->wtInfo(kWTI_DEVICES, kDVC_ROTATION, &m_impl->rotAxis) > 0);

    WtLogContextA lc{};
    m_impl->wtInfo(kWTI_DEFSYSCTX, 0, &lc);
    lc.lcOptions |= kCXO_MESSAGES | kCXO_SYSTEM;
    lc.lcMsgBase = kWT_PACKET;
    lc.lcPktData = kPK_TIME | kPK_CURSOR | kPK_BUTTONS | kPK_X | kPK_Y |
                   kPK_NORMAL_PRESSURE | kPK_TANGENT_PRESSURE |
                   kPK_ORIENTATION | kPK_ROTATION;
    lc.lcPktMode = 0; // Absoluto
    lc.lcMoveMask = lc.lcPktData;
    lc.lcBtnDnMask = lc.lcBtnUpMask = ~0u;

    m_impl->wtCtx = m_impl->wtOpen(reinterpret_cast<HWND>(hwndValue), &lc, TRUE);
    m_wintabContextOpen = (m_impl->wtCtx != nullptr);

    m_summary = QStringLiteral("Wintab=%1 (%2) | PktRate=%3 Hz | Pres=%4 | Orient=%5 | Twist=%6")
        .arg(m_wintabContextOpen ? QStringLiteral("ABIERTO") : QStringLiteral("FALLO"))
        .arg(QString::fromStdString(m_impl->wtDeviceName))
        .arg(pktRate)
        .arg(m_impl->hasWtPressure ? QStringLiteral("Sí") : QStringLiteral("No"))
        .arg(m_impl->hasWtOrient ? QStringLiteral("Sí") : QStringLiteral("No"))
        .arg(m_impl->hasWtTwist ? QStringLiteral("Sí") : QStringLiteral("No"));

    return m_wintabContextOpen;
#endif
}

bool Win32RawProbe::nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) {
    Q_UNUSED(result);
#ifdef _WIN32
    if (!m_logger || eventType != "windows_generic_MSG" || !message) {
        return false;
    }

    MSG* msg = static_cast<MSG*>(message);
    const std::int64_t rxUs = nowUs();

    if (msg->message == WM_POINTERDOWN || msg->message == WM_POINTERUPDATE || msg->message == WM_POINTERUP) {
        const UINT32 ptrId = GET_POINTERID_WPARAM(msg->wParam);
        POINTER_INPUT_TYPE ptrType = PT_POINTER;
        if (GetPointerType(ptrId, &ptrType) && ptrType == PT_PEN) {
            UINT32 historyCount = 0;
            GetPointerPenInfoHistory(ptrId, &historyCount, nullptr);
            if (historyCount == 0) {
                POINTER_PEN_INFO info{};
                if (GetPointerPenInfo(ptrId, &info)) {
                    RawInputSample s{};
                    s.route = InputRoute::Win32_Raw_WM_POINTER;
                    s.testTag = m_testTag;
                    s.deviceId = reinterpret_cast<std::uint64_t>(info.pointerInfo.sourceDevice);
                    s.deviceName = "Win32_WM_POINTER";
                    s.tool = (info.penFlags & PEN_FLAG_ERASER) ? ToolType::Eraser : ToolType::Stylus;
                    s.kind = (msg->message == WM_POINTERDOWN) ? EventKind::Down
                           : (msg->message == WM_POINTERUP) ? EventKind::Up
                           : ((info.pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT) ? EventKind::Move : EventKind::HoverMove);
                    s.x = static_cast<double>(info.pointerInfo.ptPixelLocation.x);
                    s.y = static_cast<double>(info.pointerInfo.ptPixelLocation.y);
                    if (info.penMask & PEN_MASK_PRESSURE) {
                        s.caps.hasPressure = true;
                        s.pressure = static_cast<double>(info.pressure) / 1024.0;
                    }
                    if (info.penMask & PEN_MASK_TILT_X) {
                        s.caps.hasTiltX = true;
                        s.tiltXDeg = static_cast<double>(info.tiltX);
                    }
                    if (info.penMask & PEN_MASK_TILT_Y) {
                        s.caps.hasTiltY = true;
                        s.tiltYDeg = static_cast<double>(info.tiltY);
                    }
                    if (info.penMask & PEN_MASK_ROTATION) {
                        s.caps.hasTwist = true;
                        s.twistDeg = static_cast<double>(info.rotation);
                    }
                    s.caps.hasHoverDistance = true;
                    s.caps.hasButtons = true;
                    if (info.penFlags & PEN_FLAG_BARREL) s.buttonsMask |= 1u;
                    if (info.penFlags & PEN_FLAG_INVERTED) s.buttonsMask |= 2u;
                    s.eventTimestampUs = static_cast<std::int64_t>(info.pointerInfo.dwTime) * 1000LL;
                    s.receivedTimestampUs = rxUs;
                    s.processedTimestampUs = nowUs();
                    m_logger->append(std::move(s));
                }
            } else {
                std::vector<POINTER_PEN_INFO> hist(historyCount);
                if (GetPointerPenInfoHistory(ptrId, &historyCount, hist.data())) {
                    // GetPointerPenInfoHistory devuelve del más reciente al más antiguo
                    for (int i = static_cast<int>(historyCount) - 1; i >= 0; --i) {
                        const auto& info = hist[static_cast<std::size_t>(i)];
                        RawInputSample s{};
                        s.route = InputRoute::Win32_Raw_WM_POINTER;
                        s.testTag = m_testTag;
                        s.deviceId = reinterpret_cast<std::uint64_t>(info.pointerInfo.sourceDevice);
                        s.deviceName = "Win32_WM_POINTER";
                        s.tool = (info.penFlags & PEN_FLAG_ERASER) ? ToolType::Eraser : ToolType::Stylus;
                        s.kind = (msg->message == WM_POINTERDOWN && i == static_cast<int>(historyCount) - 1) ? EventKind::Down
                               : (msg->message == WM_POINTERUP && i == 0) ? EventKind::Up
                               : ((info.pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT) ? EventKind::Move : EventKind::HoverMove);
                        s.x = static_cast<double>(info.pointerInfo.ptPixelLocation.x);
                        s.y = static_cast<double>(info.pointerInfo.ptPixelLocation.y);
                        if (info.penMask & PEN_MASK_PRESSURE) {
                            s.caps.hasPressure = true;
                            s.pressure = static_cast<double>(info.pressure) / 1024.0;
                        }
                        if (info.penMask & PEN_MASK_TILT_X) {
                            s.caps.hasTiltX = true;
                            s.tiltXDeg = static_cast<double>(info.tiltX);
                        }
                        if (info.penMask & PEN_MASK_TILT_Y) {
                            s.caps.hasTiltY = true;
                            s.tiltYDeg = static_cast<double>(info.tiltY);
                        }
                        if (info.penMask & PEN_MASK_ROTATION) {
                            s.caps.hasTwist = true;
                            s.twistDeg = static_cast<double>(info.rotation);
                        }
                        s.caps.hasButtons = true;
                        if (info.penFlags & PEN_FLAG_BARREL) s.buttonsMask |= 1u;
                        if (info.penFlags & PEN_FLAG_INVERTED) s.buttonsMask |= 2u;
                        s.isHistorical = (i > 0);
                        s.coalescedCount = historyCount;
                        s.eventTimestampUs = static_cast<std::int64_t>(info.pointerInfo.dwTime) * 1000LL;
                        s.receivedTimestampUs = rxUs;
                        s.processedTimestampUs = nowUs();
                        m_logger->append(std::move(s));
                    }
                }
            }
        }
    } else if (m_wintabContextOpen && msg->message == kWT_PACKET && m_impl->wtPacket) {
        WtProbePacket pkt{};
        if (m_impl->wtPacket(reinterpret_cast<HCTX>(msg->lParam), static_cast<UINT>(msg->wParam), &pkt)) {
            RawInputSample s{};
            s.route = InputRoute::Win32_Raw_Wintab;
            s.testTag = m_testTag;
            s.deviceName = m_impl->wtDeviceName;
            s.tool = (pkt.pkCursor == 2) ? ToolType::Eraser : ToolType::Stylus;
            s.x = static_cast<double>(pkt.pkX);
            s.y = static_cast<double>(pkt.pkY);
            s.buttonsMask = pkt.pkButtons;
            s.caps.hasButtons = true;

            if (m_impl->hasWtPressure && m_impl->pressureAxis.axMax > m_impl->pressureAxis.axMin) {
                s.caps.hasPressure = true;
                s.pressure = static_cast<double>(static_cast<LONG>(pkt.pkNormalPressure) - m_impl->pressureAxis.axMin) /
                             static_cast<double>(m_impl->pressureAxis.axMax - m_impl->pressureAxis.axMin);
                s.kind = (*s.pressure > 0.0) ? EventKind::Move : EventKind::HoverMove;
            } else {
                s.kind = EventKind::Move;
            }

            if (m_impl->hasWtTangPressure && m_impl->tangPressureAxis.axMax > m_impl->tangPressureAxis.axMin) {
                s.caps.hasTangentialPressure = true;
                s.tangentialPressure = static_cast<double>(static_cast<LONG>(pkt.pkTangentPressure) - m_impl->tangPressureAxis.axMin) /
                                       static_cast<double>(m_impl->tangPressureAxis.axMax - m_impl->tangPressureAxis.axMin);
            }

            if (m_impl->hasWtOrient) {
                s.caps.hasAzimuth = true;
                s.caps.hasTiltX = true;
                s.caps.hasTiltY = true;
                const double azScale = (m_impl->orientAxes[0].axMax > 0) ? (360.0 / m_impl->orientAxes[0].axMax) : 0.1;
                const double altScale = (m_impl->orientAxes[1].axMax > 0) ? (90.0 / m_impl->orientAxes[1].axMax) : 0.1;
                const double azDeg = static_cast<double>(pkt.pkOrientation.orAzimuth) * azScale;
                const double altDeg = static_cast<double>(pkt.pkOrientation.orAltitude) * altScale;
                const double tiltMag = 90.0 - std::abs(altDeg);
                const double azRad = azDeg * 3.14159265358979323846 / 180.0;
                s.azimuthDeg = azDeg;
                s.tiltXDeg = tiltMag * std::sin(azRad);
                s.tiltYDeg = tiltMag * std::cos(azRad);
            }

            if (m_impl->hasWtTwist && m_impl->rotAxis.axMax > m_impl->rotAxis.axMin) {
                s.caps.hasTwist = true;
                s.twistDeg = static_cast<double>(pkt.pkRotation - m_impl->rotAxis.axMin) * 360.0 /
                             static_cast<double>(m_impl->rotAxis.axMax - m_impl->rotAxis.axMin);
            }

            s.eventTimestampUs = static_cast<std::int64_t>(pkt.pkTime) * 1000LL;
            s.receivedTimestampUs = rxUs;
            s.processedTimestampUs = nowUs();
            m_logger->append(std::move(s));
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
#endif
    return false; // Nunca bloquear flujo normal hacia Qt
}

} // namespace p2
