#include "CanvasViewportItem.hpp"
#include "BrushPreviewItem.hpp"
#include "../brush/BrushImporter.hpp"
#include "../io/ImageExchange.hpp"
#include "../platform/NativeFileDialogs.hpp"
#include "../platform/SystemMemoryProbe.hpp"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QMouseEvent>
#include <QPoint>
#include <QQuickWindow>
#include <QSGRenderNode>
#include <QStandardPaths>
#include <QStringList>
#include <QTabletEvent>
#include <QUrl>
#include <QVariantMap>
#include <QWheelEvent>

#if __has_include(<rhi/qshader.h>)
#include <rhi/qshader.h>
#elif __has_include(<QtShaderTools/qshader.h>)
#include <QtShaderTools/qshader.h>
#else
#include <QShader>
#endif

#include <rhi/qrhi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>

namespace studio {

namespace {

constexpr double kPi = 3.14159265358979323846;

std::int64_t nowUs() noexcept {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

QShader loadQsbShader(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QShader::fromSerialized(f.readAll());
}

struct CanvasVertex {
    float x;
    float y;
    float u;
    float v;
};

struct CanvasUniforms {
    float mvp[16];
    float cam[16];
    float params[4];
};

struct QueuedSubUpload {
    int col = 0;
    int row = 0;
    DirtyRect region{};
    QByteArray pixels;
};

QVariantMap exchangeReportToVariantMap(const ExchangeReport& rep) {
    QVariantMap m;
    m.insert(QStringLiteral("success"), rep.success);
    m.insert(QStringLiteral("format"), QString::fromStdString(rep.format));
    m.insert(QStringLiteral("filePath"), QString::fromStdString(rep.filePath));
    m.insert(QStringLiteral("widthPx"), rep.widthPx);
    m.insert(QStringLiteral("heightPx"), rep.heightPx);
    m.insert(QStringLiteral("layerCount"), rep.layerCount);
    m.insert(QStringLiteral("errorMessage"), QString::fromStdString(rep.errorMessage));

    QVariantList preserved, approx, unsupported;
    for (const auto& s : rep.preservedNotes) preserved.push_back(QString::fromStdString(s));
    for (const auto& s : rep.approximatedNotes) approx.push_back(QString::fromStdString(s));
    for (const auto& s : rep.unsupportedNotes) unsupported.push_back(QString::fromStdString(s));
    m.insert(QStringLiteral("preserved"), preserved);
    m.insert(QStringLiteral("approximated"), approx);
    m.insert(QStringLiteral("unsupported"), unsupported);
    return m;
}

QVariantMap brushReportToVariantMap(const PresetCompatibilityReport& rep) {
    QVariantMap m;
    m.insert(QStringLiteral("success"), rep.success);
    m.insert(QStringLiteral("format"), QStringLiteral("%1 (%2)")
                                           .arg(QString::fromStdString(rep.presetName))
                                           .arg(QString::fromStdString(rep.sourceFormat)));
    m.insert(QStringLiteral("errorMessage"), QString::fromStdString(rep.errorMessage));

    QVariantList preserved, approx, unsupported;
    for (const auto& s : rep.conservedParams) preserved.push_back(QString::fromStdString(s));
    for (const auto& s : rep.approximatedParams) approx.push_back(QString::fromStdString(s));
    for (const auto& s : rep.unsupportedParams) unsupported.push_back(QString::fromStdString(s));
    for (const auto& s : rep.missingInputAxes) unsupported.push_back(QStringLiteral("Eje hardware ausente: %1").arg(QString::fromStdString(s)));
    m.insert(QStringLiteral("preserved"), preserved);
    m.insert(QStringLiteral("approximated"), approx);
    m.insert(QStringLiteral("unsupported"), unsupported);
    return m;
}

QByteArray encodeAlphaToBase64(const std::vector<float>& alpha) {
    if (alpha.empty()) return {};
    QByteArray raw(static_cast<qsizetype>(alpha.size()), Qt::Uninitialized);
    for (std::size_t i = 0; i < alpha.size(); ++i) {
        raw[static_cast<qsizetype>(i)] = static_cast<char>(
            std::clamp(static_cast<int>(std::lround(alpha[i] * 255.0f)), 0, 255));
    }
    return raw.toBase64();
}

void decodeAlphaFromBase64(const QString& b64, int expectedCount, std::vector<float>& outAlpha) {
    outAlpha.clear();
    if (b64.isEmpty() || expectedCount <= 0) return;
    const QByteArray raw = QByteArray::fromBase64(b64.toLatin1());
    if (raw.size() < expectedCount) return;
    outAlpha.resize(static_cast<std::size_t>(expectedCount));
    for (int i = 0; i < expectedCount; ++i) {
        outAlpha[static_cast<std::size_t>(i)] =
            static_cast<float>(static_cast<unsigned char>(raw[i])) / 255.0f;
    }
}

QJsonObject curveToJson(const ResponseCurve& c) {
    QJsonObject o;
    o.insert(QStringLiteral("enabled"), c.enabled);
    o.insert(QStringLiteral("minIn"), c.minIn);
    o.insert(QStringLiteral("maxIn"), c.maxIn);
    o.insert(QStringLiteral("minOut"), c.minOut);
    o.insert(QStringLiteral("maxOut"), c.maxOut);
    o.insert(QStringLiteral("gamma"), c.gamma);
    o.insert(QStringLiteral("invert"), c.invert);
    o.insert(QStringLiteral("pointCount"), c.pointCount);
    QJsonArray px, py;
    const int n = std::clamp(c.pointCount, 0, 8);
    for (int i = 0; i < n; ++i) {
        px.append(c.ptsX[i]);
        py.append(c.ptsY[i]);
    }
    o.insert(QStringLiteral("ptsX"), px);
    o.insert(QStringLiteral("ptsY"), py);
    return o;
}

void curveFromJson(const QJsonObject& o, ResponseCurve& c) {
    if (o.isEmpty()) return;
    c.enabled = o.value(QStringLiteral("enabled")).toBool(c.enabled);
    c.minIn = o.value(QStringLiteral("minIn")).toDouble(c.minIn);
    c.maxIn = o.value(QStringLiteral("maxIn")).toDouble(c.maxIn);
    c.minOut = o.value(QStringLiteral("minOut")).toDouble(c.minOut);
    c.maxOut = o.value(QStringLiteral("maxOut")).toDouble(c.maxOut);
    c.gamma = o.value(QStringLiteral("gamma")).toDouble(c.gamma);
    c.invert = o.value(QStringLiteral("invert")).toBool(c.invert);
    c.pointCount = std::clamp(o.value(QStringLiteral("pointCount")).toInt(0), 0, 8);
    const QJsonArray px = o.value(QStringLiteral("ptsX")).toArray();
    const QJsonArray py = o.value(QStringLiteral("ptsY")).toArray();
    for (int i = 0; i < c.pointCount && i < px.size() && i < py.size(); ++i) {
        c.ptsX[i] = px[i].toDouble(0.0);
        c.ptsY[i] = py[i].toDouble(0.0);
    }
}

QJsonObject dynamicBindingToJson(const DynamicBinding& b) {
    QJsonObject o;
    o.insert(QStringLiteral("enabled"), b.enabled);
    o.insert(QStringLiteral("sensor"), static_cast<int>(b.sensor));
    o.insert(QStringLiteral("target"), static_cast<int>(b.target));
    o.insert(QStringLiteral("combine"), static_cast<int>(b.combine));
    o.insert(QStringLiteral("strength"), b.strength);
    o.insert(QStringLiteral("unavailableFallback"), b.unavailableFallback);
    o.insert(QStringLiteral("fallbackValue"), b.fallbackValue);
    if (!b.sourceTag.empty()) {
        o.insert(QStringLiteral("sourceTag"), QString::fromStdString(b.sourceTag));
    }
    QJsonObject c;
    c.insert(QStringLiteral("minIn"), b.curve.minIn);
    c.insert(QStringLiteral("maxIn"), b.curve.maxIn);
    c.insert(QStringLiteral("gamma"), b.curve.gamma);
    c.insert(QStringLiteral("minOut"), b.curve.minOut);
    c.insert(QStringLiteral("maxOut"), b.curve.maxOut);
    c.insert(QStringLiteral("invert"), b.curve.invert);
    c.insert(QStringLiteral("constantValue"), b.curve.constantValue);
    c.insert(QStringLiteral("pointCount"), b.curve.pointCount);
    QJsonArray px, py;
    const int n = std::clamp(b.curve.pointCount, 0, 8);
    for (int i = 0; i < n; ++i) {
        px.append(b.curve.ptsX[i]);
        py.append(b.curve.ptsY[i]);
    }
    c.insert(QStringLiteral("ptsX"), px);
    c.insert(QStringLiteral("ptsY"), py);
    o.insert(QStringLiteral("curve"), c);
    return o;
}

DynamicBinding dynamicBindingFromJson(const QJsonObject& o) {
    DynamicBinding b{};
    b.enabled = o.value(QStringLiteral("enabled")).toBool(true);
    b.sensor = static_cast<DynamicSensor>(std::clamp(o.value(QStringLiteral("sensor")).toInt(0), 0, static_cast<int>(DynamicSensor::Count) - 1));
    b.target = static_cast<DynamicTarget>(std::clamp(o.value(QStringLiteral("target")).toInt(0), 0, static_cast<int>(DynamicTarget::Count) - 1));
    b.combine = static_cast<DynamicCombineOp>(std::clamp(o.value(QStringLiteral("combine")).toInt(0), 0, 5));
    b.strength = o.value(QStringLiteral("strength")).toDouble(1.0);
    b.unavailableFallback = o.value(QStringLiteral("unavailableFallback")).toBool(false);
    b.fallbackValue = o.value(QStringLiteral("fallbackValue")).toDouble(1.0);
    b.sourceTag = o.value(QStringLiteral("sourceTag")).toString().toStdString();
    const QJsonObject c = o.value(QStringLiteral("curve")).toObject();
    if (!c.isEmpty()) {
        b.curve.minIn = c.value(QStringLiteral("minIn")).toDouble(0.0);
        b.curve.maxIn = c.value(QStringLiteral("maxIn")).toDouble(1.0);
        b.curve.gamma = c.value(QStringLiteral("gamma")).toDouble(1.0);
        b.curve.minOut = c.value(QStringLiteral("minOut")).toDouble(0.0);
        b.curve.maxOut = c.value(QStringLiteral("maxOut")).toDouble(1.0);
        b.curve.invert = c.value(QStringLiteral("invert")).toBool(false);
        b.curve.constantValue = c.value(QStringLiteral("constantValue")).toDouble(1.0);
        b.curve.pointCount = std::clamp(c.value(QStringLiteral("pointCount")).toInt(0), 0, 8);
        const QJsonArray px = c.value(QStringLiteral("ptsX")).toArray();
        const QJsonArray py = c.value(QStringLiteral("ptsY")).toArray();
        for (int i = 0; i < b.curve.pointCount && i < px.size() && i < py.size(); ++i) {
            b.curve.ptsX[i] = static_cast<float>(px[i].toDouble(0.0));
            b.curve.ptsY[i] = static_cast<float>(py[i].toDouble(0.0));
        }
    }
    return b;
}

QJsonObject presetToJson(const BrushPreset& p, bool includeOriginalSnapshot = true) {
    QJsonObject o;
    o.insert(QStringLiteral("id"), QString::fromStdString(p.id));
    o.insert(QStringLiteral("schemaVersion"), p.schemaVersion);
    o.insert(QStringLiteral("name"), QString::fromStdString(p.name));
    o.insert(QStringLiteral("category"), QString::fromStdString(p.category));
    o.insert(QStringLiteral("backendType"), QString::fromStdString(p.backendType));
    o.insert(QStringLiteral("family"), static_cast<int>(p.family));
    o.insert(QStringLiteral("baseSizePx"), p.baseSizePx);
    o.insert(QStringLiteral("opacity"), p.opacity);
    o.insert(QStringLiteral("flow"), p.flow);
    o.insert(QStringLiteral("spacingRatio"), p.spacingRatio);
    o.insert(QStringLiteral("hardness"), p.hardness);
    o.insert(QStringLiteral("angleDeg"), p.angleDeg);
    o.insert(QStringLiteral("aspectRatio"), p.aspectRatio);
    o.insert(QStringLiteral("followStrokeDirection"), p.followStrokeDirection);
    o.insert(QStringLiteral("directionSmooth"), p.directionSmooth);
    o.insert(QStringLiteral("isEraser"), p.isEraser);
    o.insert(QStringLiteral("tipKind"), static_cast<int>(p.tipKind));
    if (p.customTipWidth > 0 && p.customTipHeight > 0 &&
        p.customTipAlpha.size() == static_cast<std::size_t>(p.customTipWidth * p.customTipHeight)) {
        o.insert(QStringLiteral("customTipWidth"), p.customTipWidth);
        o.insert(QStringLiteral("customTipHeight"), p.customTipHeight);
        o.insert(QStringLiteral("customTipAlpha"), QString::fromLatin1(encodeAlphaToBase64(p.customTipAlpha)));
    }
    o.insert(QStringLiteral("dualBrushEnabled"), p.dualBrushEnabled);
    o.insert(QStringLiteral("dualBrushMode"), static_cast<int>(p.dualBrushMode));
    o.insert(QStringLiteral("dualTipKind"), static_cast<int>(p.dualTipKind));
    o.insert(QStringLiteral("dualSizeRatio"), p.dualSizeRatio);
    o.insert(QStringLiteral("dualHardness"), p.dualHardness);
    o.insert(QStringLiteral("dualSpacingRatio"), p.dualSpacingRatio);
    o.insert(QStringLiteral("dualScatterRatio"), p.dualScatterRatio);
    o.insert(QStringLiteral("dualAngleDeg"), p.dualAngleDeg);
    o.insert(QStringLiteral("dualAngleJitter"), p.dualAngleJitter);
    o.insert(QStringLiteral("dualAspectRatio"), p.dualAspectRatio);
    o.insert(QStringLiteral("dualFlipX"), p.dualFlipX);
    o.insert(QStringLiteral("dualRandomFlipX"), p.dualRandomFlipX);
    o.insert(QStringLiteral("dualRandomFlipY"), p.dualRandomFlipY);
    o.insert(QStringLiteral("dualBothAxes"), p.dualBothAxes);
    o.insert(QStringLiteral("dualCount"), p.dualCount);
    if (p.dualTipWidth > 0 && p.dualTipHeight > 0 &&
        p.dualTipAlpha.size() == static_cast<std::size_t>(p.dualTipWidth * p.dualTipHeight)) {
        o.insert(QStringLiteral("dualTipWidth"), p.dualTipWidth);
        o.insert(QStringLiteral("dualTipHeight"), p.dualTipHeight);
        o.insert(QStringLiteral("dualTipAlpha"), QString::fromLatin1(encodeAlphaToBase64(p.dualTipAlpha)));
    }
    o.insert(QStringLiteral("hasPaperGrain"), p.hasPaperGrain);
    o.insert(QStringLiteral("canvasAbsorption"), p.canvasAbsorption);
    o.insert(QStringLiteral("grainScale"), p.grainScale);
    o.insert(QStringLiteral("grainStrength"), p.grainStrength);
    o.insert(QStringLiteral("tipGrainStrength"), p.tipGrainStrength);
    o.insert(QStringLiteral("tipGrainScale"), p.tipGrainScale);
    o.insert(QStringLiteral("tipGrainContrast"), p.tipGrainContrast);
    o.insert(QStringLiteral("tipGrainBrightness"), p.tipGrainBrightness);
    o.insert(QStringLiteral("textureBlendMode"), static_cast<int>(p.textureBlendMode));
    o.insert(QStringLiteral("grainMode"), static_cast<int>(p.grainMode));
    o.insert(QStringLiteral("softTexturing"), p.softTexturing);
    o.insert(QStringLiteral("textureDepth"), p.textureDepth);
    o.insert(QStringLiteral("textureMinDepth"), p.textureMinDepth);
    o.insert(QStringLiteral("textureDepthJitter"), p.textureDepthJitter);
    o.insert(QStringLiteral("texturePressureDepth"), p.texturePressureDepth);
    o.insert(QStringLiteral("protectTexture"), p.protectTexture);
    o.insert(QStringLiteral("surfaceDocumentSupport"), static_cast<int>(p.surfaceConfig.documentSupport));
    o.insert(QStringLiteral("surfaceInteractionMode"), static_cast<int>(p.surfaceConfig.interactionMode));
    o.insert(QStringLiteral("supportInfluence"), p.surfaceConfig.supportInfluence);
    if (!p.surfaceConfig.materialId.empty()) {
        o.insert(QStringLiteral("surfaceMaterialId"), QString::fromStdString(p.surfaceConfig.materialId));
    }
    if (p.customGrainWidth > 0 && p.customGrainHeight > 0 &&
        p.customGrainAlpha.size() == static_cast<std::size_t>(p.customGrainWidth * p.customGrainHeight)) {
        o.insert(QStringLiteral("customGrainWidth"), p.customGrainWidth);
        o.insert(QStringLiteral("customGrainHeight"), p.customGrainHeight);
        o.insert(QStringLiteral("customGrainAlpha"), QString::fromLatin1(encodeAlphaToBase64(p.customGrainAlpha)));
    }
    o.insert(QStringLiteral("scatterRatio"), p.scatterRatio);
    o.insert(QStringLiteral("scatterCount"), p.scatterCount);
    o.insert(QStringLiteral("scatterBothAxes"), p.scatterBothAxes);
    o.insert(QStringLiteral("tipFlipX"), p.tipFlipX);
    o.insert(QStringLiteral("tipFlipY"), p.tipFlipY);
    o.insert(QStringLiteral("randomFlipX"), p.randomFlipX);
    o.insert(QStringLiteral("randomFlipY"), p.randomFlipY);
    o.insert(QStringLiteral("minRoundness"), p.minRoundness);
    o.insert(QStringLiteral("roundnessJitter"), p.roundnessJitter);
    o.insert(QStringLiteral("rotationJitter"), p.rotationJitter);
    o.insert(QStringLiteral("sizeJitter"), p.sizeJitter);
    o.insert(QStringLiteral("opacityJitter"), p.opacityJitter);
    o.insert(QStringLiteral("tiltToAspect"), p.tiltToAspect);
    o.insert(QStringLiteral("tiltToAngle"), p.tiltToAngle);
    o.insert(QStringLiteral("smudgeLength"), p.smudgeLength);
    o.insert(QStringLiteral("colorRate"), p.colorRate);
    o.insert(QStringLiteral("wetDilution"), p.wetDilution);
    o.insert(QStringLiteral("pressureToSize"), curveToJson(p.pressureToSize));
    o.insert(QStringLiteral("pressureToOpacity"), curveToJson(p.pressureToOpacity));
    o.insert(QStringLiteral("pressureToFlow"), curveToJson(p.pressureToFlow));
    o.insert(QStringLiteral("tiltToSize"), curveToJson(p.tiltToSize));
    o.insert(QStringLiteral("velocityToSize"), curveToJson(p.velocityToSize));
    o.insert(QStringLiteral("seed"), QString::number(p.seed));
    o.insert(QStringLiteral("hasPresetColor"), p.hasPresetColor);
    o.insert(QStringLiteral("colorR"), static_cast<int>(p.color.r));
    o.insert(QStringLiteral("colorG"), static_cast<int>(p.color.g));
    o.insert(QStringLiteral("colorB"), static_cast<int>(p.color.b));
    o.insert(QStringLiteral("colorA"), static_cast<int>(p.color.a));
    if (!p.provenance.sourceFormat.empty() || !p.provenance.sourceName.empty()) {
        QJsonObject prov;
        prov.insert(QStringLiteral("sourceFormat"), QString::fromStdString(p.provenance.sourceFormat));
        prov.insert(QStringLiteral("sourceName"), QString::fromStdString(p.provenance.sourceName));
        prov.insert(QStringLiteral("sourceUuid"), QString::fromStdString(p.provenance.sourceUuid));
        prov.insert(QStringLiteral("sourceToolClass"), QString::fromStdString(p.provenance.sourceToolClass));
        o.insert(QStringLiteral("provenance"), prov);
    }
    if (!p.dynamicBindings.empty()) {
        QJsonArray bindings;
        for (const auto& b : p.dynamicBindings) {
            bindings.append(dynamicBindingToJson(b));
        }
        o.insert(QStringLiteral("dynamicBindings"), bindings);
    }
    if (includeOriginalSnapshot && p.importedDefaults) {
        o.insert(QStringLiteral("originalPreset"), presetToJson(*p.importedDefaults, false));
    }
    return o;
}

BrushPreset presetFromJson(const QJsonObject& o, bool loadOriginalSnapshot = true) {
    BrushPreset p{};
    p.id = o.value(QStringLiteral("id")).toString().toStdString();
    p.schemaVersion = o.value(QStringLiteral("schemaVersion")).toInt(3);
    p.name = o.value(QStringLiteral("name")).toString(QStringLiteral("Pincel")).toStdString();
    p.category = o.value(QStringLiteral("category")).toString(QStringLiteral("Personalizado")).toStdString();
    p.backendType = o.value(QStringLiteral("backendType")).toString(QStringLiteral("UserSavedV3")).toStdString();
    p.family = static_cast<BrushFamily>(std::clamp(o.value(QStringLiteral("family")).toInt(0), 0, 5));
    p.baseSizePx = std::clamp(o.value(QStringLiteral("baseSizePx")).toDouble(18.0), 1.0, 1000.0);
    p.opacity = std::clamp(o.value(QStringLiteral("opacity")).toDouble(1.0), 0.01, 1.0);
    p.flow = std::clamp(o.value(QStringLiteral("flow")).toDouble(1.0), 0.01, 1.0);
    p.spacingRatio = std::clamp(o.value(QStringLiteral("spacingRatio")).toDouble(0.12), 0.01, 1.5);
    p.hardness = std::clamp(o.value(QStringLiteral("hardness")).toDouble(0.85), 0.0, 1.0);
    p.angleDeg = std::clamp(o.value(QStringLiteral("angleDeg")).toDouble(0.0), -180.0, 180.0);
    p.aspectRatio = std::clamp(o.value(QStringLiteral("aspectRatio")).toDouble(1.0), 0.1, 1.0);
    p.followStrokeDirection = o.value(QStringLiteral("followStrokeDirection")).toBool(false);
    p.directionSmooth = std::clamp(o.value(QStringLiteral("directionSmooth")).toDouble(0.35), 0.0, 0.95);
    p.isEraser = o.value(QStringLiteral("isEraser")).toBool(false);
    p.tipKind = static_cast<TipKind>(std::clamp(o.value(QStringLiteral("tipKind")).toInt(0), 0, 6));
    p.customTipWidth = o.value(QStringLiteral("customTipWidth")).toInt(0);
    p.customTipHeight = o.value(QStringLiteral("customTipHeight")).toInt(0);
    if (p.customTipWidth > 0 && p.customTipHeight > 0 && p.customTipWidth <= 1024 && p.customTipHeight <= 1024) {
        decodeAlphaFromBase64(o.value(QStringLiteral("customTipAlpha")).toString(),
                              p.customTipWidth * p.customTipHeight,
                              p.customTipAlpha);
        if (p.customTipAlpha.empty()) {
            p.customTipWidth = 0;
            p.customTipHeight = 0;
        }
    }
    p.dualBrushEnabled = o.value(QStringLiteral("dualBrushEnabled")).toBool(false);
    p.dualBrushMode = static_cast<DualBrushMode>(std::clamp(o.value(QStringLiteral("dualBrushMode")).toInt(0), 0, 5));
    p.dualTipKind = static_cast<TipKind>(std::clamp(o.value(QStringLiteral("dualTipKind")).toInt(0), 0, 6));
    p.dualSizeRatio = std::clamp(o.value(QStringLiteral("dualSizeRatio")).toDouble(1.0), 0.2, 5.0);
    p.dualHardness = std::clamp(o.value(QStringLiteral("dualHardness")).toDouble(0.25), 0.0, 1.0);
    p.dualSpacingRatio = std::clamp(o.value(QStringLiteral("dualSpacingRatio")).toDouble(0.80), 0.08, 2.0);
    p.dualScatterRatio = std::clamp(o.value(QStringLiteral("dualScatterRatio")).toDouble(0.0), 0.0, 2.0);
    p.dualAngleDeg = std::clamp(o.value(QStringLiteral("dualAngleDeg")).toDouble(0.0), -180.0, 180.0);
    p.dualAngleJitter = std::clamp(o.value(QStringLiteral("dualAngleJitter")).toDouble(0.0), 0.0, 1.0);
    p.dualAspectRatio = std::clamp(o.value(QStringLiteral("dualAspectRatio")).toDouble(1.0), 0.12, 1.0);
    p.dualFlipX = o.value(QStringLiteral("dualFlipX")).toBool(false);
    p.dualRandomFlipX = o.value(QStringLiteral("dualRandomFlipX")).toBool(false);
    p.dualRandomFlipY = o.value(QStringLiteral("dualRandomFlipY")).toBool(false);
    p.dualBothAxes = o.value(QStringLiteral("dualBothAxes")).toBool(true);
    p.dualCount = std::clamp(o.value(QStringLiteral("dualCount")).toInt(1), 1, 6);
    p.dualTipWidth = o.value(QStringLiteral("dualTipWidth")).toInt(0);
    p.dualTipHeight = o.value(QStringLiteral("dualTipHeight")).toInt(0);
    if (p.dualTipWidth > 0 && p.dualTipHeight > 0 && p.dualTipWidth <= 1024 && p.dualTipHeight <= 1024) {
        decodeAlphaFromBase64(o.value(QStringLiteral("dualTipAlpha")).toString(),
                              p.dualTipWidth * p.dualTipHeight,
                              p.dualTipAlpha);
        if (p.dualTipAlpha.empty()) {
            p.dualTipWidth = 0;
            p.dualTipHeight = 0;
        }
    }
    p.hasPaperGrain = o.value(QStringLiteral("hasPaperGrain")).toBool(false);
    p.canvasAbsorption = std::clamp(o.value(QStringLiteral("canvasAbsorption")).toDouble(1.0), 0.0, 1.5);
    p.grainScale = std::clamp(o.value(QStringLiteral("grainScale")).toDouble(1.0), 0.25, 4.0);
    p.grainStrength = std::clamp(o.value(QStringLiteral("grainStrength")).toDouble(0.0), 0.0, 1.5);
    p.tipGrainStrength = std::clamp(o.value(QStringLiteral("tipGrainStrength")).toDouble(0.0), 0.0, 1.0);
    p.tipGrainScale = std::clamp(o.value(QStringLiteral("tipGrainScale")).toDouble(1.0), 0.25, 4.0);
    p.tipGrainContrast = std::clamp(o.value(QStringLiteral("tipGrainContrast")).toDouble(1.0), 0.25, 2.5);
    p.tipGrainBrightness = std::clamp(o.value(QStringLiteral("tipGrainBrightness")).toDouble(0.0), -0.5, 0.5);
    p.textureBlendMode = static_cast<TextureBlendMode>(std::clamp(o.value(QStringLiteral("textureBlendMode")).toInt(static_cast<int>(TextureBlendMode::LinearHeight)), 0, 6));
    p.grainMode = static_cast<GrainMode>(std::clamp(o.value(QStringLiteral("grainMode")).toInt(0), 0, 1));
    p.softTexturing = o.value(QStringLiteral("softTexturing")).toBool(true);
    p.textureDepth = std::clamp(o.value(QStringLiteral("textureDepth")).toDouble(1.0), 0.0, 1.0);
    p.textureMinDepth = std::clamp(o.value(QStringLiteral("textureMinDepth")).toDouble(0.0), 0.0, 1.0);
    p.textureDepthJitter = std::clamp(o.value(QStringLiteral("textureDepthJitter")).toDouble(0.0), 0.0, 1.0);
    p.texturePressureDepth = o.value(QStringLiteral("texturePressureDepth")).toBool(false);
    p.protectTexture = o.value(QStringLiteral("protectTexture")).toBool(false);
    p.surfaceConfig.documentSupport = static_cast<DocumentSupportMode>(std::clamp(o.value(QStringLiteral("surfaceDocumentSupport")).toInt(0), 0, 3));
    p.surfaceConfig.interactionMode = static_cast<SurfaceInteractionMode>(std::clamp(o.value(QStringLiteral("surfaceInteractionMode")).toInt(0), 0, 4));
    p.surfaceConfig.supportInfluence = std::clamp(o.value(QStringLiteral("supportInfluence")).toDouble(1.0), 0.0, 1.5);
    if (o.contains(QStringLiteral("surfaceMaterialId"))) {
        p.surfaceConfig.materialId = o.value(QStringLiteral("surfaceMaterialId")).toString().toStdString();
    }
    p.customGrainWidth = o.value(QStringLiteral("customGrainWidth")).toInt(0);
    p.customGrainHeight = o.value(QStringLiteral("customGrainHeight")).toInt(0);
    if (p.customGrainWidth > 0 && p.customGrainHeight > 0 && p.customGrainWidth <= 1024 && p.customGrainHeight <= 1024) {
        decodeAlphaFromBase64(o.value(QStringLiteral("customGrainAlpha")).toString(),
                              p.customGrainWidth * p.customGrainHeight,
                              p.customGrainAlpha);
        if (p.customGrainAlpha.empty()) {
            p.customGrainWidth = 0;
            p.customGrainHeight = 0;
        }
    }
    p.scatterRatio = std::clamp(o.value(QStringLiteral("scatterRatio")).toDouble(0.0), 0.0, 2.0);
    p.scatterCount = std::clamp(o.value(QStringLiteral("scatterCount")).toInt(1), 1, 8);
    p.scatterBothAxes = o.value(QStringLiteral("scatterBothAxes")).toBool(true);
    p.tipFlipX = o.value(QStringLiteral("tipFlipX")).toBool(false);
    p.tipFlipY = o.value(QStringLiteral("tipFlipY")).toBool(false);
    p.randomFlipX = o.value(QStringLiteral("randomFlipX")).toBool(false);
    p.randomFlipY = o.value(QStringLiteral("randomFlipY")).toBool(false);
    p.minRoundness = std::clamp(o.value(QStringLiteral("minRoundness")).toDouble(0.08), 0.01, 1.0);
    p.roundnessJitter = std::clamp(o.value(QStringLiteral("roundnessJitter")).toDouble(0.0), 0.0, 1.0);
    p.rotationJitter = std::clamp(o.value(QStringLiteral("rotationJitter")).toDouble(0.0), 0.0, 1.0);
    p.sizeJitter = std::clamp(o.value(QStringLiteral("sizeJitter")).toDouble(0.0), 0.0, 1.0);
    p.opacityJitter = std::clamp(o.value(QStringLiteral("opacityJitter")).toDouble(0.0), 0.0, 1.0);
    p.tiltToAspect = std::clamp(o.value(QStringLiteral("tiltToAspect")).toDouble(0.0), 0.0, 1.0);
    p.tiltToAngle = std::clamp(o.value(QStringLiteral("tiltToAngle")).toDouble(0.0), 0.0, 1.0);
    p.smudgeLength = std::clamp(o.value(QStringLiteral("smudgeLength")).toDouble(0.0), 0.0, 1.0);
    p.colorRate = std::clamp(o.value(QStringLiteral("colorRate")).toDouble(1.0), 0.0, 1.0);
    p.wetDilution = std::clamp(o.value(QStringLiteral("wetDilution")).toDouble(0.0), 0.0, 1.0);
    curveFromJson(o.value(QStringLiteral("pressureToSize")).toObject(), p.pressureToSize);
    curveFromJson(o.value(QStringLiteral("pressureToOpacity")).toObject(), p.pressureToOpacity);
    curveFromJson(o.value(QStringLiteral("pressureToFlow")).toObject(), p.pressureToFlow);
    if (o.contains(QStringLiteral("tiltToSize"))) {
        curveFromJson(o.value(QStringLiteral("tiltToSize")).toObject(), p.tiltToSize);
    }
    if (o.contains(QStringLiteral("velocityToSize"))) {
        curveFromJson(o.value(QStringLiteral("velocityToSize")).toObject(), p.velocityToSize);
    }
    if (o.contains(QStringLiteral("seed"))) {
        const QJsonValue sv = o.value(QStringLiteral("seed"));
        if (sv.isString()) {
            bool ok = false;
            const std::uint64_t parsed = sv.toString().toULongLong(&ok);
            if (ok) p.seed = parsed;
        } else if (sv.isDouble() && sv.toDouble() >= 0.0) {
            p.seed = static_cast<std::uint64_t>(sv.toDouble());
        }
    }
    p.hasPresetColor = o.value(QStringLiteral("hasPresetColor")).toBool(false);
    if (o.contains(QStringLiteral("colorR"))) {
        p.color.r = static_cast<std::uint8_t>(std::clamp(o.value(QStringLiteral("colorR")).toInt(24), 0, 255));
        p.color.g = static_cast<std::uint8_t>(std::clamp(o.value(QStringLiteral("colorG")).toInt(28), 0, 255));
        p.color.b = static_cast<std::uint8_t>(std::clamp(o.value(QStringLiteral("colorB")).toInt(36), 0, 255));
        p.color.a = static_cast<std::uint8_t>(std::clamp(o.value(QStringLiteral("colorA")).toInt(255), 0, 255));
    }
    if (o.contains(QStringLiteral("provenance"))) {
        const QJsonObject prov = o.value(QStringLiteral("provenance")).toObject();
        p.provenance.sourceFormat = prov.value(QStringLiteral("sourceFormat")).toString(QStringLiteral("Native")).toStdString();
        p.provenance.sourceName = prov.value(QStringLiteral("sourceName")).toString().toStdString();
        p.provenance.sourceUuid = prov.value(QStringLiteral("sourceUuid")).toString().toStdString();
        p.provenance.sourceToolClass = prov.value(QStringLiteral("sourceToolClass")).toString().toStdString();
    }
    if (o.contains(QStringLiteral("dynamicBindings"))) {
        const QJsonArray bindings = o.value(QStringLiteral("dynamicBindings")).toArray();
        p.dynamicBindings.reserve(static_cast<std::size_t>(bindings.size()));
        for (const auto& bv : bindings) {
            if (bv.isObject()) {
                p.dynamicBindings.push_back(dynamicBindingFromJson(bv.toObject()));
            }
        }
    }
    if (loadOriginalSnapshot) {
        if (o.contains(QStringLiteral("originalPreset")) && o.value(QStringLiteral("originalPreset")).isObject()) {
            BrushPreset orig = presetFromJson(o.value(QStringLiteral("originalPreset")).toObject(), false);
            p.importedDefaults = std::make_shared<const BrushPreset>(std::move(orig));
        } else if (!p.id.empty()) {
            captureBrushDefaults(p);
        }
    }
    return p;
}

} // namespace

class CanvasRenderNode : public QSGRenderNode {
public:
    explicit CanvasRenderNode(CanvasViewportItem* owner) : m_owner(owner) {}

