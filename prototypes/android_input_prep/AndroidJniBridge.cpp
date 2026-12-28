// ESTRUCTURA PREPARATORIA — NO COMPILADA CON ANDROID NDK NI VALIDADA EN DISPOSITIVO REAL.
// Puente JNI que convierte las muestras de AndroidStylusCaptureView en RawInputSample (C++20 puro).

#include "../p2_stylus_probe/src/core/InputSessionLogger.hpp"
#include "../p2_stylus_probe/src/core/RawInputSample.hpp"

#include <chrono>
#include <cmath>

#ifdef __ANDROID__
#include <jni.h>

namespace {

p2::InputSessionLogger* g_androidLogger = nullptr;

std::int64_t nowUs() noexcept {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

namespace p2::android_prep {

void setLogger(p2::InputSessionLogger* logger) {
    g_androidLogger = logger;
}

} // namespace p2::android_prep

extern "C" JNIEXPORT void JNICALL
Java_com_provisional_stylusprobe_AndroidStylusCaptureView_nativeOnStylusSample(
    JNIEnv* /*env*/,
    jobject /*thiz*/,
    jint action,
    jint toolType,
    jint deviceId,
    jlong eventTimeNs,
    jfloat x,
    jfloat y,
    jboolean hasPressure,
    jfloat pressure,
    jboolean hasTilt,
    jfloat tiltRad,
    jboolean hasOrientation,
    jfloat orientationRad,
    jboolean hasHoverDist,
    jfloat hoverDistance,
    jint buttonState,
    jboolean isHistorical,
    jint coalescedCount) {

    if (!g_androidLogger) {
        return;
    }

    p2::RawInputSample s{};
    s.route = p2::InputRoute::Android_JNI_MotionEvent;
    s.deviceId = static_cast<std::uint64_t>(deviceId);
    s.deviceName = "Android_MotionEvent_JNI";
    s.x = static_cast<double>(x);
    s.y = static_cast<double>(y);
    s.isHistorical = (isHistorical == JNI_TRUE);
    s.coalescedCount = static_cast<std::uint32_t>(coalescedCount);
    s.buttonsMask = static_cast<std::uint32_t>(buttonState);
    s.eventTimestampUs = static_cast<std::int64_t>(eventTimeNs / 1000LL);
    s.receivedTimestampUs = nowUs();

    // TOOL_TYPE_STYLUS = 2, TOOL_TYPE_ERASER = 4 en android.view.MotionEvent
    s.tool = (toolType == 4) ? p2::ToolType::Eraser
           : (toolType == 2) ? p2::ToolType::Stylus
           : p2::ToolType::Unknown;

    // ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MOVE = 2, ACTION_HOVER_MOVE = 7, ACTION_HOVER_ENTER = 9, ACTION_HOVER_EXIT = 10
    switch (action) {
        case 0: s.kind = p2::EventKind::Down; break;
        case 1: s.kind = p2::EventKind::Up; break;
        case 2: s.kind = p2::EventKind::Move; break;
        case 7: s.kind = p2::EventKind::HoverMove; break;
        case 9: s.kind = p2::EventKind::HoverEnter; break;
        case 10: s.kind = p2::EventKind::HoverExit; break;
        default: s.kind = p2::EventKind::Unknown; break;
    }

    if (hasPressure == JNI_TRUE) {
        s.caps.hasPressure = true;
        s.pressure = static_cast<double>(pressure);
    }
    if (hasTilt == JNI_TRUE && hasOrientation == JNI_TRUE) {
        constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;
        const double tiltDeg = static_cast<double>(tiltRad) * kRadToDeg;
        const double orientDeg = static_cast<double>(orientationRad) * kRadToDeg;
        s.caps.hasTiltX = true;
        s.caps.hasTiltY = true;
        s.caps.hasAzimuth = true;
        s.azimuthDeg = (orientDeg < 0.0) ? (orientDeg + 360.0) : orientDeg;
        s.tiltXDeg = tiltDeg * std::sin(static_cast<double>(orientationRad));
        s.tiltYDeg = -tiltDeg * std::cos(static_cast<double>(orientationRad));
    }
    if (hasHoverDist == JNI_TRUE) {
        s.caps.hasHoverDistance = true;
        s.hoverDistance = static_cast<double>(hoverDistance);
    }
    s.caps.hasButtons = true;
    s.processedTimestampUs = nowUs();

    g_androidLogger->append(std::move(s));
}
#endif