    ~CanvasRenderNode() override {
        releaseResources();
    }

    void syncFromItem(CanvasViewportItem* item) {
        m_window = item->window();
        m_itemWidth = item->width();
        m_itemHeight = item->height();
        m_panX = item->panX();
        m_panY = item->panY();
        m_zoom = item->zoom();
        m_rotationDeg = item->rotationDeg();
        m_mirrorView = item->mirrorView();

        const auto& doc = item->activeDoc();
        const int docW = doc.widthPx();
        const int docH = doc.heightPx();
        const int docCols = doc.cols();
        const int docRows = doc.rows();

        if (docW != m_docWidth || docH != m_docHeight) {
            m_docWidth = docW;
            m_docHeight = docH;
            m_docCols = docCols;
            m_docRows = docRows;
            m_recreateTexture = true;
            m_vbufUploaded = false;
            item->m_needsFullUpload = true;
        }

        if (item->m_needsFullUpload) {
            m_doFullUpload = true;
            m_fullTilesSnapshot.clear();
            m_fullTilesSnapshot.reserve(static_cast<std::size_t>(docCols * docRows));
            const auto& comp = doc.compositeSurface();
            for (int r = 0; r < docRows; ++r) {
                for (int c = 0; c < docCols; ++c) {
                    const std::uint8_t* ptr = comp.tilePixels(c, r);
                    QByteArray tileCopy(reinterpret_cast<const char*>(ptr), static_cast<qsizetype>(kTileByteSize));
                    m_fullTilesSnapshot.push_back(std::move(tileCopy));
                }
            }
            m_subQueue.clear();
            item->m_pendingDirty.clear();
            item->m_needsFullUpload = false;
        } else if (!item->m_pendingDirty.empty()) {
            for (const auto& d : item->m_pendingDirty) {
                if (!d.fullTileRgba || !d.region.valid()) continue;
                QueuedSubUpload sub{};
                sub.col = d.col;
                sub.row = d.row;
                sub.region = d.region;
                const int rowBytes = d.region.w * 4;
                sub.pixels.resize(static_cast<qsizetype>(rowBytes * d.region.h));
                for (int y = 0; y < d.region.h; ++y) {
                    const std::size_t srcOffset =
                        (static_cast<std::size_t>(d.region.y + y) * kTileSize + static_cast<std::size_t>(d.region.x)) * 4ULL;
                    std::memcpy(sub.pixels.data() + static_cast<std::size_t>(y) * rowBytes,
                                d.fullTileRgba + srcOffset,
                                static_cast<std::size_t>(rowBytes));
                }
                m_subQueue.push_back(std::move(sub));
            }
            item->m_pendingDirty.clear();
        }
    }

    void prepare() override {
        if (!m_window) return;
        QRhi* r = m_window->rhi();
        QRhiRenderTarget* rt = renderTarget();
        QRhiCommandBuffer* cb = commandBuffer();
        if (!r || !rt || !cb) return;

        if (!ensurePipeline(r, rt->renderPassDescriptor())) return;

        QRhiResourceUpdateBatch* batch = r->nextResourceUpdateBatch();
        if (!m_vbufUploaded) {
            const float cw = static_cast<float>(m_docWidth);
            const float ch = static_cast<float>(m_docHeight);
            const CanvasVertex verts[6] = {
                {0.0f, 0.0f, 0.0f, 0.0f}, {cw, 0.0f, 1.0f, 0.0f}, {cw, ch, 1.0f, 1.0f},
                {0.0f, 0.0f, 0.0f, 0.0f}, {cw, ch, 1.0f, 1.0f}, {0.0f, ch, 0.0f, 1.0f}
            };
            batch->updateDynamicBuffer(m_vbuf.get(), 0, sizeof(verts), verts);
            m_vbufUploaded = true;
        }

        int uploadedTiles = 0;
        if (m_doFullUpload && !m_fullTilesSnapshot.empty()) {
            QVector<QRhiTextureUploadEntry> entries;
            entries.reserve(static_cast<qsizetype>(m_fullTilesSnapshot.size()));
            for (int rIdx = 0; rIdx < m_docRows; ++rIdx) {
                for (int cIdx = 0; cIdx < m_docCols; ++cIdx) {
                    const int idx = rIdx * m_docCols + cIdx;
                    QRhiTextureSubresourceUploadDescription subres;
                    subres.setData(m_fullTilesSnapshot[static_cast<std::size_t>(idx)]);
                    subres.setDataStride(static_cast<quint32>(kTileSize * 4));
                    subres.setSourceSize(QSize(kTileSize, kTileSize));
                    subres.setDestinationTopLeft(QPoint(cIdx * kTileSize, rIdx * kTileSize));
                    entries.push_back(QRhiTextureUploadEntry(0, 0, subres));
                    ++uploadedTiles;
                }
            }
            QRhiTextureUploadDescription desc;
            desc.setEntries(entries.cbegin(), entries.cend());
            batch->uploadTexture(m_canvasTex.get(), desc);
            m_fullTilesSnapshot.clear();
            m_doFullUpload = false;
        } else if (!m_subQueue.empty()) {
            QVector<QRhiTextureUploadEntry> entries;
            entries.reserve(static_cast<qsizetype>(m_subQueue.size()));
            for (const auto& sub : m_subQueue) {
                QRhiTextureSubresourceUploadDescription subres;
                subres.setData(sub.pixels);
                subres.setDataStride(static_cast<quint32>(sub.region.w * 4));
                subres.setSourceSize(QSize(sub.region.w, sub.region.h));
                subres.setDestinationTopLeft(QPoint(sub.col * kTileSize + sub.region.x,
                                                    sub.row * kTileSize + sub.region.y));
                entries.push_back(QRhiTextureUploadEntry(0, 0, subres));
                ++uploadedTiles;
            }
            QRhiTextureUploadDescription desc;
            desc.setEntries(entries.cbegin(), entries.cend());
            batch->uploadTexture(m_canvasTex.get(), desc);
            m_subQueue.clear();
        }

        if (uploadedTiles > 0 && m_canvasTex) {
            batch->generateMips(m_canvasTex.get());
        }

        if (projectionMatrix() && matrix()) {
            QMatrix4x4 cam;
            cam.translate(static_cast<float>(m_itemWidth * 0.5 + m_panX),
                          static_cast<float>(m_itemHeight * 0.5 + m_panY),
                          0.0f);
            cam.rotate(static_cast<float>(m_rotationDeg), 0.0f, 0.0f, 1.0f);
            cam.scale(static_cast<float>(m_mirrorView ? -m_zoom : m_zoom),
                      static_cast<float>(m_zoom),
                      1.0f);
            cam.translate(-static_cast<float>(m_docWidth * 0.5),
                          -static_cast<float>(m_docHeight * 0.5),
                          0.0f);

            const QMatrix4x4 mvp = (*projectionMatrix()) * (*matrix()) * cam;
            CanvasUniforms ubo{};
            std::memcpy(ubo.mvp, mvp.constData(), sizeof(ubo.mvp));
            std::memcpy(ubo.cam, cam.constData(), sizeof(ubo.cam));
            ubo.params[0] = static_cast<float>(m_itemWidth);
            ubo.params[1] = static_cast<float>(m_itemHeight);
            ubo.params[2] = 0.0f;
            ubo.params[3] = 0.0f;
            batch->updateDynamicBuffer(m_ubuf.get(), 0, sizeof(ubo), &ubo);
        }

        cb->resourceUpdate(batch);

        if (m_owner) {
            m_owner->m_rhiBackend = r->backendName();
            if (uploadedTiles > 0) {
                m_owner->m_lastUploadedTiles = uploadedTiles;
            }
        }
    }

    void render(const RenderState* state) override {
        Q_UNUSED(state);
        QRhiCommandBuffer* cb = commandBuffer();
        QRhiRenderTarget* rt = renderTarget();
        if (!cb || !rt || !m_pipeline || !m_vbuf || !m_srb) return;
        if (m_itemWidth <= 0.5 || m_itemHeight <= 0.5) return;

        cb->setGraphicsPipeline(m_pipeline.get());
        cb->setViewport(QRhiViewport(0.0f, 0.0f,
                                     static_cast<float>(rt->pixelSize().width()),
                                     static_cast<float>(rt->pixelSize().height())));
        const QRhiCommandBuffer::VertexInput vbufBinding(m_vbuf.get(), 0);
        cb->setVertexInput(0, 1, &vbufBinding);
        cb->setShaderResources(m_srb.get());
        cb->draw(6);
    }

    void releaseResources() override {
        m_pipeline.reset();
        m_srb.reset();
        m_canvasTex.reset();
        m_sampler.reset();
        m_ubuf.reset();
        m_vbuf.reset();
        m_rhi = nullptr;
        m_lastRpDesc = nullptr;
        m_vbufUploaded = false;
    }

    QRectF rect() const override {
        return QRectF(0.0, 0.0, m_itemWidth, m_itemHeight);
    }

    RenderingFlags flags() const override {
        return BoundedRectRendering | DepthAwareRendering;
    }

    StateFlags changedStates() const override {
        return BlendState | ViewportState;
    }

private:
    bool ensurePipeline(QRhi* r, QRhiRenderPassDescriptor* rpDesc) {
        if (!r || !rpDesc) return false;
        if (m_rhi != r) {
            releaseResources();
            m_rhi = r;
        }
        if (!m_vbuf) {
            m_vbuf.reset(r->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::VertexBuffer, 6 * sizeof(CanvasVertex)));
            if (!m_vbuf || !m_vbuf->create()) return false;
            m_vbufUploaded = false;
        }
        if (!m_ubuf) {
            m_ubuf.reset(r->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(CanvasUniforms)));
            if (!m_ubuf || !m_ubuf->create()) return false;
        }
        if (!m_sampler) {
            m_sampler.reset(r->newSampler(QRhiSampler::Linear, QRhiSampler::Linear,
                                          QRhiSampler::Linear, QRhiSampler::ClampToEdge,
                                          QRhiSampler::ClampToEdge));
            if (!m_sampler || !m_sampler->create()) return false;
        }
        if (!m_canvasTex || m_recreateTexture) {
            m_canvasTex.reset(r->newTexture(QRhiTexture::RGBA8,
                                            QSize(m_docWidth, m_docHeight),
                                            1,
                                            QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips));
            if (!m_canvasTex || !m_canvasTex->create()) return false;
            m_recreateTexture = false;
            m_srb.reset();
            m_doFullUpload = true;
        }
        if (!m_srb) {
            m_srb.reset(r->newShaderResourceBindings());
            m_srb->setBindings({
                QRhiShaderResourceBinding::uniformBuffer(
                    0, QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage,
                    m_ubuf.get()),
                QRhiShaderResourceBinding::sampledTexture(
                    1, QRhiShaderResourceBinding::FragmentStage,
                    m_canvasTex.get(), m_sampler.get())
            });
            if (!m_srb->create()) return false;
        }
        if (!m_pipeline || m_lastRpDesc != rpDesc) {
            const QShader vs = loadQsbShader(QStringLiteral(":/modules/ui/shaders/canvas.vert.qsb"));
            const QShader fs = loadQsbShader(QStringLiteral(":/modules/ui/shaders/canvas.frag.qsb"));
            if (!vs.isValid() || !fs.isValid()) return false;

            m_pipeline.reset(r->newGraphicsPipeline());
            m_pipeline->setCullMode(QRhiGraphicsPipeline::None);
            m_pipeline->setShaderStages({
                {QRhiShaderStage::Vertex, vs},
                {QRhiShaderStage::Fragment, fs}
            });
            QRhiVertexInputLayout inputLayout;
            inputLayout.setBindings({{sizeof(CanvasVertex)}});
            inputLayout.setAttributes({
                {0, 0, QRhiVertexInputAttribute::Float2, 0},
                {0, 1, QRhiVertexInputAttribute::Float2, 2 * sizeof(float)}
            });
            m_pipeline->setVertexInputLayout(inputLayout);
            m_pipeline->setShaderResourceBindings(m_srb.get());
            m_pipeline->setRenderPassDescriptor(rpDesc);

            QRhiGraphicsPipeline::TargetBlend blend{};
            blend.enable = true;
            m_pipeline->setTargetBlends({blend});

            if (!m_pipeline->create()) return false;
            m_lastRpDesc = rpDesc;
        }
        return true;
    }

    CanvasViewportItem* m_owner = nullptr;
    QQuickWindow* m_window = nullptr;
    QRhi* m_rhi = nullptr;
    QRhiRenderPassDescriptor* m_lastRpDesc = nullptr;

    std::unique_ptr<QRhiBuffer> m_vbuf;
    std::unique_ptr<QRhiBuffer> m_ubuf;
    std::unique_ptr<QRhiSampler> m_sampler;
    std::unique_ptr<QRhiTexture> m_canvasTex;
    std::unique_ptr<QRhiShaderResourceBindings> m_srb;
    std::unique_ptr<QRhiGraphicsPipeline> m_pipeline;

    bool m_vbufUploaded = false;
    bool m_recreateTexture = true;
    bool m_doFullUpload = true;
    std::vector<QByteArray> m_fullTilesSnapshot;
    std::vector<QueuedSubUpload> m_subQueue;

    int m_docWidth = 2048;
    int m_docHeight = 1280;
    int m_docCols = 8;
    int m_docRows = 5;
    double m_itemWidth = 1280.0;
    double m_itemHeight = 720.0;
    double m_panX = 0.0;
    double m_panY = 0.0;
    double m_zoom = 0.55;
    double m_rotationDeg = 0.0;
    bool m_mirrorView = false;
};

class CanvasRenderNodeFinal final : public CanvasRenderNode {
public:
    using CanvasRenderNode::CanvasRenderNode;
};

CanvasViewportItem::CanvasViewportItem(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    setClip(true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton | Qt::MiddleButton);

    DocumentTab firstTab{};
    firstTab.doc = std::make_shared<CanvasDocument>(2048, 1280, "Ilustracion 1");
    firstTab.ruler.anchorX = 1024.0;
    firstTab.ruler.anchorY = 640.0;
    m_tabs.push_back(std::move(firstTab));
    m_activeTabIndex = 0;

    m_factoryPresets = BrushEngine::defaultPresets();
    m_presets = m_factoryPresets;
    loadUserPresetsFromDisk();
    m_recentBrushes = QVariantList{0, 1, 2, 3, 4, 5};
    m_colorHistory = QVariantList{
        QStringLiteral("#141820"),
        QStringLiteral("#D94436"),
        QStringLiteral("#2563EB"),
        QStringLiteral("#10B981"),
        QStringLiteral("#F59E0B"),
        QStringLiteral("#F6F4EE")
    };

    selectPreset(0);
    triggerCompositeSync(true);
    sampleMemoryPeak();

    // Espacio de proyectos en Documentos/ArtStudioVault
    const QString docsDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    m_vaultFolderPath = (docsDir.isEmpty() ? QDir::homePath() : docsDir) + QStringLiteral("/ArtStudioVault");
    QDir().mkpath(m_vaultFolderPath);
    loadWorkspaceMetadata();
    scanVaultDirectory();
    refreshTelemetryText();

    // Reproducción Flipbook respetando holdFrames de cada hoja/capa
    m_flipbookTimer.setSingleShot(true);
    connect(&m_flipbookTimer, &QTimer::timeout, this, [this]() {
        if (!m_flipbookPlaying) return;
        auto& doc = activeDoc();
        if (!doc.flipbookMode()) {
            m_flipbookPlaying = false;
            emit flipbookChanged();
            return;
        }
        doc.stepFlipbookLayer(+1);
        triggerCompositeSync(true);
        emit layersChanged();
        emit flipbookChanged();
        refreshTelemetryText();
        scheduleNextFlipbookTick();
    });

    // Autoguardado incremental en segundo plano si el archivo .canvas ya existe
    m_autosaveTimer.setInterval(8000);
    connect(&m_autosaveTimer, &QTimer::timeout, this, [this]() {
        if (m_primaryOwner) return;
        auto& doc = activeDoc();
        if (!doc.currentFilePath().empty() &&
            doc.hasUnsavedChanges() &&
            !m_nativeStrokeActive && !m_qtMouseStrokeActive && !m_qtTabletStrokeActive) {
            if (doc.saveIncremental()) {
                m_statusText = QStringLiteral("Autoguardado incremental (.canvas)");
                emit documentChanged();
                emit tabsChanged();
                emit telemetryChanged();
            }
        }
    });
    m_autosaveTimer.start();

    m_deferredCompositeTimer.setSingleShot(true);
    connect(&m_deferredCompositeTimer, &QTimer::timeout, this, [this]() {
        triggerCompositeSync(true);
        refreshTelemetryText();
    });
}

CanvasViewportItem::DocumentTab& CanvasViewportItem::activeTab() {
    if (m_activeTabIndex < 0 || m_activeTabIndex >= static_cast<int>(m_tabs.size())) {
        m_activeTabIndex = 0;
    }
    return m_tabs[static_cast<std::size_t>(m_activeTabIndex)];
}

const CanvasViewportItem::DocumentTab& CanvasViewportItem::activeTab() const {
    const int idx = std::clamp(m_activeTabIndex, 0, static_cast<int>(m_tabs.size()) - 1);
    return m_tabs[static_cast<std::size_t>(idx)];
}

std::shared_ptr<CanvasDocument> CanvasViewportItem::activeDocShared() const {
    if (m_primaryOwner && m_splitDoc) {
        return m_splitDoc;
    }
    return activeTab().doc;
}

CanvasDocument& CanvasViewportItem::activeDoc() {
    if (m_primaryOwner && m_splitDoc) {
        return *m_splitDoc;
    }
    return *activeTab().doc;
}

const CanvasDocument& CanvasViewportItem::activeDoc() const {
    if (m_primaryOwner && m_splitDoc) {
        return *m_splitDoc;
    }
    return *activeTab().doc;
}

void CanvasViewportItem::setSplitPeer(QObject* splitObj) {
    m_splitPeer = qobject_cast<CanvasViewportItem*>(splitObj);
    emit splitChanged();
}

void CanvasViewportItem::setPrimaryOwner(QObject* primaryObj) {
    m_primaryOwner = qobject_cast<CanvasViewportItem*>(primaryObj);
    if (m_primaryOwner) {
        m_autosaveTimer.stop();
        syncToolSettingsFromPrimary();
    }
}

bool CanvasViewportItem::isSplitOpen() const noexcept {
    if (m_primaryOwner) return m_splitDoc != nullptr;
    return m_splitPeer && m_splitPeer->m_splitDoc != nullptr;
}

bool CanvasViewportItem::isDuplicateSplit() const noexcept {
    if (!isSplitOpen()) return false;
    if (m_primaryOwner) {
        return m_splitDoc.get() == m_primaryOwner->activeDocShared().get();
    }
    return m_splitPeer->m_splitDoc.get() == activeDocShared().get();
}

QString CanvasViewportItem::splitTitle() const {
    if (!isSplitOpen()) return {};
    const auto splitShared = m_primaryOwner ? m_splitDoc : m_splitPeer->m_splitDoc;
    if (!splitShared) return {};
    return QString::fromStdString(splitShared->metadata().name);
}

void CanvasViewportItem::toggleSplitDuplicate() {
    if (m_primaryOwner) {
        m_primaryOwner->toggleSplitDuplicate();
        return;
    }
    if (!m_splitPeer) return;
    if (m_splitPeer->m_splitDoc) {
        closeSplitView();
        return;
    }
    m_splitPeer->m_splitDoc = activeDocShared();
    m_splitPeer->syncToolSettingsFromPrimary();
    m_splitPeer->resetCamera();
    m_splitPeer->activeTab().initialFitDone = true;
    m_splitPeer->receivePeerFullSync();
    emit splitChanged();
    emit vaultChanged();
}

bool CanvasViewportItem::openSplitVaultFile(const QString& filePath) {
    if (m_primaryOwner) {
        return m_primaryOwner->openSplitVaultFile(filePath);
    }
    if (!m_splitPeer) return false;

    const QFileInfo targetInfo(filePath);
    if (m_splitPeer->m_splitDoc) {
        const QString curSplitPath = QString::fromStdString(m_splitPeer->m_splitDoc->currentFilePath());
        if (!curSplitPath.isEmpty() && QFileInfo(curSplitPath) == targetInfo) {
            closeSplitView();
            return true;
        }
    }

    std::shared_ptr<CanvasDocument> sharedDoc;
    for (const auto& t : m_tabs) {
        const QString tabPath = QString::fromStdString(t.doc->currentFilePath());
        if (!tabPath.isEmpty() && QFileInfo(tabPath) == targetInfo) {
            sharedDoc = t.doc;
            break;
        }
    }

    if (!sharedDoc) {
        sharedDoc = std::make_shared<CanvasDocument>(2048, 1280, targetInfo.completeBaseName().toStdString());
        if (!sharedDoc->openCanvasFile(filePath.toStdString())) {
            m_statusText = QStringLiteral("No se pudo abrir en vista dividida: %1").arg(targetInfo.fileName());
            emit telemetryChanged();
            return false;
        }
        std::vector<TileDirtyUpload> discard;
        sharedDoc->markAllCompositeDirty();
        sharedDoc->syncComposite(discard, true);
    }

    m_splitPeer->m_splitDoc = sharedDoc;
    m_splitPeer->syncToolSettingsFromPrimary();
    m_splitPeer->resetCamera();
    m_splitPeer->activeTab().initialFitDone = true;
    m_splitPeer->receivePeerFullSync();
    m_statusText = QStringLiteral("Vista dividida: %1").arg(targetInfo.completeBaseName());
    emit splitChanged();
    emit vaultChanged();
    emit telemetryChanged();
    return true;
}

void CanvasViewportItem::closeSplitView() {
    if (m_primaryOwner) {
        m_primaryOwner->closeSplitView();
        return;
    }
    if (!m_splitPeer || !m_splitPeer->m_splitDoc) return;
    m_splitPeer->m_splitDoc.reset();
    emit splitChanged();
    emit vaultChanged();
}

void CanvasViewportItem::receivePeerDirtyUploads(const std::vector<TileDirtyUpload>& dirty) {
    if (dirty.empty()) return;
    for (const auto& d : dirty) {
        m_pendingDirty.push_back(d);
    }
    update();
}

void CanvasViewportItem::receivePeerFullSync() {
    m_needsFullUpload = true;
    m_pendingDirty.clear();
    emit documentChanged();
    emit layersChanged();
    emit flipbookChanged();
    emit rulerChanged();
    update();
}

QImage CanvasViewportItem::renderLayerThumbnail(quint64 layerId, int reqW, int reqH) const {
    const int w = std::clamp(reqW, 16, 128);
    const int h = std::clamp(reqH, 16, 128);
    const auto rgba = activeDoc().extractLayerRGBA(layerId, w, h);
    QImage img(w, h, QImage::Format_RGBA8888);
    if (rgba.size() == static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4ULL) {
        std::memcpy(img.bits(), rgba.data(), rgba.size());
    } else {
        img.fill(Qt::transparent);
    }
    return img;
}

QString CanvasViewportItem::normalizeLocalPath(const QString& urlOrPath) {
    if (urlOrPath.startsWith(QStringLiteral("file:"))) {
        return QUrl(urlOrPath).toLocalFile();
    }
    return urlOrPath;
}

QString CanvasViewportItem::defaultCategoryForName(const QString& name) {
    const QString lower = name.toLower();
    if (lower.contains(QStringLiteral("personaje")) || lower.contains(QStringLiteral("char")) ||
        lower.contains(QStringLiteral("flip")) || lower.contains(QStringLiteral("salto"))) {
        return QStringLiteral("Personajes");
    }
    if (lower.contains(QStringLiteral("prueba")) || lower.contains(QStringLiteral("test")) ||
        lower.contains(QStringLiteral("simetria"))) {
        return QStringLiteral("Pruebas");
    }
    return QStringLiteral("Estudios");
}

void CanvasViewportItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    auto& tab = activeTab();
    if (!tab.initialFitDone && newGeometry.width() > 64.0 && newGeometry.height() > 64.0) {
        tab.initialFitDone = true;
        resetCamera();
    }
    emit rulerChanged();
    update();
}

qreal CanvasViewportItem::panX() const noexcept { return activeTab().panX; }
qreal CanvasViewportItem::panY() const noexcept { return activeTab().panY; }
qreal CanvasViewportItem::zoom() const noexcept { return activeTab().zoom; }
qreal CanvasViewportItem::rotationDeg() const noexcept { return activeTab().rotationDeg; }
bool CanvasViewportItem::mirrorView() const noexcept { return activeTab().mirrorView; }

void CanvasViewportItem::setPanX(qreal v) {
    auto& tab = activeTab();
    if (qFuzzyCompare(tab.panX, v)) return;
    tab.panX = v;
    emit viewChanged();
    emit rulerChanged();
    update();
}

void CanvasViewportItem::setPanY(qreal v) {
    auto& tab = activeTab();
    if (qFuzzyCompare(tab.panY, v)) return;
    tab.panY = v;
    emit viewChanged();
    emit rulerChanged();
    update();
}

void CanvasViewportItem::setZoom(qreal v) {
    auto& tab = activeTab();
    const qreal clamped = std::clamp(v, 0.08, 12.0);
    if (qFuzzyCompare(tab.zoom, clamped)) return;
    tab.zoom = clamped;
    emit viewChanged();
    emit rulerChanged();
    update();
}

void CanvasViewportItem::setRotationDeg(qreal deg) {
    auto& tab = activeTab();
    const qreal clamped = std::clamp(deg, -180.0, 180.0);
    if (qFuzzyCompare(tab.rotationDeg, clamped)) return;
    tab.rotationDeg = clamped;
    emit viewChanged();
    emit rulerChanged();
    update();
}

void CanvasViewportItem::setPanMode(bool enabled) {
    if (m_panMode == enabled) return;
    m_panMode = enabled;
    if (enabled) m_eyedropperMode = false;
    emit viewChanged();
    emit brushChanged();
}

void CanvasViewportItem::setMirrorView(bool enabled) {
    auto& tab = activeTab();
    if (tab.mirrorView == enabled) return;
    tab.mirrorView = enabled;
    emit viewChanged();
    emit rulerChanged();
    update();
}

void CanvasViewportItem::setEyedropperMode(bool enabled) {
    if (m_eyedropperMode == enabled) return;
    m_eyedropperMode = enabled;
    if (enabled) m_panMode = false;
    emit brushChanged();
    emit viewChanged();
}

QVariantList CanvasViewportItem::presetsModel() const {
    QVariantList out;
    for (int i = 0; i < static_cast<int>(m_presets.size()); ++i) {
        const auto& p = m_presets[static_cast<std::size_t>(i)];
        QVariantMap m;
        m.insert(QStringLiteral("index"), i);
        m.insert(QStringLiteral("id"), QString::fromStdString(p.id));
        m.insert(QStringLiteral("name"), QString::fromStdString(p.name));
        const QString cat = QString::fromStdString(p.category).trimmed();
        m.insert(QStringLiteral("category"), cat.isEmpty() ? QStringLiteral("Usuario") : cat);
        m.insert(QStringLiteral("family"), QString::fromLatin1(toString(p.family)));
        m.insert(QStringLiteral("isFactory"), isFactoryPresetId(p.id));
        out.push_back(m);
    }
    return out;
}

QVariantList CanvasViewportItem::brushGroupsModel() const {
    QStringList order;
    QHash<QString, int> counts;
    for (const auto& p : m_presets) {
        QString cat = QString::fromStdString(p.category).trimmed();
        if (cat.isEmpty()) cat = QStringLiteral("Usuario");
        if (!counts.contains(cat)) {
            order.push_back(cat);
            counts.insert(cat, 0);
        }
        counts[cat] = counts.value(cat) + 1;
    }
    QVariantList out;
    for (const QString& name : order) {
        QVariantMap m;
        m.insert(QStringLiteral("name"), name);
        m.insert(QStringLiteral("count"), counts.value(name));
        out.push_back(m);
    }
    return out;
}

void CanvasViewportItem::setBrushSize(qreal px) {
    const qreal clamped = std::clamp(px, 1.0, 1000.0);
    if (qFuzzyCompare(m_activeBrushSizePx, clamped)) return;
    m_activeBrushSizePx = clamped;
    applyCurrentPreset();
    emit brushChanged();
}

void CanvasViewportItem::setBrushOpacity(qreal opacity) {
    const qreal clamped = std::clamp(opacity, 0.01, 1.0);
    if (qFuzzyCompare(m_activeOpacity, clamped)) return;
    m_activeOpacity = clamped;
    applyCurrentPreset();
    emit brushChanged();
}

void CanvasViewportItem::setBrushFlow(qreal flow) {
    const qreal clamped = std::clamp(flow, 0.01, 1.0);
    if (qFuzzyCompare(m_activeFlow, clamped)) return;
    m_activeFlow = clamped;
    applyCurrentPreset();
    emit brushChanged();
}

void CanvasViewportItem::setBrushHardness(qreal hardness) {
    const qreal clamped = std::clamp(hardness, 0.0, 1.0);
    if (qFuzzyCompare(m_activeHardness, clamped)) return;
    m_activeHardness = clamped;
    applyCurrentPreset();
    emit brushChanged();
}

void CanvasViewportItem::setEraserMode(bool enabled) {
    if (m_eraserMode == enabled) return;
    m_eraserMode = enabled;
    m_eyedropperMode = false;
    applyCurrentPreset();
    emit brushChanged();
}

void CanvasViewportItem::selectPreset(int index) {
    if (index < 0 || index >= static_cast<int>(m_presets.size())) return;
    m_activePresetIndex = index;
    const auto& p = m_presets[static_cast<std::size_t>(index)];
    m_activeBrushSizePx = p.baseSizePx;
    m_activeOpacity = p.opacity;
    m_activeFlow = p.flow;
    m_activeHardness = p.hardness;
    m_eraserMode = p.isEraser;
    m_eyedropperMode = false;
    if (p.hasPresetColor) {
        m_activeColor = QColor(p.color.r, p.color.g, p.color.b);
    }

    m_recentBrushes.removeAll(index);
    m_recentBrushes.prepend(index);
    while (m_recentBrushes.size() > 6) {
        m_recentBrushes.removeLast();
    }

    applyCurrentPreset();
    emit brushChanged();
}

void CanvasViewportItem::recordColorInHistory(const QColor& c) {
    if (!c.isValid()) return;
    const QString hex = c.name(QColor::HexRgb).toUpper();
    for (int i = m_colorHistory.size() - 1; i >= 0; --i) {
        if (m_colorHistory[i].toString().compare(hex, Qt::CaseInsensitive) == 0) {
            m_colorHistory.removeAt(i);
        }
    }
    m_colorHistory.prepend(hex);
    while (m_colorHistory.size() > 12) {
        m_colorHistory.removeLast();
    }
    emit brushChanged();
}

void CanvasViewportItem::setBrushColorHex(const QString& hex) {
    const QColor c(hex);
    if (!c.isValid()) return;
    m_activeColor = c;
    m_eraserMode = false;
    applyCurrentPreset();
    emit brushChanged();
}

void CanvasViewportItem::setBrushColorRgb(int r, int g, int b) {
    m_activeColor = QColor(std::clamp(r, 0, 255),
                           std::clamp(g, 0, 255),
                           std::clamp(b, 0, 255));
    m_eraserMode = false;
    applyCurrentPreset();
    emit brushChanged();
}

void CanvasViewportItem::setBrushColorHsv(qreal hDeg, qreal s, qreal v) {
    const int h = std::clamp(static_cast<int>(std::lround(hDeg)), 0, 359);
    const int sat = std::clamp(static_cast<int>(std::lround(s * 255.0)), 0, 255);
    const int val = std::clamp(static_cast<int>(std::lround(v * 255.0)), 0, 255);
    m_activeColor = QColor::fromHsv(h, sat, val);
    m_eraserMode = false;
    applyCurrentPreset();
    emit brushChanged();
}

void CanvasViewportItem::syncToolSettingsFromPrimary() {
    if (!m_primaryOwner) return;
    m_presets = m_primaryOwner->m_presets;
    m_activePresetIndex = m_primaryOwner->m_activePresetIndex;
    m_activeBrushSizePx = m_primaryOwner->m_activeBrushSizePx;
    m_activeOpacity = m_primaryOwner->m_activeOpacity;
    m_activeFlow = m_primaryOwner->m_activeFlow;
    m_activeHardness = m_primaryOwner->m_activeHardness;
    m_eraserMode = m_primaryOwner->m_eraserMode;
    m_activeColor = m_primaryOwner->m_activeColor;
    applyCurrentPreset();
}

void CanvasViewportItem::applyCurrentPreset() {
    if (m_activePresetIndex < 0 || m_activePresetIndex >= static_cast<int>(m_presets.size())) return;
    BrushPreset p = m_presets[static_cast<std::size_t>(m_activePresetIndex)];
    p.baseSizePx = m_activeBrushSizePx;
    p.opacity = m_activeOpacity;
    p.flow = m_activeFlow;
    p.hardness = m_activeHardness;
    p.isEraser = m_eraserMode;
    p.color = ColorRGBA8{
        static_cast<std::uint8_t>(m_activeColor.red()),
        static_cast<std::uint8_t>(m_activeColor.green()),
        static_cast<std::uint8_t>(m_activeColor.blue()),
        255
    };
    m_brushEngine.setPreset(p);
    syncBrushPreview();
}

void CanvasViewportItem::syncBrushPreview() {
    if (!m_brushPreview) return;
    const auto& doc = activeDoc();
    m_brushPreview->syncState(m_brushEngine.preset(),
                              m_activeColor,
                              doc.paperSurfaceType(),
                              doc.paperGrainScale(),
                              doc.paperGrainStrength(),
                              doc.paperContrast(),
                              doc.paperBrightness(),
                              doc.isPaperVisible());
}

void CanvasViewportItem::attachBrushPreview(QObject* previewObj) {
    m_brushPreview = qobject_cast<BrushPreviewItem*>(previewObj);
    syncBrushPreview();
}

bool CanvasViewportItem::isFactoryPresetId(const std::string& id) const {
    for (const auto& fp : m_factoryPresets) {
        if (fp.id == id) return true;
    }
    return false;
}

QString CanvasViewportItem::userPresetsFilePath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty()) {
        dir = m_vaultFolderPath.isEmpty() ? QDir::homePath() : m_vaultFolderPath;
    }
    QDir().mkpath(dir);
    return dir + QStringLiteral("/user_presets.json");
}

void CanvasViewportItem::loadUserPresetsFromDisk() {
    QFile f(userPresetsFilePath());
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;
    const QJsonObject rootObj = doc.object();

    m_deletedFactoryIds.clear();
    const QJsonArray delArr = rootObj.value(QStringLiteral("deletedFactoryIds")).toArray();
    for (const auto& v : delArr) {
        const QString id = v.toString().trimmed();
        if (!id.isEmpty() && !m_deletedFactoryIds.contains(id)) {
            m_deletedFactoryIds.push_back(id);
        }
    }
    if (!m_deletedFactoryIds.isEmpty()) {
        m_presets.erase(
            std::remove_if(m_presets.begin(), m_presets.end(), [this](const BrushPreset& p) {
                return m_deletedFactoryIds.contains(QString::fromStdString(p.id));
            }),
            m_presets.end());
    }

    const QJsonArray arr = rootObj.value(QStringLiteral("presets")).toArray();
    for (const auto& v : arr) {
        if (!v.isObject()) continue;
        BrushPreset loaded = presetFromJson(v.toObject());
        if (loaded.id.empty()) continue;
        if (loaded.category.empty()) loaded.category = "Usuario";
        bool updatedFactory = false;
        for (auto& existing : m_presets) {
            if (existing.id == loaded.id) {
                existing = loaded;
                updatedFactory = true;
                break;
            }
        }
        if (!updatedFactory && !m_deletedFactoryIds.contains(QString::fromStdString(loaded.id))) {
            m_presets.push_back(std::move(loaded));
        }
    }

    if (m_presets.empty()) {
        m_deletedFactoryIds.clear();
        m_presets = m_factoryPresets;
    }
}

void CanvasViewportItem::saveUserPresetsToDisk() const {
    if (m_primaryOwner) return;
    QJsonArray arr;
    for (const auto& p : m_presets) {
        bool shouldSave = !isFactoryPresetId(p.id);
        if (!shouldSave) {
            for (const auto& fp : m_factoryPresets) {
                if (fp.id == p.id && fp.category != p.category) {
                    shouldSave = true;
                    break;
                }
            }
        }
        if (shouldSave) {
            arr.append(presetToJson(p));
        }
    }
    QJsonArray delArr;
    for (const QString& id : m_deletedFactoryIds) {
        delArr.append(id);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 4);
    root.insert(QStringLiteral("presets"), arr);
    root.insert(QStringLiteral("deletedFactoryIds"), delArr);
    QFile f(userPresetsFilePath());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    }
}

QVariantMap CanvasViewportItem::activeBrushDetails() const {
    QVariantMap m;
    if (m_activePresetIndex < 0 || m_activePresetIndex >= static_cast<int>(m_presets.size())) {
        return m;
    }
    const auto& p = m_presets[static_cast<std::size_t>(m_activePresetIndex)];
    m.insert(QStringLiteral("id"), QString::fromStdString(p.id));
    m.insert(QStringLiteral("name"), QString::fromStdString(p.name));
    m.insert(QStringLiteral("category"), QString::fromStdString(p.category));
    m.insert(QStringLiteral("family"), QString::fromLatin1(toString(p.family)));
    m.insert(QStringLiteral("tipKind"), QString::fromLatin1(toString(p.tipKind)));
    m.insert(QStringLiteral("isFactory"), isFactoryPresetId(p.id));
    m.insert(QStringLiteral("hasPresetColor"), p.hasPresetColor);
    m.insert(QStringLiteral("presetColor"), QColor(p.color.r, p.color.g, p.color.b).name(QColor::HexRgb).toUpper());
    m.insert(QStringLiteral("hasCustomTip"), p.customTipWidth > 0 && p.customTipHeight > 0);
    m.insert(QStringLiteral("hasCustomGrain"), p.customGrainWidth > 0 && p.customGrainHeight > 0);

    m.insert(QStringLiteral("dualBrushEnabled"), p.dualBrushEnabled);
    m.insert(QStringLiteral("dualBrushMode"), static_cast<int>(p.dualBrushMode));
    m.insert(QStringLiteral("dualTipKind"), QString::fromLatin1(toString(p.dualTipKind)));
    m.insert(QStringLiteral("hasDualTip"), p.dualTipWidth > 0 && p.dualTipHeight > 0);
    m.insert(QStringLiteral("dualSizeRatio"), p.dualSizeRatio);
    m.insert(QStringLiteral("dualHardness"), p.dualHardness);
    m.insert(QStringLiteral("dualSpacingRatio"), p.dualSpacingRatio);
    m.insert(QStringLiteral("dualScatterRatio"), p.dualScatterRatio);
    m.insert(QStringLiteral("dualAngleDeg"), p.dualAngleDeg);
    m.insert(QStringLiteral("dualAngleJitter"), p.dualAngleJitter);
    m.insert(QStringLiteral("dualAspectRatio"), p.dualAspectRatio);
    m.insert(QStringLiteral("dualFlipX"), p.dualFlipX);
    m.insert(QStringLiteral("dualRandomFlipX"), p.dualRandomFlipX);
    m.insert(QStringLiteral("dualRandomFlipY"), p.dualRandomFlipY);
    m.insert(QStringLiteral("dualBothAxes"), p.dualBothAxes);
    m.insert(QStringLiteral("dualCount"), p.dualCount);

    m.insert(QStringLiteral("baseSizePx"), m_activeBrushSizePx);
    m.insert(QStringLiteral("opacity"), m_activeOpacity);
    m.insert(QStringLiteral("flow"), m_activeFlow);
    m.insert(QStringLiteral("hardness"), m_activeHardness);
    m.insert(QStringLiteral("spacingRatio"), p.spacingRatio);
    m.insert(QStringLiteral("angleDeg"), p.angleDeg);
    m.insert(QStringLiteral("aspectRatio"), p.aspectRatio);
    m.insert(QStringLiteral("followStrokeDirection"), p.followStrokeDirection);
    m.insert(QStringLiteral("directionSmooth"), p.directionSmooth);

    m.insert(QStringLiteral("hasPaperGrain"), p.hasPaperGrain);
    m.insert(QStringLiteral("canvasAbsorption"), p.canvasAbsorption);
    m.insert(QStringLiteral("surfaceInteractionMode"), static_cast<int>(p.surfaceConfig.interactionMode));
    m.insert(QStringLiteral("supportInfluence"), p.surfaceConfig.supportInfluence);
    m.insert(QStringLiteral("grainScale"), p.grainScale);
    m.insert(QStringLiteral("grainStrength"), p.grainStrength);
    m.insert(QStringLiteral("tipGrainStrength"), p.tipGrainStrength);
    m.insert(QStringLiteral("tipGrainScale"), p.tipGrainScale);
    m.insert(QStringLiteral("tipGrainContrast"), p.tipGrainContrast);
    m.insert(QStringLiteral("tipGrainBrightness"), p.tipGrainBrightness);
    m.insert(QStringLiteral("textureBlendMode"), static_cast<int>(p.textureBlendMode));
    m.insert(QStringLiteral("grainMode"), static_cast<int>(p.grainMode));
    m.insert(QStringLiteral("softTexturing"), p.softTexturing);
    m.insert(QStringLiteral("textureDepth"), p.textureDepth);
    m.insert(QStringLiteral("textureMinDepth"), p.textureMinDepth);
    m.insert(QStringLiteral("textureDepthJitter"), p.textureDepthJitter);
    m.insert(QStringLiteral("texturePressureDepth"), p.texturePressureDepth);
    m.insert(QStringLiteral("protectTexture"), p.protectTexture);

    m.insert(QStringLiteral("pressureToSize"), p.pressureToSize.enabled);
    m.insert(QStringLiteral("pressureToSizeMin"), p.pressureToSize.minOut);
    m.insert(QStringLiteral("pressureToOpacity"), p.pressureToOpacity.enabled);
    m.insert(QStringLiteral("pressureToOpacityMin"), p.pressureToOpacity.minOut);
    m.insert(QStringLiteral("pressureToFlow"), p.pressureToFlow.enabled);
    m.insert(QStringLiteral("pressureToFlowMin"), p.pressureToFlow.minOut);
    m.insert(QStringLiteral("tiltToAspect"), p.tiltToAspect);
    m.insert(QStringLiteral("tiltToAngle"), p.tiltToAngle);
    m.insert(QStringLiteral("scatterRatio"), p.scatterRatio);
    m.insert(QStringLiteral("scatterCount"), p.scatterCount);
    m.insert(QStringLiteral("scatterBothAxes"), p.scatterBothAxes);
    m.insert(QStringLiteral("randomFlipX"), p.randomFlipX);
    m.insert(QStringLiteral("randomFlipY"), p.randomFlipY);
    m.insert(QStringLiteral("roundnessJitter"), p.roundnessJitter);
    m.insert(QStringLiteral("rotationJitter"), p.rotationJitter);
    m.insert(QStringLiteral("sizeJitter"), p.sizeJitter);
    m.insert(QStringLiteral("opacityJitter"), p.opacityJitter);

    m.insert(QStringLiteral("smudgeLength"), p.smudgeLength);
    m.insert(QStringLiteral("colorRate"), p.colorRate);
    m.insert(QStringLiteral("wetDilution"), p.wetDilution);
    return m;
}

void CanvasViewportItem::updateActiveBrushParam(const QString& key, const QVariant& value) {
    if (m_activePresetIndex < 0 || m_activePresetIndex >= static_cast<int>(m_presets.size())) return;
    auto& p = m_presets[static_cast<std::size_t>(m_activePresetIndex)];

    if (key == QStringLiteral("baseSizePx")) {
        m_activeBrushSizePx = std::clamp(value.toDouble(), 1.0, 1000.0);
        p.baseSizePx = m_activeBrushSizePx;
    } else if (key == QStringLiteral("opacity")) {
        m_activeOpacity = std::clamp(value.toDouble(), 0.01, 1.0);
        p.opacity = m_activeOpacity;
    } else if (key == QStringLiteral("flow")) {
        m_activeFlow = std::clamp(value.toDouble(), 0.01, 1.0);
        p.flow = m_activeFlow;
    } else if (key == QStringLiteral("hardness")) {
        m_activeHardness = std::clamp(value.toDouble(), 0.0, 1.0);
        p.hardness = m_activeHardness;
    } else if (key == QStringLiteral("spacingRatio")) {
        p.spacingRatio = std::clamp(value.toDouble(), 0.01, 1.5);
    } else if (key == QStringLiteral("angleDeg")) {
        p.angleDeg = std::clamp(value.toDouble(), -180.0, 180.0);
    } else if (key == QStringLiteral("aspectRatio")) {
        p.aspectRatio = std::clamp(value.toDouble(), 0.10, 1.0);
    } else if (key == QStringLiteral("followStrokeDirection")) {
        p.followStrokeDirection = value.toBool();
    } else if (key == QStringLiteral("directionSmooth")) {
        p.directionSmooth = std::clamp(value.toDouble(), 0.0, 0.95);
    } else if (key == QStringLiteral("hasPaperGrain")) {
        p.hasPaperGrain = value.toBool();
    } else if (key == QStringLiteral("canvasAbsorption")) {
        p.canvasAbsorption = std::clamp(value.toDouble(), 0.0, 1.5);
        p.hasPaperGrain = (p.canvasAbsorption > 0.01) || (p.tipGrainStrength > 0.01) || (p.grainStrength > 0.01);
    } else if (key == QStringLiteral("surfaceInteractionMode")) {
        const auto m = static_cast<SurfaceInteractionMode>(std::clamp(value.toInt(), 0, 4));
        p.surfaceConfig.interactionMode = m;
        if (m == SurfaceInteractionMode::Ignore) {
            p.surfaceConfig.documentSupport = DocumentSupportMode::IgnoreDocument;
        } else if (m != SurfaceInteractionMode::Auto) {
            if (p.surfaceConfig.documentSupport == DocumentSupportMode::IgnoreDocument) {
                p.surfaceConfig.documentSupport = DocumentSupportMode::Auto;
            }
            if (p.surfaceConfig.supportInfluence <= 0.05) {
                p.surfaceConfig.supportInfluence = 0.75;
            }
        }
    } else if (key == QStringLiteral("supportInfluence")) {
        p.surfaceConfig.supportInfluence = std::clamp(value.toDouble(), 0.0, 1.5);
        if (p.surfaceConfig.supportInfluence > 0.05 &&
            p.surfaceConfig.documentSupport == DocumentSupportMode::IgnoreDocument) {
            p.surfaceConfig.documentSupport = DocumentSupportMode::Auto;
        }
    } else if (key == QStringLiteral("grainScale")) {
        p.grainScale = std::clamp(value.toDouble(), 0.25, 4.0);
    } else if (key == QStringLiteral("grainStrength")) {
        p.grainStrength = std::clamp(value.toDouble(), 0.0, 1.5);
    } else if (key == QStringLiteral("tipGrainStrength")) {
        p.tipGrainStrength = std::clamp(value.toDouble(), 0.0, 1.0);
        if (p.tipGrainStrength > 0.01) p.hasPaperGrain = true;
    } else if (key == QStringLiteral("tipGrainScale")) {
        p.tipGrainScale = std::clamp(value.toDouble(), 0.25, 4.0);
    } else if (key == QStringLiteral("tipGrainContrast")) {
        p.tipGrainContrast = std::clamp(value.toDouble(), 0.25, 2.5);
    } else if (key == QStringLiteral("tipGrainBrightness")) {
        p.tipGrainBrightness = std::clamp(value.toDouble(), -0.5, 0.5);
    } else if (key == QStringLiteral("textureBlendMode")) {
        p.textureBlendMode = static_cast<TextureBlendMode>(std::clamp(value.toInt(), 0, 6));
    } else if (key == QStringLiteral("grainMode")) {
        p.grainMode = static_cast<GrainMode>(std::clamp(value.toInt(), 0, 1));
    } else if (key == QStringLiteral("softTexturing")) {
        p.softTexturing = value.toBool();
    } else if (key == QStringLiteral("textureDepth")) {
        p.textureDepth = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("textureMinDepth")) {
        p.textureMinDepth = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("textureDepthJitter")) {
        p.textureDepthJitter = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("texturePressureDepth")) {
        p.texturePressureDepth = value.toBool();
    } else if (key == QStringLiteral("protectTexture")) {
        p.protectTexture = value.toBool();
    } else if (key == QStringLiteral("pressureToSize")) {
        p.pressureToSize.enabled = value.toBool();
    } else if (key == QStringLiteral("pressureToSizeMin")) {
        p.pressureToSize.minOut = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("pressureToOpacity")) {
        p.pressureToOpacity.enabled = value.toBool();
    } else if (key == QStringLiteral("pressureToOpacityMin")) {
        p.pressureToOpacity.minOut = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("pressureToFlow")) {
        p.pressureToFlow.enabled = value.toBool();
    } else if (key == QStringLiteral("pressureToFlowMin")) {
        p.pressureToFlow.minOut = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("tiltToAspect")) {
        p.tiltToAspect = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("tiltToAngle")) {
        p.tiltToAngle = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("scatterRatio")) {
        p.scatterRatio = std::clamp(value.toDouble(), 0.0, 2.0);
    } else if (key == QStringLiteral("scatterCount")) {
        p.scatterCount = std::clamp(value.toInt(), 1, 8);
    } else if (key == QStringLiteral("scatterBothAxes")) {
        p.scatterBothAxes = value.toBool();
    } else if (key == QStringLiteral("randomFlipX")) {
        p.randomFlipX = value.toBool();
    } else if (key == QStringLiteral("randomFlipY")) {
        p.randomFlipY = value.toBool();
    } else if (key == QStringLiteral("roundnessJitter")) {
        p.roundnessJitter = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("rotationJitter")) {
        p.rotationJitter = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("sizeJitter")) {
        p.sizeJitter = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("opacityJitter")) {
        p.opacityJitter = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("smudgeLength")) {
        p.smudgeLength = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("colorRate")) {
        p.colorRate = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("wetDilution")) {
        p.wetDilution = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("dualBrushEnabled")) {
        p.dualBrushEnabled = value.toBool();
    } else if (key == QStringLiteral("dualBrushMode")) {
        p.dualBrushMode = static_cast<DualBrushMode>(std::clamp(value.toInt(), 0, 5));
    } else if (key == QStringLiteral("dualSizeRatio")) {
        p.dualSizeRatio = std::clamp(value.toDouble(), 0.2, 5.0);
    } else if (key == QStringLiteral("dualHardness")) {
        p.dualHardness = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("dualSpacingRatio")) {
        p.dualSpacingRatio = std::clamp(value.toDouble(), 0.08, 2.0);
    } else if (key == QStringLiteral("dualScatterRatio")) {
        p.dualScatterRatio = std::clamp(value.toDouble(), 0.0, 2.0);
    } else if (key == QStringLiteral("dualAngleDeg")) {
        p.dualAngleDeg = std::clamp(value.toDouble(), -180.0, 180.0);
    } else if (key == QStringLiteral("dualAngleJitter")) {
        p.dualAngleJitter = std::clamp(value.toDouble(), 0.0, 1.0);
    } else if (key == QStringLiteral("dualAspectRatio")) {
        p.dualAspectRatio = std::clamp(value.toDouble(), 0.12, 1.0);
    } else if (key == QStringLiteral("dualFlipX")) {
        p.dualFlipX = value.toBool();
    } else if (key == QStringLiteral("dualRandomFlipX")) {
        p.dualRandomFlipX = value.toBool();
    } else if (key == QStringLiteral("dualRandomFlipY")) {
        p.dualRandomFlipY = value.toBool();
    } else if (key == QStringLiteral("dualBothAxes")) {
        p.dualBothAxes = value.toBool();
    } else if (key == QStringLiteral("dualCount")) {
        p.dualCount = std::clamp(value.toInt(), 1, 6);
    }

    applyCurrentPreset();
    if (!isFactoryPresetId(p.id)) {
        saveUserPresetsToDisk();
    }
    emit brushChanged();
}

void CanvasViewportItem::resetActiveBrushToFactory() {
    if (m_activePresetIndex < 0 || m_activePresetIndex >= static_cast<int>(m_presets.size())) return;
    auto& cur = m_presets[static_cast<std::size_t>(m_activePresetIndex)];
    for (const auto& fp : m_factoryPresets) {
        if (fp.id == cur.id) {
            cur = fp;
            selectPreset(m_activePresetIndex);
            saveUserPresetsToDisk();
            m_statusText = QStringLiteral("Pincel restablecido: %1").arg(QString::fromStdString(cur.name));
            emit telemetryChanged();
            return;
        }
    }
    if (restoreBrushDefaults(cur)) {
        selectPreset(m_activePresetIndex);
        saveUserPresetsToDisk();
        m_statusText = QStringLiteral("Pincel importado restablecido: %1").arg(QString::fromStdString(cur.name));
        emit telemetryChanged();
        return;
    }
    cur.canvasAbsorption = 1.0;
    cur.tipGrainScale = 1.0;
    cur.tipGrainContrast = 1.0;
    cur.tipGrainBrightness = 0.0;
    cur.textureBlendMode = TextureBlendMode::LinearHeight;
    cur.grainMode = GrainMode::Texturized;
    cur.softTexturing = true;
    cur.textureDepth = 1.0;
    cur.textureMinDepth = 0.0;
    cur.textureDepthJitter = 0.0;
    cur.texturePressureDepth = false;
    cur.scatterRatio = 0.0;
    cur.rotationJitter = 0.0;
    cur.sizeJitter = 0.0;
    cur.opacityJitter = 0.0;
    selectPreset(m_activePresetIndex);
    saveUserPresetsToDisk();
    m_statusText = QStringLiteral("Pincel restablecido: %1").arg(QString::fromStdString(cur.name));
    emit telemetryChanged();
}

bool CanvasViewportItem::duplicateActiveBrush(const QString& newName) {
    if (m_activePresetIndex < 0 || m_activePresetIndex >= static_cast<int>(m_presets.size())) return false;
    BrushPreset copy = m_presets[static_cast<std::size_t>(m_activePresetIndex)];
    copy.baseSizePx = m_activeBrushSizePx;
    copy.opacity = m_activeOpacity;
    copy.flow = m_activeFlow;
    copy.hardness = m_activeHardness;
    copy.isEraser = m_eraserMode;

    QString clean = newName.trimmed();
    if (clean.isEmpty()) {
        clean = QString::fromStdString(copy.name) + QStringLiteral(" (Copia)");
    }
    copy.name = clean.toStdString();
    copy.category = "Personalizado";
    copy.id = "custom_" + std::to_string(QDateTime::currentMSecsSinceEpoch());
    copy.backendType = "UserSavedV3";
    captureBrushDefaults(copy);

    m_presets.push_back(std::move(copy));
    saveUserPresetsToDisk();
    selectPreset(static_cast<int>(m_presets.size()) - 1);
    m_statusText = QStringLiteral("Copia guardada: %1").arg(clean);
    emit brushChanged();
    emit telemetryChanged();
    return true;
}

QString CanvasViewportItem::pendingImportGroup() const {
    const QString g = QString::fromStdString(m_pendingImportBatch.groupName).trimmed();
    return g.isEmpty() ? QStringLiteral("Usuario") : g;
}

QVariantList CanvasViewportItem::pendingImportBatch() const {
    QVariantList out;
    for (int i = 0; i < static_cast<int>(m_pendingImportBatch.presets.size()); ++i) {
        const auto& p = m_pendingImportBatch.presets[static_cast<std::size_t>(i)];
        QVariantMap m;
        m.insert(QStringLiteral("index"), i);
        m.insert(QStringLiteral("name"), QString::fromStdString(p.name));
        m.insert(QStringLiteral("category"), QString::fromStdString(p.category.empty() ? "Usuario" : p.category));
        m.insert(QStringLiteral("family"), QString::fromLatin1(toString(p.family)));
        m.insert(QStringLiteral("sizePx"), std::round(p.baseSizePx));
        m.insert(QStringLiteral("hasCustomTip"), p.customTipWidth > 0 && p.customTipHeight > 0);
        m.insert(QStringLiteral("hasCustomGrain"), p.customGrainWidth > 0 && p.customGrainHeight > 0);
        m.insert(QStringLiteral("dualBrushEnabled"), p.dualBrushEnabled);
        m.insert(QStringLiteral("sourceFormat"), QString::fromStdString(m_pendingImportBatch.sourceFormat));
        out.push_back(m);
    }
    return out;
}

bool CanvasViewportItem::importFromPendingBatch(int index, const QString& targetGroup) {
    if (index < 0 || index >= static_cast<int>(m_pendingImportBatch.presets.size())) return false;
    BrushPreset p = m_pendingImportBatch.presets[static_cast<std::size_t>(index)];
    const QString overrideGroup = targetGroup.trimmed();
    if (!overrideGroup.isEmpty()) {
        p.category = overrideGroup.toStdString();
    } else if (p.category.empty()) {
        p.category = pendingImportGroup().toStdString();
    }
    m_presets.push_back(p);
    saveUserPresetsToDisk();
    selectPreset(static_cast<int>(m_presets.size()) - 1);

    if (index < static_cast<int>(m_pendingImportBatch.reports.size())) {
        m_lastExchangeReport = brushReportToVariantMap(m_pendingImportBatch.reports[static_cast<std::size_t>(index)]);
        emit exchangeReportReady();
    }
    m_statusText = QStringLiteral("Importado en «%1»: %2")
                       .arg(QString::fromStdString(p.category))
                       .arg(QString::fromStdString(p.name));
    emit brushChanged();
    emit telemetryChanged();
    return true;
}

int CanvasViewportItem::importAllPendingBatch(const QString& targetGroup) {
    if (m_pendingImportBatch.presets.empty()) return 0;
    const QString overrideGroup = targetGroup.trimmed();
    const QString resolvedGroup = overrideGroup.isEmpty() ? pendingImportGroup() : overrideGroup;
    const int firstNewIndex = static_cast<int>(m_presets.size());
    int count = 0;
    for (auto p : m_pendingImportBatch.presets) {
        if (!overrideGroup.isEmpty() || p.category.empty()) {
            p.category = resolvedGroup.toStdString();
        }
        m_presets.push_back(std::move(p));
        ++count;
    }
    m_pendingImportBatch.presets.clear();
    m_pendingImportBatch.reports.clear();
    m_pendingImportBatch.groupName.clear();
    saveUserPresetsToDisk();
    selectPreset(firstNewIndex);
    emit pendingImportBatchChanged();
    m_statusText = QStringLiteral("Importados %1 pinceles en «%2»")
                       .arg(count)
                       .arg(resolvedGroup);
    emit brushChanged();
    emit telemetryChanged();
    return count;
}

bool CanvasViewportItem::setBrushCategory(int index, const QString& category) {
    if (index < 0 || index >= static_cast<int>(m_presets.size())) return false;
    QString clean = category.trimmed();
    if (clean.isEmpty()) clean = QStringLiteral("Usuario");
    auto& p = m_presets[static_cast<std::size_t>(index)];
    p.category = clean.toStdString();
    saveUserPresetsToDisk();
    m_statusText = QStringLiteral("Pincel «%1» movido a «%2»")
                       .arg(QString::fromStdString(p.name))
                       .arg(clean);
    emit brushChanged();
    emit telemetryChanged();
    return true;
}

bool CanvasViewportItem::deleteBrush(int index) {
    if (index < 0 || index >= static_cast<int>(m_presets.size())) return false;
    if (m_presets.size() <= 1) {
        m_statusText = QStringLiteral("Debe permanecer al menos un pincel activo");
        emit telemetryChanged();
        return false;
    }

    const BrushPreset removed = m_presets[static_cast<std::size_t>(index)];
    const QString removedId = QString::fromStdString(removed.id);
    const QString removedName = QString::fromStdString(removed.name);
    if (isFactoryPresetId(removed.id) && !m_deletedFactoryIds.contains(removedId)) {
        m_deletedFactoryIds.push_back(removedId);
    }

    m_presets.erase(m_presets.begin() + index);

    QVariantList updatedRecent;
    for (const auto& rv : m_recentBrushes) {
        const int idx = rv.toInt();
        if (idx == index) continue;
        updatedRecent.push_back(idx > index ? (idx - 1) : idx);
    }
    m_recentBrushes = updatedRecent;

    if (m_activePresetIndex == index) {
        m_activePresetIndex = std::clamp(index, 0, static_cast<int>(m_presets.size()) - 1);
    } else if (m_activePresetIndex > index) {
        --m_activePresetIndex;
    }
    if (m_recentBrushes.isEmpty()) {
        m_recentBrushes.prepend(m_activePresetIndex);
    }

    const auto& cur = m_presets[static_cast<std::size_t>(m_activePresetIndex)];
    m_activeBrushSizePx = cur.baseSizePx;
    m_activeOpacity = cur.opacity;
    m_activeFlow = cur.flow;
    m_activeHardness = cur.hardness;
    m_eraserMode = cur.isEraser;
    m_eyedropperMode = false;

    applyCurrentPreset();
    saveUserPresetsToDisk();
    m_statusText = QStringLiteral("Pincel eliminado: %1").arg(removedName);
    emit brushChanged();
    emit telemetryChanged();
    return true;
}

bool CanvasViewportItem::importBrushWithDialog(const QString& targetGroup) {
    m_autosaveTimer.stop();
    const QString path = NativeFileDialogs::openBrushFile(window());
    m_autosaveTimer.start();
    if (path.isEmpty()) return false;

    BrushImportBatch batch = BrushImporter::importBatchFromFile(path.toStdString());
    if (!batch.success || batch.presets.empty()) {
        PresetCompatibilityReport rep{};
        rep.success = false;
        rep.sourceFormat = batch.sourceFormat;
        rep.presetName = QFileInfo(path).completeBaseName().toStdString();
        rep.errorMessage = batch.errorMessage.empty() ? "No se pudo importar el pincel" : batch.errorMessage;
        m_lastExchangeReport = brushReportToVariantMap(rep);
        emit exchangeReportReady();
        m_statusText = QString::fromStdString(rep.errorMessage);
        emit telemetryChanged();
        return false;
    }

    const QString overrideGroup = targetGroup.trimmed();
    if (!overrideGroup.isEmpty()) {
        batch.groupName = overrideGroup.toStdString();
        for (auto& pr : batch.presets) {
            pr.category = batch.groupName;
        }
    }

    if (batch.presets.size() == 1) {
        BrushPreset single = std::move(batch.presets.front());
        if (single.category.empty()) single.category = "Usuario";
        const PresetCompatibilityReport rep =
            !batch.reports.empty() ? batch.reports.front() : PresetCompatibilityReport{true};
        m_lastExchangeReport = brushReportToVariantMap(rep);
        emit exchangeReportReady();

        const QString groupLabel = QString::fromStdString(single.category);
        m_presets.push_back(std::move(single));
        saveUserPresetsToDisk();
        selectPreset(static_cast<int>(m_presets.size()) - 1);
        m_statusText = QStringLiteral("Pincel importado en «%1»: %2")
                           .arg(groupLabel)
                           .arg(QString::fromStdString(rep.presetName));
        emit brushChanged();
        emit telemetryChanged();
        return true;
    }

    m_pendingImportBatch = std::move(batch);
    emit pendingImportBatchChanged();
    emit brushPackReady();
    m_statusText = QStringLiteral("Paquete «%1» (%2) con %3 pinceles listo")
                       .arg(pendingImportGroup())
                       .arg(QString::fromStdString(m_pendingImportBatch.sourceFormat))
                       .arg(m_pendingImportBatch.presets.size());
    emit telemetryChanged();
    return true;
}

void CanvasViewportItem::showActiveBrushReport() {
    if (m_activePresetIndex < 0 || m_activePresetIndex >= static_cast<int>(m_presets.size())) return;
    InputCapabilities caps{};
    caps.hasPressure = true;
    caps.hasTiltX = true;
    caps.hasTiltY = true;
    caps.hasAzimuth = true;
    caps.hasTwist = false;
    const PresetCompatibilityReport rep =
        BrushEngine::buildCompatibilityReport(m_presets[static_cast<std::size_t>(m_activePresetIndex)], caps);
    m_lastExchangeReport = brushReportToVariantMap(rep);
    emit exchangeReportReady();
}

int CanvasViewportItem::paperSurfaceType() const noexcept {
    return static_cast<int>(activeDoc().paperSurfaceType());
}

qreal CanvasViewportItem::paperGrainScale() const noexcept {
    return activeDoc().paperGrainScale();
}

qreal CanvasViewportItem::paperGrainStrength() const noexcept {
    return activeDoc().paperGrainStrength();
}

qreal CanvasViewportItem::paperContrast() const noexcept {
    return activeDoc().paperContrast();
}

qreal CanvasViewportItem::paperBrightness() const noexcept {
    return activeDoc().paperBrightness();
}

bool CanvasViewportItem::paperVisible() const noexcept {
    return activeDoc().isPaperVisible();
}

bool CanvasViewportItem::physicalSupportLocked() const noexcept {
    return activeDoc().isPhysicalSupportLocked();
}

QString CanvasViewportItem::customSurfaceName() const {
    return QString::fromStdString(activeDoc().metadata().customSurfaceName);
}

bool CanvasViewportItem::customSurfaceApproximated() const noexcept {
    return activeDoc().isCustomSurfaceApproximatedFromRgb();
}

bool CanvasViewportItem::paperVisualEnabled() const noexcept {
    return activeDoc().paperVisualEnabled();
}

QString CanvasViewportItem::paperVisualSurfaceKey() const {
    return QString::fromStdString(activeDoc().paperVisualSurfaceKey());
}

qreal CanvasViewportItem::paperVisualScale() const noexcept {
    return activeDoc().paperVisualScale();
}

qreal CanvasViewportItem::paperVisualStrength() const noexcept {
    return activeDoc().paperVisualStrength();
}

qreal CanvasViewportItem::paperVisualContrast() const noexcept {
    return activeDoc().paperVisualContrast();
}

qreal CanvasViewportItem::paperVisualBrightness() const noexcept {
    return activeDoc().paperVisualBrightness();
}

void CanvasViewportItem::setPaperSurface(int type) {
    const int clamped = std::clamp(type, 0, 6);
    auto& doc = activeDoc();
    if (!doc.setPaperSurface(static_cast<PaperSurfaceType>(clamped),
                             doc.paperGrainScale(),
                             doc.paperGrainStrength())) {
        m_statusText = QStringLiteral("Soporte físico bloqueado tras el primer trazo; ajusta solo la apariencia visual");
        emit telemetryChanged();
        return;
    }
    triggerCompositeSync(true);
    syncBrushPreview();
    m_statusText = QStringLiteral("Soporte físico: %1").arg(QString::fromUtf8(displayName(static_cast<PaperSurfaceType>(clamped))));
    emit documentChanged();
    emit tabsChanged();
    emit telemetryChanged();
}

void CanvasViewportItem::setPaperGrainScale(qreal scale) {
    auto& doc = activeDoc();
    if (!doc.setPaperCalibration(scale, doc.paperGrainStrength(), doc.paperContrast(), doc.paperBrightness())) {
        m_statusText = QStringLiteral("Soporte físico bloqueado tras el primer trazo");
        emit telemetryChanged();
        return;
    }
    if (doc.paperSurfaceType() != PaperSurfaceType::None) {
        m_deferredCompositeTimer.start(90);
    }
    syncBrushPreview();
    emit documentChanged();
}

void CanvasViewportItem::setPaperGrainStrength(qreal strength) {
    auto& doc = activeDoc();
    if (!doc.setPaperCalibration(doc.paperGrainScale(), strength, doc.paperContrast(), doc.paperBrightness())) {
        m_statusText = QStringLiteral("Soporte físico bloqueado tras el primer trazo");
        emit telemetryChanged();
        return;
    }
    if (doc.paperSurfaceType() != PaperSurfaceType::None) {
        m_deferredCompositeTimer.start(90);
    }
    syncBrushPreview();
    emit documentChanged();
}

void CanvasViewportItem::setPaperContrast(qreal contrast) {
    auto& doc = activeDoc();
    if (!doc.setPaperCalibration(doc.paperGrainScale(), doc.paperGrainStrength(), contrast, doc.paperBrightness())) {
        m_statusText = QStringLiteral("Soporte físico bloqueado tras el primer trazo");
        emit telemetryChanged();
        return;
    }
    if (doc.paperSurfaceType() != PaperSurfaceType::None) {
        m_deferredCompositeTimer.start(90);
    }
    syncBrushPreview();
    emit documentChanged();
}

void CanvasViewportItem::setPaperBrightness(qreal brightness) {
    auto& doc = activeDoc();
    if (!doc.setPaperCalibration(doc.paperGrainScale(), doc.paperGrainStrength(), doc.paperContrast(), brightness)) {
        m_statusText = QStringLiteral("Soporte físico bloqueado tras el primer trazo");
        emit telemetryChanged();
        return;
    }
    if (doc.paperSurfaceType() != PaperSurfaceType::None) {
        m_deferredCompositeTimer.start(90);
    }
    syncBrushPreview();
    emit documentChanged();
}

bool CanvasViewportItem::importCustomPaperImageWithDialog(bool makeSeamless) {
    auto& doc = activeDoc();
    if (doc.isPhysicalSupportLocked()) {
        m_statusText = QStringLiteral("No se puede cambiar la textura física de un lienzo con trazos");
        emit telemetryChanged();
        return false;
    }
    m_autosaveTimer.stop();
    const QString selectedPath = NativeFileDialogs::openImageLayerFile(window());
    m_autosaveTimer.start();
    if (selectedPath.isEmpty()) return false;

    QImage img(selectedPath);
    if (img.isNull()) {
        m_statusText = QStringLiteral("No se pudo leer la imagen de textura");
        emit telemetryChanged();
        return false;
    }
    img = img.convertToFormat(QImage::Format_RGBA8888);
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(img.width()) * static_cast<std::size_t>(img.height()) * 4ULL);
    for (int y = 0; y < img.height(); ++y) {
        std::memcpy(rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(img.width()) * 4ULL,
                    img.constScanLine(y),
                    static_cast<std::size_t>(img.width()) * 4ULL);
    }

    bool approxRgb = false;
    const QFileInfo fi(selectedPath);
    if (!doc.importCustomPaperImageRgba(img.width(),
                                        img.height(),
                                        rgba.data(),
                                        fi.completeBaseName().toStdString(),
                                        makeSeamless,
                                        &approxRgb)) {
        m_statusText = QStringLiteral("Error importando textura personalizada (mínimo 4×4 px)");
        emit telemetryChanged();
        return false;
    }

    triggerCompositeSync(true);
    syncBrushPreview();
    m_statusText = approxRgb
        ? QStringLiteral("Textura '%1' importada (grano aproximado desde luminancia RGB)").arg(fi.fileName())
        : QStringLiteral("Textura personalizada '%1' cargada").arg(fi.fileName());
    emit documentChanged();
    emit tabsChanged();
    emit telemetryChanged();
    return true;
}

bool CanvasViewportItem::clearCustomPaperTexture() {
    auto& doc = activeDoc();
    if (!doc.clearCustomPaperTexture()) {
        m_statusText = QStringLiteral("Soporte físico bloqueado tras el primer trazo");
        emit telemetryChanged();
        return false;
    }
    triggerCompositeSync(true);
    syncBrushPreview();
    emit documentChanged();
    emit tabsChanged();
    return true;
}

void CanvasViewportItem::togglePaperVisible() {
    auto& doc = activeDoc();
    if (doc.setPaperVisible(!doc.isPaperVisible())) {
        triggerCompositeSync(true);
        syncBrushPreview();
        emit layersChanged();
        emit documentChanged();
    }
}

void CanvasViewportItem::setVisualPaperEnabled(bool enabled) {
    activeDoc().setVisualPaperEnabled(enabled);
    triggerCompositeSync(true);
    emit documentChanged();
}

void CanvasViewportItem::setVisualPaperSurfaceKey(const QString& key) {
    activeDoc().setVisualPaperSurface(key.toStdString());
    triggerCompositeSync(true);
    emit documentChanged();
}

void CanvasViewportItem::setVisualPaperScale(qreal scale) {
    auto& doc = activeDoc();
    doc.setVisualPaperCalibration(scale, doc.paperVisualStrength(), doc.paperVisualContrast(), doc.paperVisualBrightness());
    m_deferredCompositeTimer.start(90);
    emit documentChanged();
}

void CanvasViewportItem::setVisualPaperStrength(qreal strength) {
    auto& doc = activeDoc();
    doc.setVisualPaperCalibration(doc.paperVisualScale(), strength, doc.paperVisualContrast(), doc.paperVisualBrightness());
    m_deferredCompositeTimer.start(90);
    emit documentChanged();
}

void CanvasViewportItem::setVisualPaperContrast(qreal contrast) {
    auto& doc = activeDoc();
    doc.setVisualPaperCalibration(doc.paperVisualScale(), doc.paperVisualStrength(), contrast, doc.paperVisualBrightness());
    m_deferredCompositeTimer.start(90);
    emit documentChanged();
}

void CanvasViewportItem::setVisualPaperBrightness(qreal brightness) {
    auto& doc = activeDoc();
    doc.setVisualPaperCalibration(doc.paperVisualScale(), doc.paperVisualStrength(), doc.paperVisualContrast(), brightness);
    m_deferredCompositeTimer.start(90);
    emit documentChanged();
}

void CanvasViewportItem::resetCamera() {
    auto& tab = activeTab();
    const auto& doc = activeDoc();
    const qreal w = static_cast<qreal>(doc.widthPx());
    const qreal h = static_cast<qreal>(doc.heightPx());
    const qreal zx = (width() > 64.0) ? ((width() * 0.80) / w) : 0.55;
    const qreal zy = (height() > 64.0) ? ((height() * 0.80) / h) : 0.55;
    tab.zoom = std::clamp(std::min(zx, zy), 0.10, 2.0);
    tab.panX = 0.0;
    tab.panY = 0.0;
    tab.rotationDeg = 0.0;
    tab.mirrorView = false;
    emit viewChanged();
    emit rulerChanged();
    update();
}

int CanvasViewportItem::rulerType() const noexcept { return static_cast<int>(activeTab().ruler.type); }
qreal CanvasViewportItem::rulerAngleDeg() const noexcept { return activeTab().ruler.angleDeg; }
int CanvasViewportItem::rulerSymmetryAxes() const noexcept { return activeTab().ruler.symmetryAxes; }
bool CanvasViewportItem::rulerConcentric() const noexcept { return activeTab().ruler.concentricEllipse; }

void CanvasViewportItem::setRulerType(int type) {
    auto& tab = activeTab();
    const int clamped = std::clamp(type, 0, 4);
    tab.ruler.type = static_cast<RulerType>(clamped);
    tab.ruler.enabled = (clamped != 0);
    activeDoc().setRulerSpec(tab.ruler);
    m_statusText = QStringLiteral("Regla activa: %1").arg(QString::fromLatin1(toString(tab.ruler.type)));
    emit rulerChanged();
    emit telemetryChanged();
}

void CanvasViewportItem::setRulerAngleDeg(qreal angleDeg) {
    auto& tab = activeTab();
    tab.ruler.angleDeg = std::clamp(angleDeg, -180.0, 180.0);
    activeDoc().setRulerSpec(tab.ruler);
    emit rulerChanged();
}

void CanvasViewportItem::setRulerSymmetryAxes(int axes) {
    auto& tab = activeTab();
    tab.ruler.symmetryAxes = std::clamp(axes, 1, 8);
    activeDoc().setRulerSpec(tab.ruler);
    emit rulerChanged();
}

void CanvasViewportItem::setRulerConcentric(bool enabled) {
    auto& tab = activeTab();
    tab.ruler.concentricEllipse = enabled;
    activeDoc().setRulerSpec(tab.ruler);
    emit rulerChanged();
}

void CanvasViewportItem::centerRulerInView() {
    auto& tab = activeTab();
    const auto& doc = activeDoc();
    double docX = doc.widthPx() * 0.5;
    double docY = doc.heightPx() * 0.5;
    if (width() > 32.0 && height() > 32.0) {
        itemToDoc(width() * 0.5, height() * 0.5, docX, docY);
    }
    tab.ruler.anchorX = docX;
    tab.ruler.anchorY = docY;
    activeDoc().setRulerSpec(tab.ruler);
    m_statusText = QStringLiteral("Centro de regla movido al centro de la vista");
    emit rulerChanged();
    emit telemetryChanged();
}

QVariantMap CanvasViewportItem::rulerGuides() const {
    QVariantMap result;
    const auto& doc = activeDoc();
    std::vector<GuideSegment> segs;
    std::vector<GuideEllipse> ells;
    doc.rulerSystem().buildVisualGuides(doc.widthPx(), doc.heightPx(), segs, ells);

    QVariantList segList;
    for (const auto& s : segs) {
        double x1 = 0.0, y1 = 0.0, x2 = 0.0, y2 = 0.0;
        docToItem(s.x1, s.y1, x1, y1);
        docToItem(s.x2, s.y2, x2, y2);
        QVariantMap m;
        m.insert(QStringLiteral("x1"), x1);
        m.insert(QStringLiteral("y1"), y1);
        m.insert(QStringLiteral("x2"), x2);
        m.insert(QStringLiteral("y2"), y2);
        m.insert(QStringLiteral("primary"), s.primary);
        segList.push_back(m);
    }

    QVariantList ellList;
    for (const auto& e : ells) {
        QVariantList pts;
        const double rad = e.angleDeg * kPi / 180.0;
        const double ca = std::cos(rad);
        const double sa = std::sin(rad);
        constexpr int kSteps = 64;
        for (int i = 0; i <= kSteps; ++i) {
            const double t = (static_cast<double>(i) / static_cast<double>(kSteps)) * (2.0 * kPi);
            const double lx = e.rx * std::cos(t);
            const double ly = e.ry * std::sin(t);
            const double dx = e.cx + lx * ca - ly * sa;
            const double dy = e.cy + lx * sa + ly * ca;
            double ix = 0.0, iy = 0.0;
            docToItem(dx, dy, ix, iy);
            QVariantMap p;
            p.insert(QStringLiteral("x"), ix);
            p.insert(QStringLiteral("y"), iy);
            pts.push_back(p);
        }
        ellList.push_back(pts);
    }

    double ax = 0.0, ay = 0.0;
    docToItem(activeTab().ruler.anchorX, activeTab().ruler.anchorY, ax, ay);
    result.insert(QStringLiteral("segments"), segList);
    result.insert(QStringLiteral("ellipses"), ellList);
    result.insert(QStringLiteral("anchorX"), ax);
    result.insert(QStringLiteral("anchorY"), ay);
    result.insert(QStringLiteral("active"), doc.rulerSystem().isActive());
    return result;
}

QVariantList CanvasViewportItem::tabsModel() const {
    QVariantList out;
    for (int i = 0; i < static_cast<int>(m_tabs.size()); ++i) {
        const auto& t = m_tabs[static_cast<std::size_t>(i)];
        QVariantMap row;
        row.insert(QStringLiteral("index"), i);
        row.insert(QStringLiteral("name"), QString::fromStdString(t.doc->metadata().name));
        row.insert(QStringLiteral("dirty"), t.doc->hasUnsavedChanges());
        row.insert(QStringLiteral("active"), i == m_activeTabIndex);
        row.insert(QStringLiteral("filePath"), QString::fromStdString(t.doc->currentFilePath()));
        out.push_back(row);
    }
    return out;
}

void CanvasViewportItem::emitActiveDocumentState(bool fullTextureUpload) {
    if (fullTextureUpload) {
        triggerCompositeSync(true);
    }
    ++m_thumbnailRevision;
    emit tabsChanged();
    emit viewChanged();
    emit rulerChanged();
    emit layersChanged();
    emit flipbookChanged();
    emit documentChanged();
    emit splitChanged();
    syncBrushPreview();
    refreshTelemetryText();
    update();
}

void CanvasViewportItem::newDocumentTab(int widthPx, int heightPx, const QString& name, const QString& paperHex, int paperSurfaceType) {
    m_flipbookPlaying = false;
    m_flipbookTimer.stop();

    const QColor pc(paperHex);
    const ColorRGBA8 paper = pc.isValid()
        ? ColorRGBA8{static_cast<std::uint8_t>(pc.red()), static_cast<std::uint8_t>(pc.green()), static_cast<std::uint8_t>(pc.blue()), 255}
        : ColorRGBA8{246, 244, 238, 255};

    DocumentTab tab{};
    const QString docTitle = name.trimmed().isEmpty()
        ? QStringLiteral("Lienzo %1").arg(static_cast<int>(m_tabs.size()) + 1)
        : name.trimmed();
    const PaperSurfaceType initSurf = static_cast<PaperSurfaceType>(std::clamp(paperSurfaceType, 0, 5));
    tab.doc = std::make_shared<CanvasDocument>(widthPx, heightPx, docTitle.toStdString());
    tab.doc->newDocument(widthPx, heightPx, docTitle.toStdString(), paper, initSurf);
    tab.ruler.anchorX = tab.doc->widthPx() * 0.5;
    tab.ruler.anchorY = tab.doc->heightPx() * 0.5;
    tab.doc->setRulerSpec(tab.ruler);

    m_tabs.push_back(std::move(tab));
    m_activeTabIndex = static_cast<int>(m_tabs.size()) - 1;
    resetCamera();
    activeTab().initialFitDone = true;
    m_statusText = QStringLiteral("Nuevo lienzo: %1 (%2×%3)").arg(docTitle).arg(widthPx).arg(heightPx);
    emitActiveDocumentState(true);
}

void CanvasViewportItem::switchTab(int index) {
    if (index < 0 || index >= static_cast<int>(m_tabs.size()) || index == m_activeTabIndex) return;
    m_flipbookPlaying = false;
    m_flipbookTimer.stop();
    m_activeTabIndex = index;
    if (!activeTab().initialFitDone && width() > 64.0 && height() > 64.0) {
        activeTab().initialFitDone = true;
        resetCamera();
    }
    m_statusText = QStringLiteral("Proyecto activo: %1").arg(documentName());
    emitActiveDocumentState(true);
}

void CanvasViewportItem::closeTab(int index) {
    if (index < 0 || index >= static_cast<int>(m_tabs.size())) return;
    m_flipbookPlaying = false;
    m_flipbookTimer.stop();
    if (m_tabs.size() <= 1) {
        newDocument(2048, 1280, QStringLiteral("Ilustracion 1"));
        return;
    }
    m_tabs.erase(m_tabs.begin() + index);
    if (m_activeTabIndex >= static_cast<int>(m_tabs.size())) {
        m_activeTabIndex = static_cast<int>(m_tabs.size()) - 1;
    } else if (m_activeTabIndex > index) {
        --m_activeTabIndex;
    }
    emitActiveDocumentState(true);
}

void CanvasViewportItem::loadWorkspaceMetadata() {
    m_vaultMetaMap.clear();
    if (m_vaultFolderPath.isEmpty()) return;
    QFile f(m_vaultFolderPath + QStringLiteral("/workspace.json"));
    if (!f.open(QIODevice::ReadOnly)) return;

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;
    const QJsonObject root = doc.object();
    const QJsonObject projects = root.value(QStringLiteral("projects")).toObject();
    for (auto it = projects.constBegin(); it != projects.constEnd(); ++it) {
        const QJsonObject obj = it.value().toObject();
        VaultMeta meta{};
        meta.pinned = obj.value(QStringLiteral("pinned")).toBool(false);
        const QString cat = obj.value(QStringLiteral("category")).toString();
        if (cat == QStringLiteral("Personajes") || cat == QStringLiteral("Estudios") || cat == QStringLiteral("Pruebas")) {
            meta.category = cat;
        } else {
            meta.category = defaultCategoryForName(it.key());
        }
        meta.sortOrder = obj.value(QStringLiteral("order")).toInt(100000);
        m_vaultMetaMap.insert(it.key(), meta);
    }
}

void CanvasViewportItem::saveWorkspaceMetadata() const {
    if (m_vaultFolderPath.isEmpty()) return;
    QJsonObject projects;
    for (auto it = m_vaultMetaMap.constBegin(); it != m_vaultMetaMap.constEnd(); ++it) {
        QJsonObject obj;
        obj.insert(QStringLiteral("pinned"), it.value().pinned);
        obj.insert(QStringLiteral("category"), it.value().category);
        obj.insert(QStringLiteral("order"), it.value().sortOrder);
        projects.insert(it.key(), obj);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("projects"), projects);

    QFile f(m_vaultFolderPath + QStringLiteral("/workspace.json"));
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    }
}

void CanvasViewportItem::scanVaultDirectory() {
    m_vaultFiles.clear();
    if (m_vaultFolderPath.isEmpty()) return;
    QDir dir(m_vaultFolderPath);
    if (!dir.exists()) return;

    const QFileInfoList entries = dir.entryInfoList(
        QStringList{QStringLiteral("*.canvas")},
        QDir::Files | QDir::Readable,
        QDir::Time);

    const QString query = m_vaultSearchQuery.trimmed();
    int nextDefaultOrder = 0;
    for (const auto& fi : entries) {
        const QString fileName = fi.fileName();
        VaultMeta meta{};
        if (m_vaultMetaMap.contains(fileName)) {
            meta = m_vaultMetaMap.value(fileName);
        } else {
            meta.category = defaultCategoryForName(fi.completeBaseName());
            meta.sortOrder = 10000 + nextDefaultOrder;
        }
        ++nextDefaultOrder;

        if (!query.isEmpty() && !fi.completeBaseName().contains(query, Qt::CaseInsensitive)) {
            continue;
        }
        VaultEntry ve{};
        ve.name = fi.completeBaseName();
        ve.fileName = fileName;
        ve.path = fi.absoluteFilePath();
        ve.modifiedText = fi.lastModified().toString(QStringLiteral("dd/MM HH:mm"));
        ve.sizeKB = std::max<qint64>(1, fi.size() / 1024);
        ve.pinned = meta.pinned;
        ve.category = meta.category;
        ve.sortOrder = meta.sortOrder;
        m_vaultFiles.push_back(std::move(ve));
    }

    std::stable_sort(m_vaultFiles.begin(), m_vaultFiles.end(), [](const VaultEntry& a, const VaultEntry& b) {
        return a.sortOrder < b.sortOrder;
    });
}

QVariantList CanvasViewportItem::vaultFilesModel() const {
    QVariantList out;
    const QString activePath = currentFilePath();
    QString splitPath;
    if (m_splitPeer && m_splitPeer->m_splitDoc) {
        splitPath = QString::fromStdString(m_splitPeer->m_splitDoc->currentFilePath());
    }

    for (const auto& ve : m_vaultFiles) {
        QVariantMap m;
        m.insert(QStringLiteral("name"), ve.name);
        m.insert(QStringLiteral("path"), ve.path);
        m.insert(QStringLiteral("modified"), ve.modifiedText);
        m.insert(QStringLiteral("sizeKB"), ve.sizeKB);
        m.insert(QStringLiteral("pinned"), ve.pinned);
        m.insert(QStringLiteral("category"), ve.category);
        m.insert(QStringLiteral("active"), !activePath.isEmpty() && QFileInfo(activePath) == QFileInfo(ve.path));
        m.insert(QStringLiteral("isSplit"), !splitPath.isEmpty() && QFileInfo(splitPath) == QFileInfo(ve.path));
        out.push_back(m);
    }
    return out;
}

void CanvasViewportItem::setVaultSearchQuery(const QString& q) {
    if (m_vaultSearchQuery == q) return;
    m_vaultSearchQuery = q;
    scanVaultDirectory();
    emit vaultChanged();
}

void CanvasViewportItem::refreshVaultFiles() {
    scanVaultDirectory();
    emit vaultChanged();
}

void CanvasViewportItem::pickVaultFolder() {
    m_autosaveTimer.stop();
    const QString folder = NativeFileDialogs::pickVaultFolder(window(), m_vaultFolderPath);
    m_autosaveTimer.start();
    if (folder.isEmpty()) return;
    m_vaultFolderPath = folder;
    loadWorkspaceMetadata();
    scanVaultDirectory();
    m_statusText = QStringLiteral("Espacio cambiado a %1").arg(QFileInfo(folder).fileName());
    emit vaultChanged();
    emit telemetryChanged();
}

void CanvasViewportItem::toggleProjectPinned(const QString& filePath) {
    const QString key = QFileInfo(filePath).fileName();
    if (key.isEmpty()) return;
    VaultMeta meta = m_vaultMetaMap.value(key, VaultMeta{false, defaultCategoryForName(key), 10000});
    meta.pinned = !meta.pinned;
    m_vaultMetaMap.insert(key, meta);
    saveWorkspaceMetadata();
    scanVaultDirectory();
    emit vaultChanged();
}

void CanvasViewportItem::cycleProjectCategory(const QString& filePath) {
    const QString key = QFileInfo(filePath).fileName();
    if (key.isEmpty()) return;
    VaultMeta meta = m_vaultMetaMap.value(key, VaultMeta{false, defaultCategoryForName(key), 10000});
    if (meta.category == QStringLiteral("Personajes")) meta.category = QStringLiteral("Estudios");
    else if (meta.category == QStringLiteral("Estudios")) meta.category = QStringLiteral("Pruebas");
    else meta.category = QStringLiteral("Personajes");
    m_vaultMetaMap.insert(key, meta);
    saveWorkspaceMetadata();
    scanVaultDirectory();
    emit vaultChanged();
}

void CanvasViewportItem::moveProjectVirtualOrder(const QString& filePath, int delta) {
    const QString key = QFileInfo(filePath).fileName();
    if (key.isEmpty() || m_vaultFiles.size() < 2) return;

    int foundIdx = -1;
    for (int i = 0; i < static_cast<int>(m_vaultFiles.size()); ++i) {
        if (m_vaultFiles[static_cast<std::size_t>(i)].fileName == key) {
            foundIdx = i;
            break;
        }
    }
    if (foundIdx < 0) return;
    const int targetIdx = std::clamp(foundIdx + delta, 0, static_cast<int>(m_vaultFiles.size()) - 1);
    if (targetIdx == foundIdx) return;

    std::swap(m_vaultFiles[static_cast<std::size_t>(foundIdx)],
              m_vaultFiles[static_cast<std::size_t>(targetIdx)]);
    for (int i = 0; i < static_cast<int>(m_vaultFiles.size()); ++i) {
        const auto& ve = m_vaultFiles[static_cast<std::size_t>(i)];
        VaultMeta meta = m_vaultMetaMap.value(ve.fileName, VaultMeta{ve.pinned, ve.category, i});
        meta.sortOrder = i;
        m_vaultMetaMap.insert(ve.fileName, meta);
    }
    saveWorkspaceMetadata();
    scanVaultDirectory();
    emit vaultChanged();
}

bool CanvasViewportItem::openVaultFile(const QString& filePath) {
    const QFileInfo targetInfo(filePath);
    for (int i = 0; i < static_cast<int>(m_tabs.size()); ++i) {
        const QString tabPath = QString::fromStdString(m_tabs[static_cast<std::size_t>(i)].doc->currentFilePath());
        if (!tabPath.isEmpty() && QFileInfo(tabPath) == targetInfo) {
            switchTab(i);
            return true;
        }
    }

    DocumentTab tab{};
    if (m_splitPeer && m_splitPeer->m_splitDoc) {
        const QString splitPath = QString::fromStdString(m_splitPeer->m_splitDoc->currentFilePath());
        if (!splitPath.isEmpty() && QFileInfo(splitPath) == targetInfo) {
            tab.doc = m_splitPeer->m_splitDoc;
        }
    }

    if (!tab.doc) {
        tab.doc = std::make_shared<CanvasDocument>(2048, 1280, targetInfo.completeBaseName().toStdString());
        if (!tab.doc->openCanvasFile(filePath.toStdString())) {
            m_statusText = QStringLiteral("No se pudo abrir %1").arg(targetInfo.fileName());
            emit telemetryChanged();
            return false;
        }
    }
    tab.ruler.anchorX = tab.doc->widthPx() * 0.5;
    tab.ruler.anchorY = tab.doc->heightPx() * 0.5;
    tab.doc->setRulerSpec(tab.ruler);

    m_tabs.push_back(std::move(tab));
    m_activeTabIndex = static_cast<int>(m_tabs.size()) - 1;
    resetCamera();
    activeTab().initialFitDone = true;
    scanVaultDirectory();
    m_statusText = QStringLiteral("Proyecto abierto: %1").arg(targetInfo.completeBaseName());
    emit vaultChanged();
    emitActiveDocumentState(true);
    return true;
}

bool CanvasViewportItem::createVaultProject(int widthPx, int heightPx, const QString& name, const QString& paperHex, int paperSurfaceType) {
    QString cleanName = name.trimmed();
    if (cleanName.isEmpty()) cleanName = QStringLiteral("Boceto_%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("HHmmss")));
    QString safeFile = cleanName;
    safeFile.replace('/', '_').replace('\\', '_').replace(':', '_');
    const QString fullPath = m_vaultFolderPath + QStringLiteral("/") + safeFile + QStringLiteral(".canvas");

    newDocumentTab(widthPx, heightPx, cleanName, paperHex, paperSurfaceType);
    const bool saved = activeDoc().saveAsAtomic(fullPath.toStdString());
    scanVaultDirectory();
    emit vaultChanged();
    emit tabsChanged();
    emit documentChanged();
    if (saved) {
        m_statusText = QStringLiteral("Creado proyecto: %1.canvas").arg(safeFile);
        emit telemetryChanged();
    }
    return saved;
}

bool CanvasViewportItem::canUndo() const noexcept { return activeDoc().canUndo(); }
bool CanvasViewportItem::canRedo() const noexcept { return activeDoc().canRedo(); }
quint64 CanvasViewportItem::activeLayerId() const noexcept { return static_cast<quint64>(activeDoc().activeLayerId()); }
int CanvasViewportItem::docWidthPx() const noexcept { return activeDoc().logicalWidthPx(); }
int CanvasViewportItem::docHeightPx() const noexcept { return activeDoc().logicalHeightPx(); }
bool CanvasViewportItem::hasUnsavedChanges() const noexcept { return activeDoc().hasUnsavedChanges(); }

quint64 CanvasViewportItem::activeGroupId() const noexcept {
    const quint64 gid = activeTab().activeGroupId;
    if (gid == 0) return 0;
    const auto* g = activeDoc().findLayer(gid);
    return (g && g->node.kind == LayerKind::Group) ? gid : 0;
}

QString CanvasViewportItem::activeGroupName() const {
    const quint64 gid = activeGroupId();
    if (gid == 0) return {};
    const auto* g = activeDoc().findLayer(gid);
    return g ? QString::fromStdString(g->node.name) : QString{};
}

bool CanvasViewportItem::flipbookMode() const noexcept { return activeDoc().flipbookMode(); }
bool CanvasViewportItem::onionSkin() const noexcept { return activeDoc().onionSkin(); }

QString CanvasViewportItem::activeLayerName() const {
    const auto* l = activeDoc().activeLayer();
    return l ? QString::fromStdString(l->node.name) : QStringLiteral("Sin hoja");
}

QString CanvasViewportItem::layerBreadcrumb() const {
    const auto& doc = activeDoc();
    const auto* l = doc.activeLayer();
    if (!l) return QStringLiteral("Hojas");
    QStringList parts;
    std::uint64_t cur = l->node.id;
    for (int guard = 0; guard < 16; ++guard) {
        const auto* node = doc.findLayer(cur);
        if (!node) break;
        parts.prepend(QString::fromStdString(node->node.name));
        if (node->node.parentId == 0) break;
        cur = node->node.parentId;
    }
    return parts.join(QStringLiteral(" › "));
}

QString CanvasViewportItem::documentName() const {
    return QString::fromStdString(activeDoc().metadata().name);
}

QString CanvasViewportItem::currentFilePath() const {
    return QString::fromStdString(activeDoc().currentFilePath());
}

void CanvasViewportItem::setLayerSearchQuery(const QString& q) {
    if (m_layerSearchQuery == q) return;
    m_layerSearchQuery = q;
    emit layersChanged();
}

void CanvasViewportItem::setLayerFilterMode(const QString& mode) {
    if (m_layerFilterMode == mode) return;
    m_layerFilterMode = mode;
    emit layersChanged();
}

QVariantList CanvasViewportItem::topLayerTabsModel() const {
    QVariantList list;
    const auto& doc = activeDoc();
    const auto& ls = doc.layers();
    const quint64 targetGroup = activeGroupId();

    for (std::size_t i = 0; i < ls.size(); ++i) {
        const auto& l = ls[i];
        if (CanvasDocument::isBackgroundPaperLayer(l)) continue;
        if (l.node.parentId != targetGroup) continue;

        QVariantMap row;
        row.insert(QStringLiteral("id"), static_cast<quint64>(l.node.id));
        row.insert(QStringLiteral("name"), QString::fromStdString(l.node.name));
        row.insert(QStringLiteral("visible"), l.node.visible);
        row.insert(QStringLiteral("locked"), l.node.locked);
        row.insert(QStringLiteral("clipping"), l.node.clippingMask);
        row.insert(QStringLiteral("isGroup"), l.node.kind == LayerKind::Group);
        row.insert(QStringLiteral("opacity"), l.node.opacity);
        row.insert(QStringLiteral("holdFrames"), l.node.holdFrames);
        row.insert(QStringLiteral("blendMode"), QString::fromLatin1(toString(l.node.blendMode)));
        row.insert(QStringLiteral("active"), l.node.id == doc.activeLayerId());
        row.insert(QStringLiteral("thumbUrl"),
                   QStringLiteral("image://layerthumb/%1_%2").arg(l.node.id).arg(m_thumbnailRevision));
        list.push_back(row);
    }
    return list;
}

QVariantList CanvasViewportItem::layersModel() const {
    QVariantList list;
    const auto& doc = activeDoc();
    const auto& ls = doc.layers();
    const QString query = m_layerSearchQuery.trimmed();

    for (int i = static_cast<int>(ls.size()) - 1; i >= 0; --i) {
        const auto& l = ls[static_cast<std::size_t>(i)];

        if (query.isEmpty() && l.node.parentId != 0) {
            bool collapsedAncestor = false;
            std::uint64_t cur = l.node.parentId;
            for (int guard = 0; guard < 16; ++guard) {
                const auto* parent = doc.findLayer(cur);
                if (!parent) break;
                if (!parent->node.expanded) {
                    collapsedAncestor = true;
                    break;
                }
                if (parent->node.parentId == 0) break;
                cur = parent->node.parentId;
            }
            if (collapsedAncestor) continue;
        }

        const QString qName = QString::fromStdString(l.node.name);
        if (!query.isEmpty() && !qName.contains(query, Qt::CaseInsensitive)) {
            continue;
        }
        if (m_layerFilterMode == QStringLiteral("visible") && !l.node.visible) {
            continue;
        }
        if (m_layerFilterMode == QStringLiteral("locked") && !l.node.locked) {
            continue;
        }

        QVariantMap row;
        row.insert(QStringLiteral("id"), static_cast<quint64>(l.node.id));
        row.insert(QStringLiteral("name"), qName);
        row.insert(QStringLiteral("visible"), l.node.visible);
        row.insert(QStringLiteral("locked"), l.node.locked);
        row.insert(QStringLiteral("clipping"), l.node.clippingMask);
        row.insert(QStringLiteral("expanded"), l.node.expanded);
        row.insert(QStringLiteral("isGroup"), l.node.kind == LayerKind::Group);
        row.insert(QStringLiteral("isPaper"), CanvasDocument::isBackgroundPaperLayer(l));
        row.insert(QStringLiteral("depth"), doc.layerDepth(l.node.id));
        row.insert(QStringLiteral("opacity"), l.node.opacity);
        row.insert(QStringLiteral("holdFrames"), l.node.holdFrames);
        row.insert(QStringLiteral("blendMode"), QString::fromLatin1(toString(l.node.blendMode)));
        row.insert(QStringLiteral("active"), l.node.id == doc.activeLayerId());
        row.insert(QStringLiteral("thumbUrl"),
                   QStringLiteral("image://layerthumb/%1_%2").arg(l.node.id).arg(m_thumbnailRevision));
        list.push_back(row);
    }
    return list;
}

void CanvasViewportItem::triggerCompositeSync(bool forceFullSync) {
    auto& doc = activeDoc();
    if (forceFullSync) {
        doc.markAllCompositeDirty();
    }
    std::vector<TileDirtyUpload> dirty;
    doc.syncComposite(dirty, true);

    if (forceFullSync) {
        m_needsFullUpload = true;
        m_pendingDirty.clear();
        update();
    } else if (!dirty.empty()) {
        for (const auto& d : dirty) {
            m_pendingDirty.push_back(d);
        }
        update();
    }

    // Sincronizar en tiempo real con vista dividida / duplicada si comparten la misma RAM de documento
    CanvasViewportItem* peer = m_primaryOwner ? m_primaryOwner.data() : m_splitPeer.data();
    if (peer && peer->activeDocShared().get() == activeDocShared().get()) {
        if (forceFullSync) {
            peer->receivePeerFullSync();
        } else if (!dirty.empty()) {
            peer->receivePeerDirtyUploads(dirty);
        }
    }
}

void CanvasViewportItem::undo() {
    if (activeDoc().undo()) {
        triggerCompositeSync(false);
        ++m_thumbnailRevision;
        m_statusText = QStringLiteral("Deshacer aplicado");
        emit documentChanged();
        emit tabsChanged();
        emit layersChanged();
        if (m_splitPeer && isDuplicateSplit()) {
            m_splitPeer->receivePeerFullSync();
        }
        refreshTelemetryText();
    }
}

void CanvasViewportItem::redo() {
    if (activeDoc().redo()) {
        triggerCompositeSync(false);
        ++m_thumbnailRevision;
        m_statusText = QStringLiteral("Rehacer aplicado");
        emit documentChanged();
        emit tabsChanged();
        emit layersChanged();
        if (m_splitPeer && isDuplicateSplit()) {
            m_splitPeer->receivePeerFullSync();
        }
        refreshTelemetryText();
    }
}

void CanvasViewportItem::clearActiveLayer() {
    if (activeDoc().clearActiveLayer()) {
        triggerCompositeSync(false);
        ++m_thumbnailRevision;
        m_statusText = QStringLiteral("Hoja limpiada (Ctrl+Z para deshacer)");
        emit documentChanged();
        emit tabsChanged();
        emit layersChanged();
        emit telemetryChanged();
    }
}

void CanvasViewportItem::addLayer() {
    auto& doc = activeDoc();
    if (activeGroupId() != 0 && !doc.activeLayer()) {
        doc.selectLayer(activeGroupId());
    }
    doc.addLayer();
    triggerCompositeSync(false);
    ++m_thumbnailRevision;
    emit layersChanged();
    emit documentChanged();
    emit tabsChanged();
    refreshTelemetryText();
}

void CanvasViewportItem::addGroup() {
    activeDoc().addGroup();
    triggerCompositeSync(false);
    emit layersChanged();
    emit documentChanged();
    emit tabsChanged();
    refreshTelemetryText();
}

void CanvasViewportItem::duplicateActiveLayer() {
    if (activeDoc().duplicateActiveLayer() != 0) {
        triggerCompositeSync(true);
        ++m_thumbnailRevision;
        emit layersChanged();
        emit documentChanged();
        emit tabsChanged();
        refreshTelemetryText();
    }
}

void CanvasViewportItem::removeLayer(quint64 layerId) {
    if (activeDoc().removeLayer(layerId)) {
        triggerCompositeSync(true);
        ++m_thumbnailRevision;
        emit layersChanged();
        emit documentChanged();
        emit tabsChanged();
        refreshTelemetryText();
    }
}

void CanvasViewportItem::selectLayer(quint64 layerId) {
    auto& doc = activeDoc();
    if (doc.selectLayer(layerId)) {
        if (doc.flipbookMode()) {
            triggerCompositeSync(true);
        }
        emit layersChanged();
        refreshTelemetryText();
    }
}

void CanvasViewportItem::enterGroupOrSelectLayer(quint64 layerId) {
    auto& doc = activeDoc();
    const auto* node = doc.findLayer(layerId);
    if (!node) return;
    if (node->node.kind == LayerKind::Group) {
        activeTab().activeGroupId = layerId;
        // Seleccionar el primer hijo si existe
        for (const auto& l : doc.layers()) {
            if (l.node.parentId == layerId) {
                doc.selectLayer(l.node.id);
                break;
            }
        }
        if (doc.flipbookMode()) {
            triggerCompositeSync(true);
        }
        emit layersChanged();
        refreshTelemetryText();
        return;
    }
    selectLayer(layerId);
}

void CanvasViewportItem::exitGroupView() {
    if (activeTab().activeGroupId == 0) return;
    const auto* grp = activeDoc().findLayer(activeTab().activeGroupId);
    activeTab().activeGroupId = (grp ? grp->node.parentId : 0);
    emit layersChanged();
}

void CanvasViewportItem::moveLayerUp(quint64 layerId) {
    if (activeDoc().moveLayer(layerId, +1)) {
        triggerCompositeSync(true);
        emit layersChanged();
        emit documentChanged();
    }
}

void CanvasViewportItem::moveLayerDown(quint64 layerId) {
    if (activeDoc().moveLayer(layerId, -1)) {
        triggerCompositeSync(true);
        emit layersChanged();
        emit documentChanged();
    }
}

void CanvasViewportItem::toggleLayerVisible(quint64 layerId) {
    auto& doc = activeDoc();
    const auto* l = doc.findLayer(layerId);
    if (!l) return;
    if (doc.setLayerVisible(layerId, !l->node.visible)) {
        triggerCompositeSync(true);
        emit layersChanged();
        emit documentChanged();
    }
}

void CanvasViewportItem::toggleLayerLocked(quint64 layerId) {
    auto& doc = activeDoc();
    const auto* l = doc.findLayer(layerId);
    if (!l) return;
    if (doc.setLayerLocked(layerId, !l->node.locked)) {
        emit layersChanged();
        emit documentChanged();
    }
}

void CanvasViewportItem::toggleLayerClipping(quint64 layerId) {
    auto& doc = activeDoc();
    const auto* l = doc.findLayer(layerId);
    if (!l) return;
    if (doc.setLayerClipping(layerId, !l->node.clippingMask)) {
        triggerCompositeSync(true);
        emit layersChanged();
        emit documentChanged();
    }
}

void CanvasViewportItem::toggleLayerExpanded(quint64 layerId) {
    auto& doc = activeDoc();
    const auto* l = doc.findLayer(layerId);
    if (!l) return;
    if (doc.setLayerExpanded(layerId, !l->node.expanded)) {
        emit layersChanged();
    }
}

void CanvasViewportItem::setLayerOpacity(quint64 layerId, qreal opacity) {
    if (activeDoc().setLayerOpacity(layerId, opacity)) {
        m_deferredCompositeTimer.start(60);
        emit layersChanged();
        emit documentChanged();
    }
}

void CanvasViewportItem::setLayerHoldFrames(quint64 layerId, int holdFrames) {
    if (activeDoc().setLayerHoldFrames(layerId, holdFrames)) {
        emit layersChanged();
        emit documentChanged();
    }
}

void CanvasViewportItem::cycleLayerBlendMode(quint64 layerId) {
    auto& doc = activeDoc();
    const auto* l = doc.findLayer(layerId);
    if (!l) return;
    const int nextIdx = (static_cast<int>(l->node.blendMode) + 1) % 10;
    const BlendMode next = static_cast<BlendMode>(nextIdx);
    if (doc.setLayerBlendMode(layerId, next)) {
        triggerCompositeSync(true);
        emit layersChanged();
        emit documentChanged();
    }
}

void CanvasViewportItem::renameLayer(quint64 layerId, const QString& newName) {
    if (activeDoc().renameLayer(layerId, newName.trimmed().toStdString())) {
        emit layersChanged();
        emit documentChanged();
        refreshTelemetryText();
    }
}

void CanvasViewportItem::scheduleNextFlipbookTick() {
    if (!m_flipbookPlaying) return;
    int hold = 1;
    if (const auto* active = activeDoc().activeLayer()) {
        hold = std::clamp(active->node.holdFrames, 1, 8);
    }
    const int intervalMs = std::max(16, (1000 / std::max(1, m_flipbookFps)) * hold);
    m_flipbookTimer.start(intervalMs);
}

void CanvasViewportItem::toggleFlipbookMode() {
    auto& doc = activeDoc();
    const bool next = !doc.flipbookMode();
    if (!next) {
        m_flipbookPlaying = false;
        m_flipbookTimer.stop();
    }
    doc.setFlipbookMode(next);
    triggerCompositeSync(true);
    m_statusText = next ? QStringLiteral("Modo Flipbook (hojas de bloc) activo")
                        : QStringLiteral("Modo Ilustración por capas activo");
    emit flipbookChanged();
    emit layersChanged();
    emit telemetryChanged();
}

void CanvasViewportItem::toggleOnionSkin() {
    auto& doc = activeDoc();
    doc.setOnionSkin(!doc.onionSkin());
    if (doc.flipbookMode()) {
        triggerCompositeSync(true);
    }
    emit flipbookChanged();
}

void CanvasViewportItem::toggleFlipbookPlay() {
    auto& doc = activeDoc();
    if (!doc.flipbookMode()) {
        doc.setFlipbookMode(true);
    }
    m_flipbookPlaying = !m_flipbookPlaying;
    if (m_flipbookPlaying) {
        triggerCompositeSync(true);
        scheduleNextFlipbookTick();
    } else {
        m_flipbookTimer.stop();
    }
    emit flipbookChanged();
    emit layersChanged();
}

void CanvasViewportItem::cycleFlipbookFps() {
    if (m_flipbookFps == 6) m_flipbookFps = 12;
    else if (m_flipbookFps == 12) m_flipbookFps = 24;
    else m_flipbookFps = 6;
    emit flipbookChanged();
}

void CanvasViewportItem::stepFlipbook(int dir) {
    auto& doc = activeDoc();
    if (!doc.flipbookMode()) return;
    if (doc.stepFlipbookLayer(dir) != 0) {
        triggerCompositeSync(true);
        emit layersChanged();
        refreshTelemetryText();
    }
}

void CanvasViewportItem::newDocument(int widthPx, int heightPx, const QString& name) {
    auto& tab = activeTab();
    tab.activeGroupId = 0;
    tab.doc->newDocument(widthPx, heightPx, name.toStdString());
    tab.ruler.anchorX = tab.doc->widthPx() * 0.5;
    tab.ruler.anchorY = tab.doc->heightPx() * 0.5;
    tab.doc->setRulerSpec(tab.ruler);
    resetCamera();
    m_statusText = QStringLiteral("Nuevo lienzo %1×%2 px").arg(tab.doc->logicalWidthPx()).arg(tab.doc->logicalHeightPx());
    emitActiveDocumentState(true);
}

bool CanvasViewportItem::openCanvasFileUrl(const QString& fileUrlOrPath) {
    const QString path = normalizeLocalPath(fileUrlOrPath);
    if (path.isEmpty()) return false;
    return openVaultFile(path);
}

bool CanvasViewportItem::openCanvasWithDialog() {
    return openAnyFileWithDialog();
}

bool CanvasViewportItem::openAnyFileWithDialog() {
    m_autosaveTimer.stop();
    const QString selectedPath = NativeFileDialogs::openAnyArtworkFile(window());
    m_autosaveTimer.start();
    if (selectedPath.isEmpty()) return false;

    const QFileInfo fi(selectedPath);
    const QString ext = fi.suffix().toLower();
    if (ext == QStringLiteral("canvas")) {
        return openVaultFile(selectedPath);
    }

    if (ext == QStringLiteral("ora")) {
        DocumentTab tab{};
        tab.doc = std::make_shared<CanvasDocument>(1024, 1024, fi.completeBaseName().toStdString());
        PngDecodeFn qtDecoder = [](const std::uint8_t* bytes,
                                   std::size_t count,
                                   int& outW,
                                   int& outH,
                                   std::vector<std::uint8_t>& outRgba) -> bool {
            QImage img = QImage::fromData(QByteArray::fromRawData(reinterpret_cast<const char*>(bytes),
                                                                  static_cast<qsizetype>(count)));
            if (img.isNull()) return false;
            img = img.convertToFormat(QImage::Format_RGBA8888);
            outW = img.width();
            outH = img.height();
            const std::size_t total = static_cast<std::size_t>(outW) * static_cast<std::size_t>(outH) * 4ULL;
            outRgba.resize(total);
            for (int y = 0; y < outH; ++y) {
                std::memcpy(outRgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(outW) * 4ULL,
                            img.constScanLine(y),
                            static_cast<std::size_t>(outW) * 4ULL);
            }
            return true;
        };

        const ExchangeReport rep = ImageExchange::importOpenRaster(selectedPath.toStdString(), *tab.doc, qtDecoder);
        m_lastExchangeReport = exchangeReportToVariantMap(rep);
        emit exchangeReportReady();
        if (!rep.success) {
            m_statusText = QString::fromStdString(rep.errorMessage);
            emit telemetryChanged();
            return false;
        }
        tab.ruler.anchorX = tab.doc->widthPx() * 0.5;
        tab.ruler.anchorY = tab.doc->heightPx() * 0.5;
        tab.doc->setRulerSpec(tab.ruler);
        m_tabs.push_back(std::move(tab));
        m_activeTabIndex = static_cast<int>(m_tabs.size()) - 1;
        resetCamera();
        activeTab().initialFitDone = true;
        m_statusText = QStringLiteral("Importado .ora: %1 (%2 capas)").arg(fi.fileName()).arg(rep.layerCount);
        emitActiveDocumentState(true);
        return true;
    }

    QImage img(selectedPath);
    if (img.isNull()) {
        m_statusText = QStringLiteral("No se pudo decodificar %1").arg(fi.fileName());
        emit telemetryChanged();
        return false;
    }
    img = img.convertToFormat(QImage::Format_RGBA8888);
    ImportedLayerData layer{};
    layer.name = fi.completeBaseName().toStdString();
    layer.width = img.width();
    layer.height = img.height();
    layer.rgba.resize(static_cast<std::size_t>(img.width()) * static_cast<std::size_t>(img.height()) * 4ULL);
    for (int y = 0; y < img.height(); ++y) {
        std::memcpy(layer.rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(img.width()) * 4ULL,
                    img.constScanLine(y),
                    static_cast<std::size_t>(img.width()) * 4ULL);
    }

    DocumentTab tab{};
    tab.doc = std::make_shared<CanvasDocument>(img.width(), img.height(), fi.completeBaseName().toStdString());
    tab.doc->loadFromImportedLayers(img.width(), img.height(), fi.completeBaseName().toStdString(), {layer});
    tab.ruler.anchorX = tab.doc->widthPx() * 0.5;
    tab.ruler.anchorY = tab.doc->heightPx() * 0.5;
    tab.doc->setRulerSpec(tab.ruler);

    m_tabs.push_back(std::move(tab));
    m_activeTabIndex = static_cast<int>(m_tabs.size()) - 1;
    resetCamera();
    activeTab().initialFitDone = true;

    ExchangeReport rep{};
    rep.success = true;
    rep.format = ext.toUpper().toStdString();
    rep.filePath = selectedPath.toStdString();
    rep.widthPx = img.width();
    rep.heightPx = img.height();
    rep.layerCount = 1;
    rep.preservedNotes.push_back("Imagen raster RGBA8 importada fielmente");
    m_lastExchangeReport = exchangeReportToVariantMap(rep);
    emit exchangeReportReady();

    m_statusText = QStringLiteral("Abierta imagen: %1 (%2×%3)").arg(fi.fileName()).arg(img.width()).arg(img.height());
    emitActiveDocumentState(true);
    return true;
}

bool CanvasViewportItem::importImageAsLayerWithDialog() {
    m_autosaveTimer.stop();
    const QString selectedPath = NativeFileDialogs::openImageLayerFile(window());
    m_autosaveTimer.start();
    if (selectedPath.isEmpty()) return false;

    QImage img(selectedPath);
    if (img.isNull()) {
        m_statusText = QStringLiteral("No se pudo leer la imagen seleccionada");
        emit telemetryChanged();
        return false;
    }
    img = img.convertToFormat(QImage::Format_RGBA8888);
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(img.width()) * static_cast<std::size_t>(img.height()) * 4ULL);
    for (int y = 0; y < img.height(); ++y) {
        std::memcpy(rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(img.width()) * 4ULL,
                    img.constScanLine(y),
                    static_cast<std::size_t>(img.width()) * 4ULL);
    }

    const QFileInfo fi(selectedPath);
    activeDoc().addRasterLayerFromRGBA(fi.completeBaseName().toStdString(), rgba.data(), img.width(), img.height());
    triggerCompositeSync(true);
    ++m_thumbnailRevision;
    m_statusText = QStringLiteral("Capa importada: %1").arg(fi.fileName());
    emit layersChanged();
    emit documentChanged();
    emit tabsChanged();
    emit telemetryChanged();
    return true;
}

bool CanvasViewportItem::saveDocument() {
    auto& doc = activeDoc();
    if (doc.currentFilePath().empty()) {
        return false;
    }
    if (doc.saveIncremental()) {
        scanVaultDirectory();
        m_statusText = QStringLiteral("Guardado incremental en %1")
                           .arg(QFileInfo(QString::fromStdString(doc.currentFilePath())).fileName());
        emit vaultChanged();
        emit documentChanged();
        emit tabsChanged();
        emit telemetryChanged();
        refreshTelemetryText();
        return true;
    }
    m_statusText = QStringLiteral("Error al guardar documento");
    emit telemetryChanged();
    return false;
}

bool CanvasViewportItem::saveDocumentAsUrl(const QString& fileUrlOrPath) {
    QString path = normalizeLocalPath(fileUrlOrPath);
    if (path.isEmpty()) return false;
    if (!path.endsWith(QStringLiteral(".canvas"), Qt::CaseInsensitive)) {
        path += QStringLiteral(".canvas");
    }
    const bool ok = activeDoc().saveAsAtomic(path.toStdString());
    if (ok) {
        scanVaultDirectory();
        m_statusText = QStringLiteral("Guardado .canvas atómico: %1").arg(QFileInfo(path).fileName());
        emit vaultChanged();
        emit documentChanged();
        emit tabsChanged();
        emit telemetryChanged();
        refreshTelemetryText();
    } else {
        m_statusText = QStringLiteral("Error guardando %1").arg(QFileInfo(path).fileName());
        emit telemetryChanged();
    }
    return ok;
}

bool CanvasViewportItem::saveDocumentAsWithDialog() {
    QString suggested = documentName().trimmed();
    if (suggested.isEmpty()) suggested = QStringLiteral("ilustracion");
    if (!suggested.endsWith(QStringLiteral(".canvas"), Qt::CaseInsensitive)) {
        suggested += QStringLiteral(".canvas");
    }
    m_autosaveTimer.stop();
    const QString selectedPath = NativeFileDialogs::saveCanvasFile(window(), suggested);
    m_autosaveTimer.start();
    if (selectedPath.isEmpty()) return false;
    return saveDocumentAsUrl(selectedPath);
}

bool CanvasViewportItem::exportArtworkWithDialog() {
    QString suggested = documentName().trimmed();
    if (suggested.isEmpty()) suggested = QStringLiteral("ilustracion");
    m_autosaveTimer.stop();
    const QString selectedPath = NativeFileDialogs::exportArtworkFile(window(), suggested + QStringLiteral(".png"));
    m_autosaveTimer.start();
    if (selectedPath.isEmpty()) return false;

    const QFileInfo fi(selectedPath);
    const QString ext = fi.suffix().toLower();
    auto& doc = activeDoc();

    if (ext == QStringLiteral("ora")) {
        const ExchangeReport rep = ImageExchange::exportOpenRaster(doc, selectedPath.toStdString());
        m_lastExchangeReport = exchangeReportToVariantMap(rep);
        emit exchangeReportReady();
        m_statusText = rep.success
            ? QStringLiteral("Exportado .ora (%1 capas)").arg(rep.layerCount)
            : QString::fromStdString(rep.errorMessage);
        emit telemetryChanged();
        return rep.success;
    }

    const int w = std::clamp(doc.logicalWidthPx(), 1, doc.widthPx());
    const int h = std::clamp(doc.logicalHeightPx(), 1, doc.heightPx());
    const auto flatRgba = doc.renderFlattenedRGBA();
    QImage img(flatRgba.data(), w, h, w * 4, QImage::Format_RGBA8888);

    const bool isJpg = (ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg"));
    const bool ok = isJpg
        ? img.convertToFormat(QImage::Format_RGB888).save(selectedPath, "JPEG", 92)
        : img.save(selectedPath, "PNG");

    ExchangeReport rep{};
    rep.success = ok;
    rep.format = isJpg ? "JPEG" : "PNG";
    rep.filePath = selectedPath.toStdString();
    rep.widthPx = w;
    rep.heightPx = h;
    rep.layerCount = 1;
    if (ok) {
        rep.preservedNotes.push_back("Imagen compuesta exacta (" + std::to_string(w) + "x" + std::to_string(h) + " px)");
        rep.approximatedNotes.push_back(isJpg ? "Capas acopladas y compresión JPEG (sin canal alfa)" : "Capas acopladas en imagen plana PNG");
    } else {
        rep.errorMessage = "No se pudo escribir el archivo de imagen";
    }
    m_lastExchangeReport = exchangeReportToVariantMap(rep);
    emit exchangeReportReady();

    m_statusText = ok
        ? QStringLiteral("Exportado %1: %2").arg(ext.toUpper(), fi.fileName())
        : QStringLiteral("Error al exportar %1").arg(fi.fileName());
    emit telemetryChanged();
    return ok;
}

void CanvasViewportItem::itemToDoc(double itemX, double itemY, double& outDocX, double& outDocY) const noexcept {
    const auto& tab = activeTab();
    const auto& doc = activeDoc();
    const double vx = itemX - (width() * 0.5 + tab.panX);
    const double vy = itemY - (height() * 0.5 + tab.panY);
    const double rad = -tab.rotationDeg * kPi / 180.0;
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    const double rx = vx * c - vy * s;
    const double ry = vx * s + vy * c;
    const double z = (tab.zoom > 0.01) ? tab.zoom : 0.01;
    const double zx = tab.mirrorView ? -z : z;
    outDocX = rx / zx + static_cast<double>(doc.widthPx()) * 0.5;
    outDocY = ry / z + static_cast<double>(doc.heightPx()) * 0.5;
}

void CanvasViewportItem::docToItem(double docX, double docY, double& outItemX, double& outItemY) const noexcept {
    const auto& tab = activeTab();
    const auto& doc = activeDoc();
    const double dx = docX - static_cast<double>(doc.widthPx()) * 0.5;
    const double dy = docY - static_cast<double>(doc.heightPx()) * 0.5;
    const double z = (tab.zoom > 0.01) ? tab.zoom : 0.01;
    const double sx = dx * (tab.mirrorView ? -z : z);
    const double sy = dy * z;
    const double rad = tab.rotationDeg * kPi / 180.0;
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    const double rx = sx * c - sy * s;
    const double ry = sx * s + sy * c;
    outItemX = rx + width() * 0.5 + tab.panX;
    outItemY = ry + height() * 0.5 + tab.panY;
}

void CanvasViewportItem::pickColorAtItemPos(double itemX, double itemY) {
    double docX = 0.0, docY = 0.0;
    itemToDoc(itemX, itemY, docX, docY);
    const ColorRGBA8 px = activeDoc().sampleCompositePixel(static_cast<int>(std::lround(docX)),
                                                           static_cast<int>(std::lround(docY)));
    const QColor c(px.r, px.g, px.b);
    if (m_primaryOwner) {
        m_primaryOwner->setBrushColorRgb(px.r, px.g, px.b);
        m_primaryOwner->recordColorInHistory(c);
        return;
    }
    m_activeColor = c;
    m_eraserMode = false;
    recordColorInHistory(c);
    applyCurrentPreset();
    m_statusText = QStringLiteral("Color muestreado: %1").arg(c.name(QColor::HexRgb).toUpper());
    emit brushChanged();
    emit telemetryChanged();
}

void CanvasViewportItem::handleWin32Sample(const RawInputSample& sample) {
    m_lastNativeSampleUs = sample.receivedTimestampUs;
    if (sample.phase == InputPhase::Down) {
        if (m_eyedropperMode) {
            pickColorAtItemPos(sample.x, sample.y);
            return;
        }
        m_nativeStrokeActive = true;
        m_qtMouseStrokeActive = false;
        m_qtTabletStrokeActive = false;
    }
    if (m_eyedropperMode) {
        if (sample.phase == InputPhase::Move) {
            pickColorAtItemPos(sample.x, sample.y);
        }
        return;
    }
    processNormalizedSample(sample);
    if (sample.phase == InputPhase::Up) {
        m_nativeStrokeActive = false;
    }
}

void CanvasViewportItem::processNormalizedSample(const RawInputSample& raw) {
    if (m_primaryOwner) {
        syncToolSettingsFromPrimary();
    }

    double docX = 0.0;
    double docY = 0.0;
    itemToDoc(raw.x, raw.y, docX, docY);

    auto& doc = activeDoc();
    const auto t0 = std::chrono::steady_clock::now();

    if (raw.phase == InputPhase::Down) {
        m_normalizer.reset();
        m_curSamples = 0;
        m_curHistorical = 0;
        m_curTotalStepMs = 0.0;
        const NormalizedInputSample norm = m_normalizer.normalize(raw, docX, docY);
        if (!doc.beginStroke(m_brushEngine, norm)) {
            m_statusText = QStringLiteral("Hoja bloqueada, oculta o grupo seleccionado");
            emit telemetryChanged();
            return;
        }
        if (m_primaryOwner && !m_eraserMode) {
            m_primaryOwner->recordColorInHistory(m_activeColor);
        } else if (!m_eraserMode) {
            recordColorInHistory(m_activeColor);
        }
    } else if (raw.phase == InputPhase::Move) {
        const NormalizedInputSample norm = m_normalizer.normalize(raw, docX, docY);
        doc.continueStroke(m_brushEngine, norm);
    } else {
        const NormalizedInputSample norm = m_normalizer.normalize(raw, docX, docY);
        doc.continueStroke(m_brushEngine, norm);
        doc.endStroke(m_brushEngine);
        sampleMemoryPeak();
        ++m_thumbnailRevision;
        emit documentChanged();
        emit tabsChanged();
        emit layersChanged();
        if (m_primaryOwner && activeDocShared().get() == m_primaryOwner->activeDocShared().get()) {
            ++m_primaryOwner->m_thumbnailRevision;
            emit m_primaryOwner->documentChanged();
            emit m_primaryOwner->tabsChanged();
            emit m_primaryOwner->layersChanged();
        }
    }

    const double stepMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ++m_curSamples;
    if (raw.isHistorical) ++m_curHistorical;
    m_curTotalStepMs += stepMs;

    triggerCompositeSync(false);
    refreshTelemetryText();
}

bool CanvasViewportItem::event(QEvent* ev) {
    if (ev->type() == QEvent::TabletPress ||
        ev->type() == QEvent::TabletMove ||
        ev->type() == QEvent::TabletRelease) {
        auto* tev = static_cast<QTabletEvent*>(ev);
        const std::int64_t tUs = nowUs();
        if (m_nativeStrokeActive || (tUs - m_lastNativeSampleUs) < 150000) {
            tev->accept();
            return true;
        }
        if (m_panMode) {
            return QQuickItem::event(ev);
        }
        if (m_eyedropperMode) {
            if (ev->type() != QEvent::TabletRelease) {
                pickColorAtItemPos(tev->position().x(), tev->position().y());
            } else {
                setEyedropperMode(false);
            }
            tev->accept();
            return true;
        }

        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.x = tev->position().x();
        raw.y = tev->position().y();
        raw.eventTimestampUs = static_cast<std::int64_t>(tev->timestamp()) * 1000LL;
        raw.receivedTimestampUs = tUs;
        raw.pressure = static_cast<double>(tev->pressure());
        raw.tiltXDeg = static_cast<double>(tev->xTilt());
        raw.tiltYDeg = static_cast<double>(tev->yTilt());
        raw.caps.hasPressure = true;
        raw.caps.hasTiltX = true;
        raw.caps.hasTiltY = true;

        if (ev->type() == QEvent::TabletPress) {
            raw.phase = InputPhase::Down;
            m_qtTabletStrokeActive = true;
        } else if (ev->type() == QEvent::TabletRelease) {
            raw.phase = InputPhase::Up;
            m_qtTabletStrokeActive = false;
        } else {
            raw.phase = InputPhase::Move;
        }

        if (m_qtTabletStrokeActive || raw.phase == InputPhase::Up) {
            processNormalizedSample(raw);
            tev->accept();
            return true;
        }
    }
    return QQuickItem::event(ev);
}

void CanvasViewportItem::mousePressEvent(QMouseEvent* ev) {
    if (ev->button() == Qt::LeftButton && (m_eyedropperMode || (ev->modifiers() & Qt::AltModifier))) {
        pickColorAtItemPos(ev->position().x(), ev->position().y());
        ev->accept();
        return;
    }

    if (ev->button() == Qt::RightButton || ev->button() == Qt::MiddleButton ||
        (ev->button() == Qt::LeftButton && (m_panMode || (ev->modifiers() & Qt::ControlModifier)))) {
        m_panningWithMouse = true;
        m_lastPanPos = ev->position();
        ev->accept();
        return;
    }

    const std::int64_t tUs = nowUs();
    if (m_nativeStrokeActive || m_qtTabletStrokeActive || (tUs - m_lastNativeSampleUs) < 150000) {
        ev->accept();
        return;
    }

    if (ev->button() == Qt::LeftButton) {
        m_qtMouseStrokeActive = true;
        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.phase = InputPhase::Down;
        raw.x = ev->position().x();
        raw.y = ev->position().y();
        raw.eventTimestampUs = tUs;
        raw.receivedTimestampUs = tUs;
        processNormalizedSample(raw);
        ev->accept();
    }
}

void CanvasViewportItem::mouseMoveEvent(QMouseEvent* ev) {
    if (m_panningWithMouse) {
        const QPointF delta = ev->position() - m_lastPanPos;
        m_lastPanPos = ev->position();
        auto& tab = activeTab();
        tab.panX += delta.x();
        tab.panY += delta.y();
        emit viewChanged();
        emit rulerChanged();
        update();
        ev->accept();
        return;
    }

    if (m_eyedropperMode && (ev->buttons() & Qt::LeftButton)) {
        pickColorAtItemPos(ev->position().x(), ev->position().y());
        ev->accept();
        return;
    }

    const std::int64_t tUs = nowUs();
    if (m_nativeStrokeActive || m_qtTabletStrokeActive || (tUs - m_lastNativeSampleUs) < 150000) {
        ev->accept();
        return;
    }

    if (m_qtMouseStrokeActive && (ev->buttons() & Qt::LeftButton)) {
        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.phase = InputPhase::Move;
        raw.x = ev->position().x();
        raw.y = ev->position().y();
        raw.eventTimestampUs = tUs;
        raw.receivedTimestampUs = tUs;
        processNormalizedSample(raw);
        ev->accept();
    }
}

void CanvasViewportItem::mouseReleaseEvent(QMouseEvent* ev) {
    if (m_panningWithMouse) {
        m_panningWithMouse = false;
        ev->accept();
        return;
    }
    if (m_eyedropperMode) {
        setEyedropperMode(false);
        ev->accept();
        return;
    }

    if (m_nativeStrokeActive || m_qtTabletStrokeActive) {
        ev->accept();
        return;
    }

    const std::int64_t tUs = nowUs();
    if (m_qtMouseStrokeActive && ev->button() == Qt::LeftButton) {
        m_qtMouseStrokeActive = false;
        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.phase = InputPhase::Up;
        raw.x = ev->position().x();
        raw.y = ev->position().y();
        raw.eventTimestampUs = tUs;
        raw.receivedTimestampUs = tUs;
        processNormalizedSample(raw);
        ev->accept();
    }
}

void CanvasViewportItem::wheelEvent(QWheelEvent* ev) {
    const double steps = ev->angleDelta().y() / 120.0;
    if (std::abs(steps) > 1e-4) {
        setZoom(zoom() * std::pow(1.12, steps));
    }
    ev->accept();
}

void CanvasViewportItem::sampleMemoryPeak() {
    const auto mem = queryProcessAndGpuMemory();
    if (mem.processWorkingSetMB > m_maxProcessRamMB) {
        m_maxProcessRamMB = mem.processWorkingSetMB;
    }
}

void CanvasViewportItem::refreshTelemetryText() {
    const auto& doc = activeDoc();
    const double avgMs = (m_curSamples > 0) ? (m_curTotalStepMs / m_curSamples) : 0.0;
    const double ramSurfaceMB = static_cast<double>(doc.allocatedSurfaceBytes()) / (1024.0 * 1024.0);
    m_telemetryText = QStringLiteral("%1×%2 · Hoja: %3 · Paso: %4 ms · Superficie: %5 MB · Proceso: %6 MB")
                          .arg(doc.logicalWidthPx())
                          .arg(doc.logicalHeightPx())
                          .arg(activeLayerName())
                          .arg(avgMs, 0, 'f', 2)
                          .arg(ramSurfaceMB, 0, 'f', 1)
                          .arg(m_maxProcessRamMB, 0, 'f', 1);
    emit telemetryChanged();
}

QSGNode* CanvasViewportItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) {
    auto* node = static_cast<CanvasRenderNodeFinal*>(oldNode);
    if (!node) {
        node = new CanvasRenderNodeFinal(this);
    }
    node->syncFromItem(this);
    node->markDirty(QSGNode::DirtyMaterial);
    return node;
}

} // namespace studio
