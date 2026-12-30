#include "brush/BrushEngine.hpp"
#include "brush/BrushImporter.hpp"
#include "core/ColorSpace.hpp"
#include "document/CanvasDocument.hpp"
#include "geometry/RulerSystem.hpp"
#include "input/InputNormalizer.hpp"
#include "io/ImageExchange.hpp"
#include "surface/MaterialInteraction.hpp"
#include "surface/SurfaceSystem.hpp"

#include "miniz.h"
#include "sqlite3.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

#define TEST_CHECK(cond)                                                         \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::cerr << "[FAIL] Linea " << __LINE__ << ": " #cond << std::endl; \
            return 1;                                                            \
        }                                                                        \
    } while (false)

namespace {

std::vector<studio::NormalizedInputSample> buildSyntheticStroke(double x0, double y0, double x1, double y1, int count) {
    studio::InputNormalizer norm;
    std::vector<studio::NormalizedInputSample> out;
    out.reserve(static_cast<std::size_t>(count));

    for (int i = 0; i < count; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(count - 1);
        const double x = x0 + (x1 - x0) * t;
        const double y = y0 + (y1 - y0) * t + std::sin(t * 12.0) * 18.0;

        studio::RawInputSample raw{};
        raw.source = studio::InputSource::Synthetic_Bench;
        raw.phase = (i == 0) ? studio::InputPhase::Down
                  : (i == count - 1) ? studio::InputPhase::Up
                                     : studio::InputPhase::Move;
        raw.x = x;
        raw.y = y;
        raw.eventTimestampUs = static_cast<std::int64_t>(i) * 5000LL; // 200 Hz
        raw.receivedTimestampUs = raw.eventTimestampUs + 200;
        raw.pressure = 0.25 + 0.70 * std::sin(t * 3.14159);
        raw.tiltXDeg = 15.0 * std::cos(t * 4.0);
        raw.tiltYDeg = -10.0 * std::sin(t * 4.0);
        raw.caps.hasPressure = true;
        raw.caps.hasTiltX = true;
        raw.caps.hasTiltY = true;

        out.push_back(norm.normalize(raw, x, y));
    }
    return out;
}

const studio::BrushPreset& findPresetById(const std::vector<studio::BrushPreset>& presets,
                                          const std::string& id) {
    for (const auto& p : presets) {
        if (p.id == id) return p;
    }
    return presets.front();
}

} // namespace

int main() {
    using namespace studio;

    std::cout << "=== Suite de Pruebas Fase 2 + Fase 3 + Fase 4 (studio_core) ===" << std::endl;

    // 1. Prueba de ejes ausentes (nunca inventar twist/presión)
    {
        InputNormalizer norm;
        RawInputSample mouseLike{};
        mouseLike.phase = InputPhase::Down;
        mouseLike.x = 120.0;
        mouseLike.y = 140.0;
        const auto s = norm.normalize(mouseLike, 120.0, 140.0);
        TEST_CHECK(!s.pressure.has_value());
        TEST_CHECK(!s.tiltXDeg.has_value());
        TEST_CHECK(!s.twistDeg.has_value());
        std::cout << "[OK] Ejes ausentes preservados como nullopt" << std::endl;
    }

    // 2. Prueba multi-capa, Undo/Redo CoW exacto, compositor incremental y .canvas
    const std::string testFile = (std::filesystem::temp_directory_path() / "phase3_test_doc.canvas").string();
    const std::string oraFile = (std::filesystem::temp_directory_path() / "phase3_test_doc.ora").string();
    std::filesystem::remove(testFile);
    std::filesystem::remove(testFile + "-wal");
    std::filesystem::remove(testFile + "-shm");
    std::filesystem::remove(oraFile);

    std::uint64_t hashAfterStroke = 0;
    std::uint64_t hashBeforeStroke = 0;
    std::size_t expectedLayers = 0;

    {
        CanvasDocument doc(2048, 1280, "Prueba Fase 3");
        BrushEngine engine;
        auto presets = BrushEngine::defaultPresets();

        std::vector<TileDirtyUpload> gpuUploads;
        doc.syncComposite(gpuUploads, true);
        hashBeforeStroke = doc.compositeSurface().computeContentHash();

        // Pintar con Entintado sobre Capa 1
        engine.setPreset(presets[0]);
        const auto stroke1 = buildSyntheticStroke(200.0, 200.0, 950.0, 620.0, 120);
        TEST_CHECK(doc.beginStroke(engine, stroke1.front()));
        for (std::size_t i = 1; i < stroke1.size(); ++i) {
            TEST_CHECK(doc.continueStroke(engine, stroke1[i]));
        }
        const auto st1 = doc.endStroke(engine);
        TEST_CHECK(st1.dabsEmitted > 50);

        doc.syncComposite(gpuUploads, true);
        TEST_CHECK(!gpuUploads.empty());
        hashAfterStroke = doc.compositeSurface().computeContentHash();
        TEST_CHECK(hashAfterStroke != hashBeforeStroke);
        TEST_CHECK(doc.canUndo());

        // Deshacer debe restaurar exactamente byte a byte
        TEST_CHECK(doc.undo());
        doc.syncComposite(gpuUploads, true);
        TEST_CHECK(doc.compositeSurface().computeContentHash() == hashBeforeStroke);
        TEST_CHECK(doc.canRedo());

        // Rehacer debe restaurar exactamente el trazo
        TEST_CHECK(doc.redo());
        doc.syncComposite(gpuUploads, true);
        TEST_CHECK(doc.compositeSurface().computeContentHash() == hashAfterStroke);

        // Añadir capa nueva con modo Multiply y aerógrafo optimizado (LUT) a 120 px
        const auto layer3Id = doc.addLayer("Sombra Multiply");
        TEST_CHECK(doc.setLayerBlendMode(layer3Id, BlendMode::Multiply));
        TEST_CHECK(doc.setLayerOpacity(layer3Id, 0.65));

        auto airbrush = findPresetById(presets, "airbrush_soft");
        airbrush.baseSizePx = 120.0;
        engine.setPreset(airbrush);
        const auto t0 = std::chrono::steady_clock::now();
        const auto stroke2 = buildSyntheticStroke(300.0, 300.0, 1100.0, 700.0, 120);
        doc.beginStroke(engine, stroke2.front());
        for (std::size_t i = 1; i < stroke2.size(); ++i) {
            doc.continueStroke(engine, stroke2[i]);
        }
        const auto st2 = doc.endStroke(engine);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::cout << "[OK] Aerografo 120px (" << st2.dabsEmitted << " dabs, 120 muestras): " << ms << " ms" << std::endl;

        doc.syncComposite(gpuUploads, true);
        hashAfterStroke = doc.compositeSurface().computeContentHash();
        expectedLayers = doc.layers().size();

        TEST_CHECK(doc.saveIncremental(testFile));
        TEST_CHECK(doc.saveAsAtomic(testFile));
        std::cout << "[OK] Undo/Redo CoW exacto + composicion multi-capa + guardado .canvas" << std::endl;
    }

    // 3. Reabrir archivo .canvas y verificar fidelidad pixel a pixel y capas
    {
        CanvasDocument reopened;
        TEST_CHECK(reopened.openCanvasFile(testFile));
        TEST_CHECK(reopened.layers().size() == expectedLayers);
        TEST_CHECK(reopened.layers().back().node.name == "Sombra Multiply");
        TEST_CHECK(reopened.layers().back().node.blendMode == BlendMode::Multiply);

        std::vector<TileDirtyUpload> gpuUploads;
        reopened.syncComposite(gpuUploads, true);
        TEST_CHECK(reopened.compositeSurface().computeContentHash() == hashAfterStroke);
        std::cout << "[OK] Reapertura .canvas verificada con hash pixel exacto" << std::endl;
    }

    // 4. Pruebas Fase 3: RulerSystem (Lineal, Paralelas, Elipse, Simetria bilateral/radial + serializacion)
    {
        RulerSystem ruler;
        std::vector<ConstrainedPoint> pts;

        // 4a. Lineal horizontal pasando por (500, 400)
        RulerSpec lin{};
        lin.type = RulerType::Linear;
        lin.enabled = true;
        lin.anchorX = 500.0;
        lin.anchorY = 400.0;
        lin.angleDeg = 0.0;
        ruler.setSpec(lin);
        ruler.beginStroke(620.0, 490.0, pts);
        TEST_CHECK(pts.size() == 1);
        TEST_CHECK(std::abs(pts[0].x - 620.0) < 1e-6);
        TEST_CHECK(std::abs(pts[0].y - 400.0) < 1e-6);

        // 4b. Paralelas: anclada en punto inicial del trazo (300, 250) con angulo 90 deg (vertical x=300)
        RulerSpec par{};
        par.type = RulerType::Parallel;
        par.enabled = true;
        par.angleDeg = 90.0;
        ruler.setSpec(par);
        ruler.beginStroke(300.0, 250.0, pts);
        ruler.mapStrokePoint(385.0, 520.0, pts);
        TEST_CHECK(pts.size() == 1);
        TEST_CHECK(std::abs(pts[0].x - 300.0) < 1e-6);
        TEST_CHECK(std::abs(pts[0].y - 520.0) < 1e-6);

        // 4c. Elipse concéntrica
        RulerSpec ell{};
        ell.type = RulerType::Ellipse;
        ell.enabled = true;
        ell.anchorX = 500.0;
        ell.anchorY = 500.0;
        ell.radiusX = 200.0;
        ell.radiusY = 100.0;
        ell.concentricEllipse = true;
        ruler.setSpec(ell);
        ruler.beginStroke(600.0, 500.0, pts); // escala 0.5 => rx=100, ry=50
        ruler.mapStrokePoint(500.0, 700.0, pts);
        TEST_CHECK(pts.size() == 1);
        TEST_CHECK(std::abs(pts[0].x - 500.0) < 1e-4);
        TEST_CHECK(std::abs(pts[0].y - 550.0) < 1e-4);

        // 4d. Simetria bilateral (vertical alrededor de x=500) + radial 4 ejes (8 ramas con espejo)
        RulerSpec sym{};
        sym.type = RulerType::Symmetry;
        sym.enabled = true;
        sym.anchorX = 500.0;
        sym.anchorY = 400.0;
        sym.angleDeg = 0.0;
        sym.symmetryAxes = 1;
        ruler.setSpec(sym);
        ruler.beginStroke(420.0, 350.0, pts);
        TEST_CHECK(pts.size() == 2);
        TEST_CHECK(std::abs(pts[1].x - 580.0) < 1e-5);
        TEST_CHECK(std::abs(pts[1].y - 350.0) < 1e-5);

        sym.symmetryAxes = 4;
        sym.symmetryMirror = true;
        ruler.setSpec(sym);
        ruler.beginStroke(550.0, 420.0, pts);
        TEST_CHECK(pts.size() == 8);

        // Serializacion round-trip
        const std::string blob = ruler.serialize();
        RulerSpec decoded{};
        TEST_CHECK(RulerSystem::deserialize(blob, decoded));
        TEST_CHECK(decoded.type == RulerType::Symmetry);
        TEST_CHECK(decoded.symmetryAxes == 4);
        TEST_CHECK(std::abs(decoded.anchorX - 500.0) < 1e-5);

        std::vector<GuideSegment> segs;
        std::vector<GuideEllipse> ells;
        ruler.buildVisualGuides(1024, 1024, segs, ells);
        TEST_CHECK(segs.size() == 4);
        std::cout << "[OK] RulerSystem (Lineal, Paralelas, Elipse, Simetria 1..8 y serializacion)" << std::endl;
    }

    // 5. Pruebas Fase 3: Simetria en CanvasDocument (1 Undo atomico) + Grupos + Clipping Mask
    {
        CanvasDocument doc(512, 512, "Jerarquia y Clipping");
        BrushEngine engine;
        auto preset = BrushEngine::defaultPresets()[0];
        preset.baseSizePx = 28.0;
        preset.color = ColorRGBA8{220, 40, 40, 255};
        engine.setPreset(preset);

        // 5a. Trazo con simetria bilateral centrada en x=256
        RulerSpec sym{};
        sym.type = RulerType::Symmetry;
        sym.enabled = true;
        sym.anchorX = 256.0;
        sym.anchorY = 256.0;
        sym.symmetryAxes = 1;
        doc.setRulerSpec(sym);

        const auto symStroke = buildSyntheticStroke(156.0, 256.0, 176.0, 256.0, 10);
        TEST_CHECK(doc.beginStroke(engine, symStroke.front()));
        for (std::size_t i = 1; i < symStroke.size(); ++i) {
            TEST_CHECK(doc.continueStroke(engine, symStroke[i]));
        }
        doc.endStroke(engine);

        std::vector<TileDirtyUpload> gpuUploads;
        doc.syncComposite(gpuUploads, true);
        const ColorRGBA8 leftPx = doc.sampleCompositePixel(160, 256);
        const ColorRGBA8 rightPx = doc.sampleCompositePixel(352, 256);
        TEST_CHECK(leftPx.r > 180 && rightPx.r > 180);

        // Deshacer en 1 solo paso debe limpiar ambos lados
        TEST_CHECK(doc.undo());
        doc.syncComposite(gpuUploads, true);
        const ColorRGBA8 clearedRight = doc.sampleCompositePixel(352, 256);
        TEST_CHECK(clearedRight.r > 230 && clearedRight.g > 230 && clearedRight.b > 230); // papel claro

        // 5b. Grupo + Capa base + Capa Clipping Mask
        doc.setRulerSpec(RulerSpec{});
        const auto groupId = doc.addGroup("Personaje");
        TEST_CHECK(groupId != 0);
        const auto baseId = doc.addLayer("Silueta");
        doc.selectLayer(baseId);

        // Pintar un bloque opaco verde SOLO en [100..140, 100..140] sobre la capa base
        preset.color = ColorRGBA8{20, 180, 60, 255};
        preset.baseSizePx = 24.0;
        engine.setPreset(preset);
        const auto baseStroke = buildSyntheticStroke(120.0, 120.0, 122.0, 122.0, 6);
        TEST_CHECK(doc.beginStroke(engine, baseStroke.front()));
        for (std::size_t i = 1; i < baseStroke.size(); ++i) doc.continueStroke(engine, baseStroke[i]);
        doc.endStroke(engine);

        // Capa de sombra encima con clippingMask=true pintando cruzando hacia x=320 (fuera de Silueta)
        const auto clipId = doc.addLayer("Sombra Clipping");
        TEST_CHECK(doc.setLayerClipping(clipId, true));
        preset.color = ColorRGBA8{30, 40, 220, 255};
        preset.baseSizePx = 30.0;
        engine.setPreset(preset);
        const auto clipStroke = buildSyntheticStroke(120.0, 120.0, 320.0, 120.0, 24);
        TEST_CHECK(doc.beginStroke(engine, clipStroke.front()));
        for (std::size_t i = 1; i < clipStroke.size(); ++i) doc.continueStroke(engine, clipStroke[i]);
        doc.endStroke(engine);

        doc.syncComposite(gpuUploads, true);
        const ColorRGBA8 insideClip = doc.sampleCompositePixel(120, 120);
        const ColorRGBA8 outsideClip = doc.sampleCompositePixel(320, 120);
        // Dentro de Silueta debe verse azul (tinte de clip), fuera de Silueta debe quedar papel blanco (~246,244,238)
        TEST_CHECK(insideClip.b > 150);
        TEST_CHECK(outsideClip.r > 235 && outsideClip.g > 235 && outsideClip.b > 230);
        std::cout << "[OK] Simetria multi-trazo (1 Undo) + Grupos + Mascara de recorte (Clipping Mask)" << std::endl;

        // 6. Exportar e importar OpenRaster (.ora)
        const ExchangeReport expRep = ImageExchange::exportOpenRaster(doc, oraFile);
        TEST_CHECK(expRep.success);
        TEST_CHECK(expRep.format == "OpenRaster (.ora)");
        TEST_CHECK(expRep.layerCount >= 3);

        CanvasDocument importedDoc;
        const ExchangeReport impRep = ImageExchange::importOpenRaster(oraFile, importedDoc);
        TEST_CHECK(impRep.success);
        TEST_CHECK(importedDoc.logicalWidthPx() == 512);
        TEST_CHECK(importedDoc.logicalHeightPx() == 512);
        TEST_CHECK(importedDoc.layers().size() >= 3);
        importedDoc.syncComposite(gpuUploads, true);
        const ColorRGBA8 importedInside = importedDoc.sampleCompositePixel(120, 120);
        TEST_CHECK(importedInside.a == 255);
        std::cout << "[OK] Intercambio OpenRaster (.ora) exportado y reimportado en C++20 puro" << std::endl;
    }

    std::filesystem::remove(testFile);
    std::filesystem::remove(testFile + "-wal");
    std::filesystem::remove(testFile + "-shm");
    std::filesystem::remove(oraFile);

    // 7. Pruebas Fase 4: SurfaceSystem anclado al documento (Doc 05)
    {
        SurfaceSystem surfaces;
        const float h1 = surfaces.sampleHeight(PaperSurfaceType::ColdPressWatercolor, 137.4, 291.8, 1.0);
        const float h2 = surfaces.sampleHeight(PaperSurfaceType::ColdPressWatercolor, 137.4, 291.8, 1.0);
        TEST_CHECK(std::abs(h1 - h2) < 1e-6f);
        TEST_CHECK(h1 >= 0.0f && h1 <= 1.0f);

        // Periodicidad 256px seamless al cruzar límite de tile
        const float wA = surfaces.sampleHeight(PaperSurfaceType::LinenCanvas, 12.5, 44.25, 1.0);
        const float wB = surfaces.sampleHeight(PaperSurfaceType::LinenCanvas, 12.5 + 256.0, 44.25 + 512.0, 1.0);
        TEST_CHECK(std::abs(wA - wB) < 1e-5f);

        const float bristol = surfaces.sampleHeight(PaperSurfaceType::FineBristol, 61.3, 93.7, 1.0);
        const float charcoal = surfaces.sampleHeight(PaperSurfaceType::CharcoalLaid, 61.3, 93.7, 1.0);
        TEST_CHECK(std::abs(bristol - charcoal) > 1e-4f);
        std::cout << "[OK] SurfaceSystem determinista y periodico 256x256 en coordenadas de documento" << std::endl;
    }

    // 8. Pruebas Fase 4: Motor de Pinceles v2 (Caligrafico + Smudge + Grano de papel)
    {
        const auto presets = BrushEngine::defaultPresets();
        TEST_CHECK(presets.size() >= 6);

        CanvasDocument doc(512, 512, "Motor v2");
        doc.setPaperSurface(PaperSurfaceType::CharcoalLaid, 1.2, 0.85);

        BrushEngine engine;
        // 8a. Caligrafico
        BrushPreset cal = findPresetById(presets, "calligraphy_chisel");
        cal.color = ColorRGBA8{20, 20, 28, 255};
        engine.setPreset(cal);
        const auto sCal = buildSyntheticStroke(80.0, 120.0, 280.0, 160.0, 30);
        TEST_CHECK(doc.beginStroke(engine, sCal.front()));
        for (std::size_t i = 1; i < sCal.size(); ++i) TEST_CHECK(doc.continueStroke(engine, sCal[i]));
        const auto telCal = doc.endStroke(engine);
        TEST_CHECK(telCal.dabsEmitted > 10);

        // 8b. Pincel de mezcla / Smudge arrastrando pigmento desde x=140 hacia x=260
        const auto paintId = doc.addLayer("Pintura Base");
        doc.selectLayer(paintId);
        BrushPreset ink = findPresetById(presets, "inking_gpen");
        ink.baseSizePx = 28.0;
        ink.color = ColorRGBA8{220, 30, 30, 255};
        engine.setPreset(ink);
        const auto sPaint = buildSyntheticStroke(140.0, 260.0, 145.0, 260.0, 8);
        doc.beginStroke(engine, sPaint.front());
        for (std::size_t i = 1; i < sPaint.size(); ++i) doc.continueStroke(engine, sPaint[i]);
        doc.endStroke(engine);

        BrushPreset smudge = findPresetById(presets, "smudge_blend");
        smudge.baseSizePx = 24.0;
        smudge.smudgeLength = 0.85;
        smudge.colorRate = 0.0;
        engine.setPreset(smudge);
        const auto sSmudge = buildSyntheticStroke(142.0, 260.0, 210.0, 260.0, 20);
        doc.beginStroke(engine, sSmudge.front());
        for (std::size_t i = 1; i < sSmudge.size(); ++i) doc.continueStroke(engine, sSmudge[i]);
        doc.endStroke(engine);

        std::vector<TileDirtyUpload> gpuUploads;
        doc.syncComposite(gpuUploads, true);
        const ColorRGBA8 carried = doc.sampleCompositePixel(175, 260);
        TEST_CHECK(carried.r > carried.b + 20); // Arrastró rojo hacia la derecha
        std::cout << "[OK] Motor v2: punta caligrafica, grano de papel y smudge con arrastre real" << std::endl;
    }

    // 9. Pruebas Fase 4: Importador .myb (JSON) y .gbr (GIMP bitmap v2)
    {
        const std::string mybJson = R"({
            "version": 3,
            "settings": {
                "radius_logarithmic": {"base_value": 2.4},
                "opaque": {"base_value": 0.85},
                "elliptical_dab_ratio": {"base_value": 2.0},
                "smudge": {"base_value": 0.4},
                "smudge_length": {"base_value": 0.65},
                "tracking_noise": {"base_value": 0.3}
            }
        })";
        BrushPreset mybPreset{};
        const PresetCompatibilityReport mybRep =
            BrushImporter::importMyPaintJsonString(mybJson, "MiPincelMyPaint", mybPreset);
        TEST_CHECK(mybRep.success);
        TEST_CHECK(mybPreset.baseSizePx > 15.0);
        TEST_CHECK(std::abs(mybPreset.opacity - 0.85) < 1e-4);
        TEST_CHECK(mybPreset.aspectRatio < 0.7);
        TEST_CHECK(std::abs(mybPreset.colorRate - 0.6) < 1e-4);
        TEST_CHECK(std::abs(mybPreset.smudgeLength - 0.65) < 1e-4);
        TEST_CHECK(!mybRep.unsupportedParams.empty());

        // Generar .gbr v2 sintético 8x8 grayscale big-endian y reimportarlo
        const std::string gbrPath = (std::filesystem::temp_directory_path() / "phase4_test_brush.gbr").string();
        {
            std::ofstream ofs(gbrPath, std::ios::binary);
            auto writeBE32 = [&](std::uint32_t v) {
                const std::uint8_t b[4] = {
                    static_cast<std::uint8_t>((v >> 24) & 0xFF),
                    static_cast<std::uint8_t>((v >> 16) & 0xFF),
                    static_cast<std::uint8_t>((v >> 8) & 0xFF),
                    static_cast<std::uint8_t>(v & 0xFF)
                };
                ofs.write(reinterpret_cast<const char*>(b), 4);
            };
            const std::string bname = "PuntaPrueba";
            const std::uint32_t headerSize = 28U + static_cast<std::uint32_t>(bname.size()) + 1U;
            writeBE32(headerSize);
            writeBE32(2);          // version 2
            writeBE32(8);          // width
            writeBE32(8);          // height
            writeBE32(1);          // bytesPerPixel (grayscale)
            ofs.write("GIMP", 4);  // magic
            writeBE32(25);         // spacing 25%
            ofs.write(bname.c_str(), static_cast<std::streamsize>(bname.size() + 1));
            for (int i = 0; i < 64; ++i) {
                const std::uint8_t px = static_cast<std::uint8_t>((i == 27 || i == 28) ? 240 : 80);
                ofs.write(reinterpret_cast<const char*>(&px), 1);
            }
        }
        BrushPreset gbrPreset{};
        const PresetCompatibilityReport gbrRep = BrushImporter::importFromFile(gbrPath, gbrPreset);
        TEST_CHECK(gbrRep.success);
        TEST_CHECK(gbrPreset.tipKind == TipKind::CustomBitmap);
        TEST_CHECK(gbrPreset.customTipWidth == 8 && gbrPreset.customTipHeight == 8);
        TEST_CHECK(gbrPreset.customTipAlpha.size() == 64);
        std::filesystem::remove(gbrPath);
        std::cout << "[OK] BrushImporter (.myb JSON + .gbr v2 binario + informe honesto)" << std::endl;
    }

    // 10. Pruebas Fase 4: Flipbook unificado (holdFrames + Onion Skin) y persistencia .canvas v2
    {
        const std::string f4File = (std::filesystem::temp_directory_path() / "phase4_flipbook.canvas").string();
        std::filesystem::remove(f4File);

        {
            CanvasDocument doc(512, 512, "Flipbook Test");
            doc.setPaperSurface(PaperSurfaceType::ColdPressWatercolor, 1.5, 0.72);

            const auto sheet1 = doc.activeLayerId();
            TEST_CHECK(doc.setLayerHoldFrames(sheet1, 3));

            BrushEngine engine;
            auto ink = BrushEngine::defaultPresets()[0];
            ink.baseSizePx = 26.0;
            ink.color = ColorRGBA8{20, 40, 200, 255};
            engine.setPreset(ink);
            const auto s1 = buildSyntheticStroke(120.0, 120.0, 124.0, 124.0, 6);
            doc.beginStroke(engine, s1.front());
            for (std::size_t i = 1; i < s1.size(); ++i) doc.continueStroke(engine, s1[i]);
            doc.endStroke(engine);

            const auto sheet2 = doc.addLayer("Hoja 2");
            TEST_CHECK(doc.setLayerHoldFrames(sheet2, 4));
            ink.color = ColorRGBA8{200, 40, 20, 255};
            engine.setPreset(ink);
            const auto s2 = buildSyntheticStroke(320.0, 320.0, 324.0, 324.0, 6);
            doc.beginStroke(engine, s2.front());
            for (std::size_t i = 1; i < s2.size(); ++i) doc.continueStroke(engine, s2[i]);
            doc.endStroke(engine);

            // Modo Flipbook con Onion Skin activado en Hoja 2: Hoja 1 (120,120) se ve como fantasma tenue
            doc.setFlipbookMode(true);
            doc.setOnionSkin(true);
            std::vector<TileDirtyUpload> gpuUploads;
            doc.syncComposite(gpuUploads, true);
            const ColorRGBA8 ghostPx = doc.sampleCompositePixel(122, 122);
            const ColorRGBA8 curPx = doc.sampleCompositePixel(322, 322);
            TEST_CHECK(curPx.r > 150);
            TEST_CHECK(ghostPx.r > ghostPx.b || ghostPx.b < 245); // fantasma cálido sobre papel

            // Paso Flipbook (+1) vuelve a Hoja 1
            const auto nextSheet = doc.stepFlipbookLayer(+1);
            TEST_CHECK(nextSheet == sheet1);

            TEST_CHECK(doc.saveAsAtomic(f4File));
        }

        {
            CanvasDocument reopened;
            TEST_CHECK(reopened.openCanvasFile(f4File));
            TEST_CHECK(reopened.paperSurfaceType() == PaperSurfaceType::ColdPressWatercolor);
            TEST_CHECK(std::abs(reopened.paperGrainScale() - 1.5) < 1e-4);
            TEST_CHECK(std::abs(reopened.paperGrainStrength() - 0.72) < 1e-4);

            bool foundHold3 = false;
            bool foundHold4 = false;
            for (const auto& l : reopened.layers()) {
                if (l.node.holdFrames == 3) foundHold3 = true;
                if (l.node.holdFrames == 4) foundHold4 = true;
            }
            TEST_CHECK(foundHold3 && foundHold4);
        }

        std::filesystem::remove(f4File);
        std::filesystem::remove(f4File + "-wal");
        std::filesystem::remove(f4File + "-shm");
        std::cout << "[OK] Flipbook unificado (holdFrames + Onion Skin) y persistencia .canvas v2" << std::endl;
    }

    // 11. Pruebas Motor Maduro: Calibracion universal de papel, textura dual, Opacidad x Flujo y curvas
    {
        SurfaceSystem surf;
        const float rawMid = 0.70f;
        const float highContrast = SurfaceSystem::calibrateHeight(rawMid, 1.8, 0.0);
        const float brightShift = SurfaceSystem::calibrateHeight(rawMid, 1.0, 0.25);
        TEST_CHECK(highContrast > rawMid);
        TEST_CHECK(std::abs(brightShift - 0.95f) < 1e-4f);

        // Curva multipunto
        ResponseCurve curve{};
        curve.enabled = true;
        curve.minOut = 0.0;
        curve.maxOut = 1.0;
        curve.pointCount = 3;
        curve.ptsX = {0.0f, 0.5f, 1.0f};
        curve.ptsY = {0.1f, 0.8f, 1.0f};
        TEST_CHECK(std::abs(curve.evaluate(0.25) - 0.45) < 1e-4);
        TEST_CHECK(std::abs(curve.evaluate(0.50) - 0.80) < 1e-4);

        // Presets Tiza Pastel y Crayon Cera + separacion Opacidad vs Flujo
        const auto presets = BrushEngine::defaultPresets();
        TEST_CHECK(presets.size() >= 8);
        bool hasChalk = false, hasCrayon = false;
        for (const auto& pr : presets) {
            if (pr.tipKind == TipKind::BitmapChalk) hasChalk = true;
            if (pr.id == "wax_crayon") hasCrayon = true;
        }
        TEST_CHECK(hasChalk && hasCrayon);

        CanvasDocument doc(512, 512, "Dual Texture Test");
        doc.setPaperSurface(PaperSurfaceType::CharcoalLaid, 1.0, 0.90);
        doc.setPaperCalibration(1.0, 0.90, 1.6, 0.0);

        BrushEngine engine;
        BrushPreset chalk = findPresetById(presets, "chalk_pastel"); // Tiza Pastel
        chalk.baseSizePx = 30.0;
        chalk.opacity = 0.45;
        chalk.flow = 0.55;
        chalk.color = ColorRGBA8{30, 60, 180, 255};
        engine.setPreset(chalk);

        const auto sChalk = buildSyntheticStroke(100.0, 200.0, 260.0, 200.0, 25);
        TEST_CHECK(doc.beginStroke(engine, sChalk.front()));
        for (std::size_t i = 1; i < sChalk.size(); ++i) doc.continueStroke(engine, sChalk[i]);
        doc.endStroke(engine);

        std::vector<TileDirtyUpload> uploads;
        doc.syncComposite(uploads, true);
        // Al tener opacity=0.45 y grano poroso sobre papel claro (~246,244,238),
        // debe haber depósito azul en las crestas sin saturar ningún píxel al 100%
        bool hasChalkDeposit = false;
        int minRedChannel = 255;
        for (int py = 185; py <= 215; ++py) {
            for (int px = 165; px <= 195; ++px) {
                const ColorRGBA8 c = doc.sampleCompositePixel(px, py);
                if (c.b > c.r + 12) hasChalkDeposit = true;
                minRedChannel = std::min<int>(minRedChannel, c.r);
            }
        }
        TEST_CHECK(hasChalkDeposit);
        TEST_CHECK(minRedChannel >= 120); // opacity 0.45 impide llegar a rojo=30 del color puro
        std::cout << "[OK] Calibracion universal, textura dual (tiza/crayon), curvas y Opacidad x Flujo" << std::endl;
    }

    // 12. Pruebas Importadores Clean-Room: .ABR (v1), .KPP (PNG tEXt XML) y .SUT (SQLite)
    {
        // 12a. .ABR v1 sintético con 1 pincel paramétrico
        std::vector<std::uint8_t> abrBytes;
        auto pushBe16 = [&](std::uint16_t v) {
            abrBytes.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
            abrBytes.push_back(static_cast<std::uint8_t>(v & 0xFF));
        };
        auto pushBe32 = [&](std::uint32_t v) {
            abrBytes.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
            abrBytes.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
            abrBytes.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
            abrBytes.push_back(static_cast<std::uint8_t>(v & 0xFF));
        };
        pushBe16(1); // version 1
        pushBe16(1); // count 1
        pushBe16(1); // brush type 1 (computed)
        pushBe32(14); // payload size
        pushBe32(0);  // misc
        pushBe16(22); // radius = 22 -> diameter 44px
        pushBe16(18); // spacing = 18%
        pushBe16(static_cast<std::uint16_t>(-30)); // angle
        pushBe16(50); // roundness = 50% -> aspectRatio 0.5
        pushBe16(85); // hardness = 85%
        const auto abrBatch = BrushImporter::importAbrBytes(abrBytes, "AbrPrueba");
        TEST_CHECK(abrBatch.success);
        TEST_CHECK(abrBatch.presets.size() == 1);
        TEST_CHECK(std::abs(abrBatch.presets[0].baseSizePx - 44.0) < 1e-4);
        TEST_CHECK(std::abs(abrBatch.presets[0].aspectRatio - 0.50) < 1e-4);

        // 12b. .KPP PNG sintético con chunk tEXt "preset" XML
        std::vector<std::uint8_t> kppBytes = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
        auto appendPngChunk = [&](const char tag[4], const std::vector<std::uint8_t>& payload) {
            const std::uint32_t len = static_cast<std::uint32_t>(payload.size());
            kppBytes.push_back(static_cast<std::uint8_t>((len >> 24) & 0xFF));
            kppBytes.push_back(static_cast<std::uint8_t>((len >> 16) & 0xFF));
            kppBytes.push_back(static_cast<std::uint8_t>((len >> 8) & 0xFF));
            kppBytes.push_back(static_cast<std::uint8_t>(len & 0xFF));
            kppBytes.insert(kppBytes.end(), tag, tag + 4);
            kppBytes.insert(kppBytes.end(), payload.begin(), payload.end());
            kppBytes.insert(kppBytes.end(), 4, 0); // CRC dummy (decodificador clean-room no falla por CRC en test)
        };
        std::vector<std::uint8_t> ihdr = {0,0,0,2, 0,0,0,2, 8,0, 0,0,0};
        appendPngChunk("IHDR", ihdr);
        const std::string kppXml =
            "<Preset name=\"Tinta KPP Prueba\" painter=\"pixelbrush\">"
            "<param name=\"size\">36</param>"
            "<param name=\"OpacityValue\">0.82</param>"
            "<param name=\"FlowValue\">0.64</param>"
            "<param name=\"Texture/Pattern/Enabled\">true</param>"
            "<param name=\"Texture/Pattern/Strength\">0.55</param>"
            "</Preset>";
        std::vector<std::uint8_t> textPayload;
        const std::string kw = "preset";
        textPayload.insert(textPayload.end(), kw.begin(), kw.end());
        textPayload.push_back(0);
        textPayload.insert(textPayload.end(), kppXml.begin(), kppXml.end());
        appendPngChunk("tEXt", textPayload);
        appendPngChunk("IEND", {});

        BrushPreset kppPreset{};
        const PresetCompatibilityReport kppRep = BrushImporter::importKppBytes(kppBytes, "KppTest", kppPreset);
        TEST_CHECK(kppRep.success);
        TEST_CHECK(kppPreset.name == "Tinta KPP Prueba");
        TEST_CHECK(std::abs(kppPreset.baseSizePx - 36.0) < 1e-4);
        TEST_CHECK(std::abs(kppPreset.opacity - 0.82) < 1e-4);
        TEST_CHECK(std::abs(kppPreset.flow - 0.64) < 1e-4);
        TEST_CHECK(kppPreset.hasPaperGrain);

        // 12c. .SUT SQLite sintético con tablas Node, Variant y MaterialFile (PNG real comprimido con miniz)
        const std::string sutPath = (std::filesystem::temp_directory_path() / "phase5_test_brush.sut").string();
        std::filesystem::remove(sutPath);
        {
            sqlite3* db = nullptr;
            TEST_CHECK(sqlite3_open_v2(sutPath.c_str(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) == SQLITE_OK);
            TEST_CHECK(sqlite3_exec(db,
                "CREATE TABLE Node(NodeName TEXT, NodeVariantId INTEGER);"
                "CREATE TABLE Variant(VariantId INTEGER, BrushSize REAL, BrushInterval REAL, BrushOpacity REAL, BrushHardness REAL);"
                "CREATE TABLE MaterialFile(FileData BLOB);"
                "INSERT INTO Node VALUES('Pluma CSP Test', 7);"
                "INSERT INTO Variant VALUES(7, 28.0, 12.0, 90.0, 75.0);",
                nullptr, nullptr, nullptr) == SQLITE_OK);

            // Construir mini PNG 2x2 grayscale válido con miniz
            std::vector<std::uint8_t> pngTip = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
            auto pushPngChunk = [&](const char tag[4], const std::vector<std::uint8_t>& pl) {
                const std::uint32_t len = static_cast<std::uint32_t>(pl.size());
                pngTip.push_back(static_cast<std::uint8_t>((len >> 24) & 0xFF));
                pngTip.push_back(static_cast<std::uint8_t>((len >> 16) & 0xFF));
                pngTip.push_back(static_cast<std::uint8_t>((len >> 8) & 0xFF));
                pngTip.push_back(static_cast<std::uint8_t>(len & 0xFF));
                pngTip.insert(pngTip.end(), tag, tag + 4);
                pngTip.insert(pngTip.end(), pl.begin(), pl.end());
                pngTip.insert(pngTip.end(), 4, 0);
            };
            pushPngChunk("IHDR", {0,0,0,2, 0,0,0,2, 8,0, 0,0,0});
            const std::uint8_t scan[6] = {0, 0, 255, 0, 255, 0};
            mz_ulong cmpLen = mz_compressBound(sizeof(scan));
            std::vector<std::uint8_t> cmp(cmpLen);
            TEST_CHECK(mz_compress(cmp.data(), &cmpLen, scan, sizeof(scan)) == MZ_OK);
            cmp.resize(cmpLen);
            pushPngChunk("IDAT", cmp);
            pushPngChunk("IEND", {});

            sqlite3_stmt* ins = nullptr;
            TEST_CHECK(sqlite3_prepare_v2(db, "INSERT INTO MaterialFile(FileData) VALUES(?);", -1, &ins, nullptr) == SQLITE_OK);
            sqlite3_bind_blob(ins, 1, pngTip.data(), static_cast<int>(pngTip.size()), SQLITE_TRANSIENT);
            TEST_CHECK(sqlite3_step(ins) == SQLITE_DONE);
            sqlite3_finalize(ins);
            sqlite3_close_v2(db);
        }

        BrushPreset sutPreset{};
        const PresetCompatibilityReport sutRep = BrushImporter::importSutFile(sutPath, sutPreset);
        TEST_CHECK(sutRep.success);
        TEST_CHECK(sutPreset.name == "Pluma CSP Test");
        TEST_CHECK(std::abs(sutPreset.baseSizePx - 28.0) < 1e-4);
        TEST_CHECK(sutPreset.tipKind == TipKind::CustomBitmap);
        TEST_CHECK(sutPreset.customTipWidth == 2 && sutPreset.customTipHeight == 2);
        std::filesystem::remove(sutPath);

        std::cout << "[OK] Importadores clean-room .abr, .kpp y .sut verificados" << std::endl;
    }

    // 13. Pruebas Pincel Dual + importador nativo clean-room .tpl (8BTP)
    {
        // 13a. Verificar que el Pincel Dual esculpe/modula la máscara principal de forma determinista
        auto runDualCoverage = [](bool enabled, DualBrushMode mode) -> double {
            TiledLayerSurface layer(1, 1);
            BrushEngine eng;
            BrushPreset pr{};
            pr.id = "dual_test";
            pr.name = "Dual Test";
            pr.baseSizePx = 36.0;
            pr.hardness = 0.95;
            pr.opacity = 1.0;
            pr.flow = 0.45;
            pr.spacingRatio = 0.20;
            pr.tipKind = TipKind::ProceduralCircle;
            pr.color = ColorRGBA8{20, 30, 40, 255};
            pr.dualBrushEnabled = enabled;
            pr.dualBrushMode = mode;
            pr.dualSizeRatio = 1.25;
            pr.dualSpacingRatio = 0.70;
            pr.dualTipKind = TipKind::CustomBitmap;
            pr.dualTipWidth = 8;
            pr.dualTipHeight = 8;
            pr.dualTipAlpha.resize(64);
            for (int y = 0; y < 8; ++y) {
                for (int x = 0; x < 8; ++x) {
                    pr.dualTipAlpha[static_cast<std::size_t>(y * 8 + x)] =
                        (x < 4 && y < 6) ? 0.95f : 0.0f;
                }
            }
            eng.setPreset(pr);

            NormalizedInputSample s{};
            s.pressure = 1.0;
            s.docX = 36.0;
            s.docY = 128.0;
            s.timestampUs = 0;
            eng.beginStroke(layer, s);
            for (int k = 1; k <= 16; ++k) {
                s.docX = 36.0 + k * 10.0;
                s.timestampUs = static_cast<std::int64_t>(k) * 8000;
                eng.continueStroke(layer, s);
            }
            eng.endStroke(layer, 1);

            const std::uint8_t* px = layer.tilePixels(0, 0);
            double sumA = 0.0;
            if (px) {
                for (int i = 0; i < kTileSize * kTileSize; ++i) {
                    sumA += static_cast<double>(px[i * 4 + 3]) / 255.0;
                }
            }
            return sumA;
        };

        const double covOff = runDualCoverage(false, DualBrushMode::Multiply);
        const double covMul = runDualCoverage(true, DualBrushMode::Multiply);
        const double covBurn = runDualCoverage(true, DualBrushMode::LinearBurn);
        const double covDark = runDualCoverage(true, DualBrushMode::Darken);
        TEST_CHECK(covOff > 1000.0);
        TEST_CHECK(covMul > 10.0 && covMul < covOff * 0.85);
        TEST_CHECK(covBurn > 1.0 && covBurn < covOff * 0.85);
        TEST_CHECK(covDark > 10.0 && covDark < covOff * 0.90);

        // 13b. .TPL (8BTP) sintético con tpbd (2 puntas), tppa (1 patrón) y tptp (1 PbTl duplicado + 1 cropTool ignorado)
        auto pushBe16 = [](std::vector<std::uint8_t>& out, std::uint16_t v) {
            out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
            out.push_back(static_cast<std::uint8_t>(v & 0xFF));
        };
        auto pushBe32 = [](std::vector<std::uint8_t>& out, std::uint32_t v) {
            out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
            out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
            out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
            out.push_back(static_cast<std::uint8_t>(v & 0xFF));
        };
        auto pushBe64Double = [&](std::vector<std::uint8_t>& out, double val) {
            std::uint64_t bits = 0;
            std::memcpy(&bits, &val, sizeof(bits));
            pushBe32(out, static_cast<std::uint32_t>((bits >> 32) & 0xFFFFFFFFULL));
            pushBe32(out, static_cast<std::uint32_t>(bits & 0xFFFFFFFFULL));
        };
        auto pushRaw = [](std::vector<std::uint8_t>& out, const char* s, std::size_t n) {
            out.insert(out.end(), reinterpret_cast<const std::uint8_t*>(s), reinterpret_cast<const std::uint8_t*>(s) + n);
        };
        auto pushUtf16 = [&](std::vector<std::uint8_t>& out, const std::string& s, bool nullTerm = false) {
            pushBe32(out, static_cast<std::uint32_t>(s.size() + (nullTerm ? 1 : 0)));
            for (unsigned char c : s) pushBe16(out, c);
            if (nullTerm) pushBe16(out, 0);
        };
        auto pushKey = [&](std::vector<std::uint8_t>& out, const std::string& k) {
            if (k.size() == 4) {
                pushBe32(out, 0);
                pushRaw(out, k.data(), 4);
            } else {
                pushBe32(out, static_cast<std::uint32_t>(k.size()));
                pushRaw(out, k.data(), k.size());
            }
        };
        auto makeSampleTip = [&](const std::string& uuid, std::uint8_t val) {
            std::vector<std::uint8_t> item;
            item.push_back(static_cast<std::uint8_t>(uuid.size()));
            pushRaw(item, uuid.data(), uuid.size());
            item.resize(item.size() + 10, 0); // 10 bytes metadata (minorVer 1)
            pushBe32(item, 0); pushBe32(item, 0); pushBe32(item, 4); pushBe32(item, 4); // bounds 4x4
            pushBe16(item, 8); // depth 8
            item.push_back(0); // raw uncompressed
            item.insert(item.end(), 16, val);
            return item;
        };

        std::vector<std::uint8_t> tpbd;
        for (const auto& tip : {makeSampleTip("11111111-1111-1111-1111-111111111111", 220),
                                makeSampleTip("22222222-2222-2222-2222-222222222222", 160)}) {
            pushBe32(tpbd, static_cast<std::uint32_t>(tip.size()));
            tpbd.insert(tpbd.end(), tip.begin(), tip.end());
            while ((tpbd.size() % 4) != 0) tpbd.push_back(0);
        }

        std::vector<std::uint8_t> patPayload;
        pushBe32(patPayload, 1); // version
        pushBe32(patPayload, 1); // mode = grayscale
        pushBe16(patPayload, 4); // h
        pushBe16(patPayload, 4); // w
        pushUtf16(patPayload, "LienzoPrueba", true);
        const std::string patUuid = "33333333-3333-3333-3333-333333333333";
        patPayload.push_back(static_cast<std::uint8_t>(patUuid.size()));
        pushRaw(patPayload, patUuid.data(), patUuid.size());
        // Virtual memory array header
        pushBe32(patPayload, 3); // vma version
        std::vector<std::uint8_t> chanData;
        pushBe32(chanData, 8); // depth
        pushBe32(chanData, 0); pushBe32(chanData, 0); pushBe32(chanData, 4); pushBe32(chanData, 4); // top,left,bottom,right
        pushBe16(chanData, 8); // depth2
        chanData.push_back(0); // compr = raw
        chanData.insert(chanData.end(), 16, 180);
        const std::uint32_t vmaLen = static_cast<std::uint32_t>(16 + 4 + 4 + chanData.size());
        pushBe32(patPayload, vmaLen);
        pushBe32(patPayload, 0); pushBe32(patPayload, 0); pushBe32(patPayload, 4); pushBe32(patPayload, 4);
        pushBe32(patPayload, 1); // 1 channel
        pushBe32(patPayload, 1); // written flag
        pushBe32(patPayload, static_cast<std::uint32_t>(chanData.size()));
        patPayload.insert(patPayload.end(), chanData.begin(), chanData.end());

        std::vector<std::uint8_t> tppa;
        pushBe32(tppa, static_cast<std::uint32_t>(patPayload.size()));
        tppa.insert(tppa.end(), patPayload.begin(), patPayload.end());

        auto appendBrushDesc = [&](std::vector<std::uint8_t>& out, const std::string& name, const std::string& toolClass) {
            pushUtf16(out, name, false);
            pushBe32(out, 16); // descriptor version
            pushUtf16(out, "", false); // root class name
            pushKey(out, toolClass);
            if (toolClass == "PbTl") {
                pushBe32(out, 3); // items: Brsh, dualBrush, useTexture
                // Brsh
                pushKey(out, "Brsh"); pushRaw(out, "Objc", 4);
                pushUtf16(out, "", false); pushKey(out, "sampledBrush");
                pushBe32(out, 3);
                pushKey(out, "Dmtr"); pushRaw(out, "UntF#Pxl", 8); pushBe64Double(out, 32.0);
                pushKey(out, "Spcn"); pushRaw(out, "UntF#Prc", 8); pushBe64Double(out, 12.0);
                pushKey(out, "sampledData"); pushRaw(out, "TEXT", 4); pushUtf16(out, "11111111-1111-1111-1111-111111111111", true);
                // dualBrush (incluye useDualBrush, igual que Photoshop real)
                pushKey(out, "dualBrush"); pushRaw(out, "Objc", 4);
                pushUtf16(out, "", false); pushKey(out, "dualBrush");
                pushBe32(out, 3);
                pushKey(out, "useDualBrush"); pushRaw(out, "bool", 4); out.push_back(1);
                pushKey(out, "BlnM"); pushRaw(out, "enum", 4); pushKey(out, "BlnM"); pushKey(out, "Lbrn");
                pushKey(out, "Brsh"); pushRaw(out, "Objc", 4);
                pushUtf16(out, "", false); pushKey(out, "sampledBrush");
                pushBe32(out, 2);
                pushKey(out, "Dmtr"); pushRaw(out, "UntF#Pxl", 8); pushBe64Double(out, 48.0);
                pushKey(out, "sampledData"); pushRaw(out, "TEXT", 4); pushUtf16(out, "22222222-2222-2222-2222-222222222222", true);
                // useTexture
                pushKey(out, "useTexture"); pushRaw(out, "bool", 4); out.push_back(1);
            } else {
                pushBe32(out, 0);
            }
        };

        std::vector<std::uint8_t> tptp;
        pushBe32(tptp, 3);
        appendBrushDesc(tptp, "TizaPrueba", "PbTl");
        appendBrushDesc(tptp, "TizaPrueba", "PbTl"); // duplicado -> debe deduplicarse
        appendBrushDesc(tptp, "Recorte", "cropTool"); // herramienta no pincel -> debe ignorarse

        std::vector<std::uint8_t> tplBytes;
        pushRaw(tplBytes, "8BTP", 4);
        pushBe32(tplBytes, 3); // version
        pushBe32(tplBytes, 3); // 3 sections
        pushRaw(tplBytes, "8BIMtpbd", 8); pushBe32(tplBytes, static_cast<std::uint32_t>(tpbd.size())); tplBytes.insert(tplBytes.end(), tpbd.begin(), tpbd.end());
        pushRaw(tplBytes, "8BIMtppa", 8); pushBe32(tplBytes, static_cast<std::uint32_t>(tppa.size())); tplBytes.insert(tplBytes.end(), tppa.begin(), tppa.end());
        pushRaw(tplBytes, "8BIMtptp", 8); pushBe32(tplBytes, static_cast<std::uint32_t>(tptp.size())); tplBytes.insert(tplBytes.end(), tptp.begin(), tptp.end());

        const BrushImportBatch tplBatch = BrushImporter::importTplBytes(tplBytes, "Sintetico");
        TEST_CHECK(tplBatch.presets.size() == 1);
        const BrushPreset& tp = tplBatch.presets[0];
        TEST_CHECK(tp.name == "TizaPrueba");
        TEST_CHECK(std::abs(tp.baseSizePx - 32.0) < 1e-4);
        TEST_CHECK(tp.customTipWidth == 4 && tp.customTipHeight == 4);
        TEST_CHECK(tp.dualBrushEnabled);
        TEST_CHECK(tp.dualBrushMode == DualBrushMode::LinearBurn);
        TEST_CHECK(tp.dualTipWidth == 4 && tp.dualTipHeight == 4);
        TEST_CHECK(std::abs(tp.dualSizeRatio - 1.5) < 1e-4);
        std::cout << "[OK] Pincel Dual + importador nativo .tpl (8BTP) verificados" << std::endl;
    }

    // 14. Pruebas Fase A: interpolación y variación por huella individual, esquinas rotadas sin recorte y borde suave
    {
        // 14a. Esquinas de punta CustomBitmap rotada 45° no se recortan por el bounding box
        TiledLayerSurface rotLayer(1, 1);
        BrushEngine rotEng;
        BrushPreset sq{};
        sq.id = "rot_square";
        sq.name = "Square Rot";
        sq.baseSizePx = 40.0; // radio = 20, diagonal esquina = ~28.2 px
        sq.angleDeg = 45.0;
        sq.opacity = 1.0;
        sq.flow = 1.0;
        sq.tipKind = TipKind::CustomBitmap;
        sq.customTipWidth = 8;
        sq.customTipHeight = 8;
        sq.customTipAlpha.assign(64, 1.0f);
        sq.color = ColorRGBA8{20, 20, 20, 255};
        rotEng.setPreset(sq);

        NormalizedInputSample dot{};
        dot.docX = 128.0;
        dot.docY = 128.0;
        dot.pressure = 1.0;
        rotEng.beginStroke(rotLayer, dot);
        rotEng.endStroke(rotLayer, 1);

        const std::uint8_t* rpx = rotLayer.tilePixels(0, 0);
        auto alphaAt = [&](int x, int y) -> std::uint8_t {
            return rpx ? rpx[(y * kTileSize + x) * 4 + 3] : 0;
        };
        // A 24px del centro sobre el eje +X (antes se recortaba en radius+1 = 21px!)
        TEST_CHECK(alphaAt(152, 128) > 100);
        // El borde exterior bilinear se desvanece suavemente hasta 0 fuera de la esquina rotada
        TEST_CHECK(alphaAt(157, 128) < 200);
        TEST_CHECK(alphaAt(162, 128) == 0);

        // 14b. Un solo segmento rápido con scatterCount=2 y scatterRatio>0 genera huellas distintas por dab
        TiledLayerSurface segLayer(1, 1);
        BrushEngine segEng;
        BrushPreset sc{};
        sc.id = "scatter_fast";
        sc.name = "Scatter Fast";
        sc.baseSizePx = 16.0;
        sc.spacingRatio = 0.25;
        sc.scatterRatio = 0.90;
        sc.scatterCount = 2;
        sc.scatterBothAxes = false; // Solo perpendicular al trazo
        sc.rotationJitter = 0.85;
        sc.roundnessJitter = 0.60;
        sc.minRoundness = 0.25;
        sc.randomFlipX = true;
        sc.opacity = 1.0;
        sc.flow = 0.85;
        sc.tipKind = TipKind::ProceduralEllipse;
        sc.aspectRatio = 0.65;
        sc.color = ColorRGBA8{20, 20, 20, 255};
        segEng.setPreset(sc);

        NormalizedInputSample p0{}; p0.docX = 40.0; p0.docY = 128.0; p0.pressure = 0.30; p0.timestampUs = 0;
        NormalizedInputSample p1{}; p1.docX = 200.0; p1.docY = 128.0; p1.pressure = 1.00; p1.timestampUs = 16000;
        segEng.beginStroke(segLayer, p0);
        segEng.continueStroke(segLayer, p1);
        const StrokeTelemetry tel = segEng.endStroke(segLayer, 1);

        // Deben haberse emitido múltiples pares (scatterCount=2) con dispersión vertical en distintos Y
        TEST_CHECK(tel.dabsEmitted >= 20);
        const std::uint8_t* spx = segLayer.tilePixels(0, 0);
        int spreadRows = 0;
        for (int y = 100; y <= 156; ++y) {
            bool any = false;
            for (int x = 50; x <= 190; ++x) {
                if (spx[(y * kTileSize + x) * 4 + 3] > 20) { any = true; break; }
            }
            if (any) ++spreadRows;
        }
        TEST_CHECK(spreadRows >= 28);
        std::cout << "[OK] Fase A: interpolacion por huella, dispersión perpendicular, flip y esquinas sin recorte" << std::endl;
    }

    // 15. Pruebas Fase B: máscara dual acumulada persistente por baldosa (>20 huellas duales),
    //     cruce multi-baldosa, recomposición retroactiva y dinámicas duales (ángulo, ambos ejes, flip aleatorio)
    {
        // 15a. Trazo largo (>20 huellas duales) comparando sin Dual vs con Dual Multiply sobre 2x1 baldosas
        TiledLayerSurface noDualLayer(2, 1);
        TiledLayerSurface dualLayer(2, 1);

        BrushPreset baseP{};
        baseP.id = "dual_persist";
        baseP.name = "Dual Persist";
        baseP.baseSizePx = 28.0;
        baseP.spacingRatio = 0.20;
        baseP.opacity = 1.0;
        baseP.flow = 0.55;
        baseP.hardness = 0.85;
        baseP.tipKind = TipKind::ProceduralCircle;
        baseP.color = ColorRGBA8{20, 30, 50, 255};

        // Punta dual con patrón de franjas/huecos reales (50% abierto, 50% cerrado)
        baseP.dualTipKind = TipKind::CustomBitmap;
        baseP.dualTipWidth = 8;
        baseP.dualTipHeight = 8;
        baseP.dualTipAlpha.assign(64, 0.0f);
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                baseP.dualTipAlpha[static_cast<std::size_t>(y * 8 + x)] =
                    (((x / 2) + (y / 2)) % 2 == 0) ? 1.0f : 0.0f;
            }
        }
        baseP.dualBrushMode = DualBrushMode::Multiply;
        baseP.dualSizeRatio = 1.0;
        baseP.dualSpacingRatio = 0.65; // ~26 huellas duales a lo largo de 460 px
        baseP.dualScatterRatio = 0.0;
        baseP.dualAngleDeg = 0.0;
        baseP.dualCount = 1;

        auto runLongStroke = [&](TiledLayerSurface& layer, const BrushPreset& preset) -> StrokeTelemetry {
            BrushEngine eng;
            eng.setPreset(preset);
            // Ida de x=20 a x=480 cruzando la frontera de baldosa x=256
            NormalizedInputSample s{};
            s.docX = 20.0; s.docY = 128.0; s.pressure = 1.0; s.timestampUs = 0;
            eng.beginStroke(layer, s);
            for (int i = 1; i <= 46; ++i) {
                s.docX = 20.0 + i * 10.0;
                s.docY = 128.0;
                s.timestampUs = static_cast<std::uint64_t>(i * 8000);
                eng.continueStroke(layer, s);
            }
            // Retorno sobre el inicio (x=480 -> x=20) para verificar que la máscara inicial sigue intacta
            for (int i = 1; i <= 46; ++i) {
                s.docX = 480.0 - i * 10.0;
                s.docY = 128.0;
                s.timestampUs = static_cast<std::uint64_t>((46 + i) * 8000);
                eng.continueStroke(layer, s);
            }
            return eng.endStroke(layer, 1);
        };

        baseP.dualBrushEnabled = false;
        const StrokeTelemetry tNoDual = runLongStroke(noDualLayer, baseP);
        baseP.dualBrushEnabled = true;
        const StrokeTelemetry tDual = runLongStroke(dualLayer, baseP);

        TEST_CHECK(tNoDual.dabsEmitted > 80);
        TEST_CHECK(tDual.dabsEmitted > 80);

        auto tileAlphaSum = [](const TiledLayerSurface& layer, int col, int x0, int x1) -> std::uint64_t {
            const std::uint8_t* px = layer.tilePixels(col, 0);
            if (!px) return 0;
            std::uint64_t sum = 0;
            for (int y = 100; y <= 156; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    sum += px[(y * kTileSize + x) * 4 + 3];
                }
            }
            return sum;
        };

        const std::uint64_t earlyNoDual = tileAlphaSum(noDualLayer, 0, 24, 180);
        const std::uint64_t earlyDual   = tileAlphaSum(dualLayer, 0, 24, 180);
        const std::uint64_t lateNoDual  = tileAlphaSum(noDualLayer, 1, 20, 210);
        const std::uint64_t lateDual    = tileAlphaSum(dualLayer, 1, 20, 210);

        // Tanto en el tramo inicial (tras cruzar de vuelta) como en la 2ª baldosa, el recorte dual debe ser real y consistente
        TEST_CHECK(earlyNoDual > 10000);
        TEST_CHECK(lateNoDual > 10000);
        TEST_CHECK(earlyDual > 0 && earlyDual < earlyNoDual * 92 / 100);
        TEST_CHECK(lateDual > 0 && lateDual < lateNoDual * 92 / 100);

        // 15b. Verificar que dualAngleJitter, dualBothAxes, dualRandomFlipX/Y funcionan sin NaN ni corrupción
        TiledLayerSurface dynLayer(1, 1);
        BrushPreset dp = baseP;
        dp.dualBrushEnabled = true;
        dp.dualScatterRatio = 0.75;
        dp.dualBothAxes = false;
        dp.dualAngleJitter = 0.85;
        dp.dualRandomFlipX = true;
        dp.dualRandomFlipY = true;
        dp.dualCount = 2;
        BrushEngine dynEng;
        dynEng.setPreset(dp);
        NormalizedInputSample d0{}; d0.docX = 30.0; d0.docY = 128.0; d0.pressure = 0.9; d0.timestampUs = 0;
        NormalizedInputSample d1{}; d1.docX = 220.0; d1.docY = 128.0; d1.pressure = 0.9; d1.timestampUs = 16000;
        dynEng.beginStroke(dynLayer, d0);
        dynEng.continueStroke(dynLayer, d1);
        dynEng.endStroke(dynLayer, 1);
        TEST_CHECK(tileAlphaSum(dynLayer, 0, 20, 230) > 1000);

        std::cout << "[OK] Fase B: mascara dual acumulada por baldosa, cruce multi-baldosa y dinamicas duales" << std::endl;
    }

    // 16. Pruebas Fase C y D: modos de textura, texturizado suave, mipmaps de puntas y grano Texturizado vs Rodante
    {
        // 16a. Modos de textura y texturizado suave con patrón de ajedrez real
        auto renderTex = [](TextureBlendMode mode, bool soft, double depth = 0.85, double minDepth = 0.0, bool pressDepth = false) -> std::uint64_t {
            TiledLayerSurface surf(1, 1);
            BrushEngine eng;
            BrushPreset p{};
            p.id = "tex_mode";
            p.name = "Tex Mode";
            p.baseSizePx = 64.0;
            p.hardness = 0.15;
            p.opacity = 1.0;
            p.flow = 0.90;
            p.tipKind = TipKind::ProceduralCircle;
            p.hasPaperGrain = true;
            p.canvasAbsorption = 0.0;
            p.tipGrainStrength = 0.90;
            p.tipGrainScale = 1.0;
            p.tipGrainContrast = 1.0;
            p.textureBlendMode = mode;
            p.softTexturing = soft;
            p.textureDepth = depth;
            p.textureMinDepth = minDepth;
            p.texturePressureDepth = pressDepth;
            p.customGrainWidth = 8;
            p.customGrainHeight = 8;
            p.customGrainAlpha.assign(64, 0.0f);
            for (int y = 0; y < 8; ++y) {
                for (int x = 0; x < 8; ++x) {
                    p.customGrainAlpha[static_cast<std::size_t>(y * 8 + x)] =
                        (((x / 2) + (y / 2)) % 2 == 0) ? 0.92f : 0.12f;
                }
            }
            p.color = ColorRGBA8{20, 20, 20, 255};
            eng.setPreset(p);
            NormalizedInputSample s{};
            s.docX = 128.0; s.docY = 128.0; s.pressure = 0.5;
            eng.beginStroke(surf, s);
            eng.endStroke(surf, 1);
            const std::uint8_t* px = surf.tilePixels(0, 0);
            std::uint64_t sum = 0;
            for (std::size_t i = 0; i < kTilePixelCount; ++i) sum += px[i * 4 + 3];
            return sum;
        };

        const std::uint64_t covMul   = renderTex(TextureBlendMode::Multiply, true);
        const std::uint64_t covSub   = renderTex(TextureBlendMode::Subtract, true);
        const std::uint64_t covLHSoft = renderTex(TextureBlendMode::LinearHeight, true);
        const std::uint64_t covLHHard = renderTex(TextureBlendMode::LinearHeight, false);
        TEST_CHECK(covMul > 1000 && covSub > 1000 && covLHSoft > 1000 && covLHHard > 1000);
        TEST_CHECK(covLHSoft != covLHHard);
        TEST_CHECK(covSub < covMul);

        // 16b. Mipmap de punta bitmap 128x128 con damero 1px escalada a 16px: produce promedio suave (no aliasing binario)
        TiledLayerSurface mipSurf(1, 1);
        BrushEngine mipEng;
        BrushPreset mp{};
        mp.id = "mip_tip";
        mp.name = "Mip Tip";
        mp.baseSizePx = 16.0;
        mp.opacity = 1.0;
        mp.flow = 1.0;
        mp.tipKind = TipKind::CustomBitmap;
        mp.customTipWidth = 128;
        mp.customTipHeight = 128;
        mp.customTipAlpha.assign(128 * 128, 0.0f);
        for (int y = 0; y < 128; ++y) {
            for (int x = 0; x < 128; ++x) {
                mp.customTipAlpha[static_cast<std::size_t>(y * 128 + x)] = ((x + y) % 2 == 0) ? 1.0f : 0.0f;
            }
        }
        mp.color = ColorRGBA8{20, 20, 20, 255};
        mipEng.setPreset(mp);
        NormalizedInputSample ms{};
        ms.docX = 128.0; ms.docY = 128.0; ms.pressure = 1.0;
        mipEng.beginStroke(mipSurf, ms);
        mipEng.endStroke(mipSurf, 1);
        const std::uint8_t* mpx = mipSurf.tilePixels(0, 0);
        const std::uint8_t centerA = mpx[(128 * kTileSize + 128) * 4 + 3];
        TEST_CHECK(centerA >= 90 && centerA <= 165); // Promedio suave ~128 en lugar de 0 o 255

        // 16c. Modo de grano Texturizado (anclado al lienzo) vs Rodante (se mueve con cada huella)
        auto compareDabs = [](GrainMode gm) -> std::uint64_t {
            TiledLayerSurface surf(1, 1);
            BrushEngine eng;
            BrushPreset p{};
            p.id = "grain_mode";
            p.name = "Grain Mode";
            p.baseSizePx = 40.0;
            p.spacingRatio = 0.25;
            p.opacity = 1.0;
            p.flow = 0.75;
            p.hardness = 0.85;
            p.tipKind = TipKind::ProceduralCircle;
            p.hasPaperGrain = true;
            p.canvasAbsorption = 0.0;
            p.tipGrainStrength = 0.90;
            p.tipGrainScale = 1.0;
            p.textureBlendMode = TextureBlendMode::Multiply;
            p.textureDepth = 1.0;
            p.grainMode = gm;
            p.customGrainWidth = 16;
            p.customGrainHeight = 16;
            p.customGrainAlpha.assign(256, 0.0f);
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 16; ++x) {
                    p.customGrainAlpha[static_cast<std::size_t>(y * 16 + x)] =
                        (((x / 4) + (y / 4)) % 2 == 0) ? 1.0f : 0.0f;
                }
            }
            p.color = ColorRGBA8{20, 20, 20, 255};
            eng.setPreset(p);
            NormalizedInputSample s0{}; s0.docX = 80.0; s0.docY = 128.0; s0.pressure = 1.0; s0.timestampUs = 0;
            NormalizedInputSample s1{}; s1.docX = 176.0; s1.docY = 128.0; s1.pressure = 1.0; s1.timestampUs = 16000;
            eng.beginStroke(surf, s0);
            eng.continueStroke(surf, s1);
            eng.endStroke(surf, 1);
            const std::uint8_t* px = surf.tilePixels(0, 0);
            std::uint64_t holes = 0;
            for (int y = 114; y <= 142; ++y) {
                for (int x = 84; x <= 172; ++x) {
                    if (px[(y * kTileSize + x) * 4 + 3] < 40) ++holes;
                }
            }
            return holes;
        };

        const std::uint64_t texturizedHoles = compareDabs(GrainMode::Texturized);
        const std::uint64_t rollingHoles = compareDabs(GrainMode::Rolling);
        // En Texturizado el patrón del lienzo deja huecos fijos; en Rodante los sellos rellenan esos huecos
        TEST_CHECK(texturizedHoles > rollingHoles);

        std::cout << "[OK] Fases C y D: modos de textura, texturizado suave, mipmaps de puntas y grano Texturizado vs Rodante" << std::endl;
    }

    // 17. Pruebas Fase E: poros blancos vivos bajo trazos densos, cierre dual al final del trazo
    //     y opacidad retroactiva por píxel en Pincel Dual
    {
        // 17a. Poros blancos (0.0f) sobreviven a decenas de huellas superpuestas sin suelo artificial
        auto minValleyAlpha = [](TextureBlendMode mode) -> int {
            TiledLayerSurface surf(1, 1);
            BrushEngine eng;
            BrushPreset p{};
            p.id = "pore_test";
            p.name = "Pore Test";
            p.baseSizePx = 44.0;
            p.spacingRatio = 0.04;
            p.hardness = 1.0;
            p.opacity = 1.0;
            p.flow = 0.90;
            p.tipKind = TipKind::ProceduralCircle;
            p.hasPaperGrain = true;
            p.canvasAbsorption = 0.0;
            p.tipGrainStrength = 1.0;
            p.tipGrainScale = 1.0;
            p.tipGrainContrast = 1.0;
            p.textureBlendMode = mode;
            p.softTexturing = false;
            p.textureDepth = 1.0;
            p.textureMinDepth = 0.0;
            p.customGrainWidth = 16;
            p.customGrainHeight = 16;
            p.customGrainAlpha.assign(256, 0.0f);
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 16; ++x) {
                    p.customGrainAlpha[static_cast<std::size_t>(y * 16 + x)] =
                        (((x / 8) + (y / 8)) % 2 == 0) ? 1.0f : 0.0f;
                }
            }
            p.color = ColorRGBA8{20, 20, 20, 255};
            eng.setPreset(p);
            NormalizedInputSample s0{}; s0.docX = 80.0; s0.docY = 128.0; s0.pressure = 1.0; s0.timestampUs = 0;
            NormalizedInputSample s1{}; s1.docX = 160.0; s1.docY = 128.0; s1.pressure = 1.0; s1.timestampUs = 16000;
            eng.beginStroke(surf, s0);
            eng.continueStroke(surf, s1);
            eng.endStroke(surf, 1);
            const std::uint8_t* px = surf.tilePixels(0, 0);
            int minA = 255;
            for (int y = 116; y <= 140; ++y) {
                for (int x = 92; x <= 148; ++x) {
                    minA = std::min<int>(minA, px[(y * kTileSize + x) * 4 + 3]);
                }
            }
            return minA;
        };

        TEST_CHECK(minValleyAlpha(TextureBlendMode::Subtract) < 20);
        TEST_CHECK(minValleyAlpha(TextureBlendMode::LinearHeight) < 20);

        // 17b. Cierre dual al final del trazo: un trazo de longitud 1.4x dualDiam cubre el extremo final
        {
            TiledLayerSurface endSurf(1, 1);
            BrushEngine eng;
            BrushPreset p{};
            p.id = "dual_end";
            p.name = "Dual End";
            p.baseSizePx = 40.0;
            p.spacingRatio = 0.15;
            p.hardness = 1.0;
            p.opacity = 1.0;
            p.flow = 1.0;
            p.tipKind = TipKind::ProceduralCircle;
            p.dualBrushEnabled = true;
            p.dualBrushMode = DualBrushMode::Multiply;
            p.dualSizeRatio = 1.0;
            p.dualSpacingRatio = 1.0;
            p.dualTipKind = TipKind::ProceduralCircle;
            p.color = ColorRGBA8{20, 20, 20, 255};
            eng.setPreset(p);

            const double endX = 60.0 + 40.0 * 1.4; // 116.0 (termina entre el sello 1.0 y el 2.0)
            NormalizedInputSample s0{}; s0.docX = 60.0; s0.docY = 128.0; s0.pressure = 1.0; s0.timestampUs = 0;
            NormalizedInputSample s1{}; s1.docX = endX; s1.docY = 128.0; s1.pressure = 1.0; s1.timestampUs = 16000;
            eng.beginStroke(endSurf, s0);
            eng.continueStroke(endSurf, s1);
            eng.endStroke(endSurf, 1);
            const std::uint8_t* px = endSurf.tilePixels(0, 0);
            TEST_CHECK(px != nullptr);
            const int endA = px[(128 * kTileSize + static_cast<int>(endX)) * 4 + 3];
            TEST_CHECK(endA > 180);
        }

        // 17c. Opacidad retroactiva por píxel: la zona inicial con presión baja no salta a opacity=1.0
        {
            TiledLayerSurface opSurf(1, 1);
            BrushEngine eng;
            BrushPreset p{};
            p.id = "dual_op";
            p.name = "Dual Op";
            p.baseSizePx = 36.0;
            p.spacingRatio = 0.12;
            p.hardness = 1.0;
            p.opacity = 1.0;
            p.flow = 1.0;
            p.tipKind = TipKind::ProceduralCircle;
            p.pressureToSize.enabled = false;
            p.pressureToOpacity = {true, 0.0, 1.0, 1.0, 0.20, 1.0, false};
            p.dualBrushEnabled = true;
            p.dualBrushMode = DualBrushMode::Multiply;
            p.dualSizeRatio = 1.6;
            p.dualSpacingRatio = 0.55;
            p.dualTipKind = TipKind::ProceduralCircle;
            p.color = ColorRGBA8{20, 20, 20, 255};
            eng.setPreset(p);

            NormalizedInputSample s0{}; s0.docX = 80.0; s0.docY = 128.0; s0.pressure = 0.35; s0.timestampUs = 0;
            NormalizedInputSample s1{}; s1.docX = 110.0; s1.docY = 128.0; s1.pressure = 1.0; s1.timestampUs = 16000;
            eng.beginStroke(opSurf, s0);
            eng.continueStroke(opSurf, s1);
            eng.endStroke(opSurf, 1);
            const std::uint8_t* px = opSurf.tilePixels(0, 0);
            TEST_CHECK(px != nullptr);
            // Pixel x=72: sólo tocado por el inicio ligero (pressure=0.35 -> opacidad ~0.48),
            // pero cubierto retroactivamente por el sello dual posterior
            const int startLeftA = px[(128 * kTileSize + 72) * 4 + 3];
            TEST_CHECK(startLeftA > 20 && startLeftA < 180);
        }

        std::cout << "[OK] Fase E: poros blancos vivos, cierre dual final y opacidad retroactiva por pixel" << std::endl;
    }

    // 18. Pruebas Plan A: sensores/bindings precompilados operativos, política de superficie,
    //     reporte honesto de 5 estados y preservación de procedencia/recursos en .tpl
    {
        // 18a. Capacidades declaradas vs ejecución real
        const BackendCapabilities bc = BrushEngine::nativeRasterCapabilities();
        TEST_CHECK(bc.supportsSensor(DynamicSensor::DistanceTraveled));
        TEST_CHECK(bc.supportsSensor(DynamicSensor::ElapsedTime));
        TEST_CHECK(bc.supportsSensor(DynamicSensor::Fade));
        TEST_CHECK(bc.supportsSensor(DynamicSensor::PenRotation));
        TEST_CHECK(bc.supportsTarget(DynamicTarget::Size));
        TEST_CHECK(bc.supportsTarget(DynamicTarget::Spacing));
        TEST_CHECK(bc.supportsTarget(DynamicTarget::TextureDepth));
        TEST_CHECK(!bc.supportsTarget(DynamicTarget::Color));
        TEST_CHECK(!bc.supportsTarget(DynamicTarget::Mix));
        TEST_CHECK(!bc.supportsRgbaTips);

        // 18b. DistanceTraveled -> Size (el final del trazo es más ancho que el inicio)
        {
            TiledLayerSurface surf(1, 1);
            BrushEngine eng;
            BrushPreset p{};
            p.id = "plan_a_dist";
            p.name = "Plan A Distance";
            p.baseSizePx = 12.0;
            p.spacingRatio = 0.08;
            p.hardness = 1.0;
            p.opacity = 1.0;
            p.flow = 1.0;
            p.pressureToSize.enabled = false;
            p.tipKind = TipKind::ProceduralCircle;
            p.color = ColorRGBA8{20, 20, 20, 255};
            DynamicBinding db{};
            db.sensor = DynamicSensor::DistanceTraveled;
            db.target = DynamicTarget::Size;
            db.combine = DynamicCombineOp::Multiply;
            db.curve.minIn = 0.0;
            db.curve.maxIn = 120.0;
            db.curve.minOut = 0.5;
            db.curve.maxOut = 3.0;
            p.dynamicBindings.push_back(db);
            eng.setPreset(p);

            NormalizedInputSample s0{}; s0.docX = 40.0; s0.docY = 128.0; s0.pressure = 1.0; s0.timestampUs = 0;
            NormalizedInputSample s1{}; s1.docX = 160.0; s1.docY = 128.0; s1.pressure = 1.0; s1.timestampUs = 50000;
            eng.beginStroke(surf, s0);
            eng.continueStroke(surf, s1);
            eng.endStroke(surf, 1);
            const std::uint8_t* px = surf.tilePixels(0, 0);
            auto colHeight = [&](int x) -> int {
                int h = 0;
                for (int y = 0; y < kTileSize; ++y) {
                    if (px[(y * kTileSize + x) * 4 + 3] > 20) ++h;
                }
                return h;
            };
            TEST_CHECK(colHeight(155) > colHeight(45) + 12);
        }

        // 18c. Fade -> Opacity (los últimos dabs se desvanecen)
        {
            TiledLayerSurface surf(1, 1);
            BrushEngine eng;
            BrushPreset p{};
            p.id = "plan_a_fade";
            p.name = "Plan A Fade";
            p.baseSizePx = 14.0;
            p.spacingRatio = 1.2;
            p.hardness = 1.0;
            p.opacity = 1.0;
            p.flow = 1.0;
            p.pressureToSize.enabled = false;
            p.tipKind = TipKind::ProceduralCircle;
            p.color = ColorRGBA8{20, 20, 20, 255};
            DynamicBinding db{};
            db.sensor = DynamicSensor::Fade;
            db.target = DynamicTarget::Opacity;
            db.combine = DynamicCombineOp::Multiply;
            db.curve.minIn = 0.0;
            db.curve.maxIn = 5.0;
            db.curve.minOut = 1.0;
            db.curve.maxOut = 0.1;
            p.dynamicBindings.push_back(db);
            eng.setPreset(p);

            NormalizedInputSample s0{}; s0.docX = 30.0; s0.docY = 128.0; s0.pressure = 1.0; s0.timestampUs = 0;
            NormalizedInputSample s1{}; s1.docX = 160.0; s1.docY = 128.0; s1.pressure = 1.0; s1.timestampUs = 50000;
            eng.beginStroke(surf, s0);
            eng.continueStroke(surf, s1);
            eng.endStroke(surf, 1);
            const std::uint8_t* px = surf.tilePixels(0, 0);
            const int startA = px[(128 * kTileSize + 30) * 4 + 3];
            int endA = 0;
            for (int x = 120; x <= 160; ++x) {
                endA = std::max<int>(endA, px[(128 * kTileSize + x) * 4 + 3]);
            }
            TEST_CHECK(startA > 200);
            TEST_CHECK(endA > 5 && endA < 100);
        }

        // 18d. DocumentSupportMode::IgnoreDocument evita que el papel del lienzo module el pincel
        {
            SurfaceSystem surfSys;
            auto drawWithPolicy = [&](DocumentSupportMode mode) -> std::uint64_t {
                TiledLayerSurface surf(1, 1);
                BrushEngine eng;
                BrushPreset p{};
                p.id = "plan_a_surf";
                p.name = "Plan A Surface";
                p.baseSizePx = 36.0;
                p.spacingRatio = 0.08;
                p.hardness = 1.0;
                p.opacity = 1.0;
                p.flow = 0.90;
                p.hasPaperGrain = true;
                p.canvasAbsorption = 1.0;
                p.grainStrength = 1.0;
                p.surfaceConfig.documentSupport = mode;
                p.color = ColorRGBA8{20, 20, 20, 255};
                eng.setPreset(p);
                eng.setPaperSurface(&surfSys, PaperSurfaceType::ColdPressWatercolor, 1.0, 1.0, 1.5, 0.0);
                NormalizedInputSample s0{}; s0.docX = 60.0; s0.docY = 128.0; s0.pressure = 1.0; s0.timestampUs = 0;
                NormalizedInputSample s1{}; s1.docX = 160.0; s1.docY = 128.0; s1.pressure = 1.0; s1.timestampUs = 20000;
                eng.beginStroke(surf, s0);
                eng.continueStroke(surf, s1);
                eng.endStroke(surf, 1);
                const std::uint8_t* px = surf.tilePixels(0, 0);
                std::uint64_t sum = 0;
                for (int y = 118; y <= 138; ++y) {
                    for (int x = 70; x <= 150; ++x) {
                        sum += px[(y * kTileSize + x) * 4 + 3];
                    }
                }
                return sum;
            };
            const std::uint64_t ignoreSum = drawWithPolicy(DocumentSupportMode::IgnoreDocument);
            const std::uint64_t followSum = drawWithPolicy(DocumentSupportMode::FollowDocument);
            TEST_CHECK(ignoreSum > followSum);
        }

        // 18e. Auditoría honesta: targets Color/Mix y puntas RGBA se marcan Unsupported
        {
            BrushPreset p{};
            p.id = "plan_a_audit";
            p.name = "Audit";
            DynamicBinding cb{};
            cb.sensor = DynamicSensor::Pressure;
            cb.target = DynamicTarget::Color;
            p.dynamicBindings.push_back(cb);
            DynamicBinding mb{};
            mb.sensor = DynamicSensor::Velocity;
            mb.target = DynamicTarget::Mix;
            p.dynamicBindings.push_back(mb);
            auto rblob = std::make_shared<BrushResourceBlob>();
            rblob->format = ResourceFormat::Rgba8;
            rblob->width = 64;
            rblob->height = 64;
            p.originalPrimaryTipResource = rblob;

            InputCapabilities ic{};
            ic.hasPressure = true;
            const PresetCompatibilityReport rep = BrushEngine::buildCompatibilityReport(p, ic);
            int unsupportedCount = 0;
            bool sawColor = false, sawMix = false, sawRgba = false;
            for (const auto& e : rep.entries) {
                if (e.status == ParamStatus::Unsupported) ++unsupportedCount;
                if (e.key == "Pressure->Color" && e.status == ParamStatus::Unsupported) sawColor = true;
                if (e.key == "Velocity->Mix" && e.status == ParamStatus::Unsupported) sawMix = true;
                if (e.key == "primaryTipColorChannels" && e.status == ParamStatus::Unsupported) sawRgba = true;
            }
            TEST_CHECK(unsupportedCount >= 3 && sawColor && sawMix && sawRgba);
        }

        std::cout << "[OK] Plan A: bindings precompilados operativos, politica de superficie y reporte honesto de 5 estados" << std::endl;
    }

    // 19. Pruebas Fase 1 + Plan B: invariancia de muestreo, fórmulas exactas, sin truncamiento >512 dabs,
    //     acumulación de opacidad/flujo, azar determinista, azimuth unificado y smudge rotado
    {
        // 19a. Azimuth unificado con atan2(tiltY, tiltX)
        {
            InputNormalizer norm;
            RawInputSample raw{};
            raw.source = InputSource::Synthetic_Bench;
            raw.phase = InputPhase::Down;
            raw.pressure = 0.8;
            raw.tiltXDeg = 30.0;
            raw.tiltYDeg = 0.0;
            const auto outX = norm.normalize(raw, 10.0, 10.0);
            TEST_CHECK(outX.azimuthDeg.has_value() && std::abs(*outX.azimuthDeg - 0.0) < 0.01);
            raw.tiltXDeg = 0.0;
            raw.tiltYDeg = 30.0;
            const auto outY = norm.normalize(raw, 10.0, 10.0);
            TEST_CHECK(outY.azimuthDeg.has_value() && std::abs(*outY.azimuthDeg - 90.0) < 0.01);
        }

        // 19b. Invariancia de frecuencia en línea recta (1 segmento vs 50 segmentos) y cero dabs perdidos (>600)
        {
            auto runLine = [](int segs, double baseSize, double spacing, int& outDabs) -> std::uint64_t {
                const int tilesX = 4;
                TiledLayerSurface surf(tilesX, 1);
                BrushEngine eng;
                BrushPreset p{};
                p.id = "pb_freq";
                p.name = "Freq";
                p.baseSizePx = baseSize;
                p.spacingRatio = spacing;
                p.hardness = 1.0;
                p.opacity = 1.0;
                p.flow = 1.0;
                p.pressureToSize.enabled = false;
                p.tipKind = TipKind::ProceduralCircle;
                p.color = ColorRGBA8{20, 20, 20, 255};
                eng.setPreset(p);

                const double xStart = 20.0;
                const double xEnd = 900.0;
                NormalizedInputSample s0{}; s0.docX = xStart; s0.docY = 128.0; s0.pressure = 1.0; s0.timestampUs = 0;
                eng.beginStroke(surf, s0);
                for (int i = 1; i <= segs; ++i) {
                    const double t = static_cast<double>(i) / static_cast<double>(segs);
                    NormalizedInputSample si{};
                    si.docX = xStart + (xEnd - xStart) * t;
                    si.docY = 128.0;
                    si.pressure = 1.0;
                    si.timestampUs = static_cast<std::int64_t>(t * 100000.0);
                    eng.continueStroke(surf, si);
                }
                const auto tel = eng.endStroke(surf, 1);
                outDabs = tel.dabsEmitted;
                return surf.computeContentHash();
            };

            int dabs1 = 0, dabs50 = 0;
            const auto h1 = runLine(1, 20.0, 0.25, dabs1);
            const auto h50 = runLine(50, 20.0, 0.25, dabs50);
            TEST_CHECK(dabs1 == dabs50);
            TEST_CHECK(h1 == h50);

            int dabsLong = 0;
            (void)runLine(1, 4.0, 0.125, dabsLong); // step = 0.5 -> ~1761 dabs en un solo segmento
            TEST_CHECK(dabsLong > 1500);
        }

        // 19c. Sin suelo 0.45 en tipGrainStrength==0 y sin fallback FineBristol cuando PaperSurfaceType::None
        {
            SurfaceSystem surfSys;
            auto alphaSumWithGrain = [&](double ownStr, PaperSurfaceType pt) -> std::uint64_t {
                TiledLayerSurface surf(1, 1);
                BrushEngine eng;
                BrushPreset p{};
                p.id = "pb_grain";
                p.name = "Grain";
                p.baseSizePx = 32.0;
                p.spacingRatio = 0.15;
                p.hardness = 1.0;
                p.opacity = 1.0;
                p.flow = 1.0;
                p.hasPaperGrain = true;
                p.canvasAbsorption = 1.0;
                p.grainStrength = 1.0;
                p.tipGrainStrength = ownStr;
                p.customGrainWidth = 4;
                p.customGrainHeight = 4;
                p.customGrainAlpha.assign(16, 0.0f); // textura completamente negra (0)
                p.textureBlendMode = TextureBlendMode::Multiply;
                p.textureDepth = 1.0;
                p.color = ColorRGBA8{20, 20, 20, 255};
                eng.setPreset(p);
                eng.setPaperSurface(&surfSys, pt, 1.0, 1.0, 1.0, 0.0);

                NormalizedInputSample s0{}; s0.docX = 128.0; s0.docY = 128.0; s0.pressure = 1.0;
                eng.beginStroke(surf, s0);
                eng.endStroke(surf, 1);
                const std::uint8_t* px = surf.tilePixels(0, 0);
                std::uint64_t sum = 0;
                for (std::size_t i = 0; i < kTilePixelCount; ++i) sum += px[i * 4 + 3];
                return sum;
            };
            const std::uint64_t cleanSum = alphaSumWithGrain(0.0, PaperSurfaceType::None);
            const std::uint64_t zeroTexSum = alphaSumWithGrain(1.0, PaperSurfaceType::None);
            const std::uint64_t bristolSum = alphaSumWithGrain(0.0, PaperSurfaceType::FineBristol);
            TEST_CHECK(cleanSum > 100000);
            TEST_CHECK(zeroTexSum == 0);
            TEST_CHECK(cleanSum > bristolSum);
        }

        // 19d. Acumulación de opacidad (un trazo respeta techo) vs flujo (múltiples dabs acumulan)
        {
            TiledLayerSurface surfOp(1, 1);
            BrushEngine eng;
            BrushPreset p{};
            p.id = "pb_op";
            p.name = "Op";
            p.baseSizePx = 30.0;
            p.spacingRatio = 0.08;
            p.hardness = 1.0;
            p.opacity = 0.5;
            p.flow = 1.0;
            p.pressureToSize.enabled = false;
            p.color = ColorRGBA8{10, 10, 10, 255};
            eng.setPreset(p);
            NormalizedInputSample s0{}; s0.docX = 80.0; s0.docY = 128.0; s0.pressure = 1.0;
            NormalizedInputSample s1{}; s1.docX = 140.0; s1.docY = 128.0; s1.pressure = 1.0;
            eng.beginStroke(surfOp, s0);
            eng.continueStroke(surfOp, s1);
            eng.endStroke(surfOp, 1);
            const int singleA = surfOp.tilePixels(0, 0)[(128 * kTileSize + 110) * 4 + 3];
            TEST_CHECK(singleA >= 126 && singleA <= 130);

            // Segundo trazo sobre el mismo píxel debe superar el techo del primero (~191)
            eng.beginStroke(surfOp, s0);
            eng.continueStroke(surfOp, s1);
            eng.endStroke(surfOp, 1);
            const int doubleA = surfOp.tilePixels(0, 0)[(128 * kTileSize + 110) * 4 + 3];
            TEST_CHECK(doubleA > 180 && doubleA < 205);

            // Flujo bajo con solape acumula dentro de un único trazo
            TiledLayerSurface surfFl1(1, 1), surfFl2(1, 1);
            p.opacity = 1.0;
            p.flow = 0.2;
            p.spacingRatio = 1.5;
            eng.setPreset(p);
            eng.beginStroke(surfFl1, s0);
            eng.endStroke(surfFl1, 1);
            p.spacingRatio = 0.05;
            eng.setPreset(p);
            eng.beginStroke(surfFl2, s0);
            eng.continueStroke(surfFl2, s1);
            eng.endStroke(surfFl2, 1);
            const int a1 = surfFl1.tilePixels(0, 0)[(128 * kTileSize + 80) * 4 + 3];
            const int a2 = surfFl2.tilePixels(0, 0)[(128 * kTileSize + 95) * 4 + 3];
            TEST_CHECK(a1 >= 49 && a1 <= 53);
            TEST_CHECK(a2 > 180);
        }

        // 19e. SmudgeMix con punta CustomBitmap rectangular rotada preserva esquinas
        {
            TiledLayerSurface surf(1, 1);
            BrushEngine eng;
            BrushPreset p{};
            p.id = "pb_smudge_rot";
            p.name = "SmudgeRot";
            p.family = BrushFamily::SmudgeMix;
            p.tipKind = TipKind::CustomBitmap;
            p.customTipWidth = 32;
            p.customTipHeight = 32;
            p.customTipAlpha.assign(32 * 32, 1.0f);
            p.baseSizePx = 60.0;
            p.aspectRatio = 1.0;
            p.angleDeg = 45.0;
            p.opacity = 1.0;
            p.flow = 1.0;
            p.colorRate = 1.0;
            p.smudgeLength = 0.0;
            p.color = ColorRGBA8{200, 40, 40, 255};
            eng.setPreset(p);
            NormalizedInputSample s0{}; s0.docX = 128.0; s0.docY = 128.0; s0.pressure = 1.0;
            eng.beginStroke(surf, s0);
            eng.endStroke(surf, 1);
            // A 45°, el vértice superior está en (128, 128 - 30*sqrt(2)) ≈ (128, 86), fuera del círculo de radio 30 (98)
            const int cornerA = surf.tilePixels(0, 0)[(90 * kTileSize + 128) * 4 + 3];
            TEST_CHECK(cornerA > 200);
        }

        // 19f. Reproducibilidad estricta con semilla fija y dispersión
        {
            auto runSeeded = [](std::uint64_t seed) -> std::uint64_t {
                TiledLayerSurface surf(1, 1);
                BrushEngine eng;
                BrushPreset p{};
                p.id = "pb_seed";
                p.name = "Seed";
                p.seed = seed;
                p.baseSizePx = 22.0;
                p.spacingRatio = 0.22;
                p.scatterRatio = 0.85;
                p.scatterBothAxes = true;
                p.rotationJitter = 0.7;
                p.sizeJitter = 0.4;
                p.opacityJitter = 0.35;
                p.tipKind = TipKind::BitmapChalk;
                p.color = ColorRGBA8{30, 50, 90, 255};
                eng.setPreset(p);
                NormalizedInputSample s0{}; s0.docX = 60.0; s0.docY = 128.0; s0.pressure = 0.8;
                NormalizedInputSample s1{}; s1.docX = 190.0; s1.docY = 128.0; s1.pressure = 0.8;
                eng.beginStroke(surf, s0);
                eng.continueStroke(surf, s1);
                eng.endStroke(surf, 1);
                return surf.computeContentHash();
            };
            TEST_CHECK(runSeeded(123456789ULL) == runSeeded(123456789ULL));
            TEST_CHECK(runSeeded(123456789ULL) != runSeeded(987654321ULL));
        }

        std::cout << "[OK] Fase 1 + Plan B: azimuth, espaciado invariante, >1500 dabs sin recorte, grano, opacidad/flujo, smudge rotado y RNG determinista" << std::endl;
    }

    // 20. Pruebas Plan C: precisión color/RGBA16F, 10 modos de capa, superficies avanzadas, costuras y materiales
    {
        // 20a. Round-trip sRGB <-> Linear <-> RGBA16F y los 10 modos de mezcla W3C/PS
        {
            for (int v = 0; v <= 255; v += 15) {
                const auto u = static_cast<std::uint8_t>(v);
                const auto h = color::ColorRGBA16F::fromSrgb8(ColorRGBA8{u, u, u, 255});
                const auto out = h.toSrgb8();
                TEST_CHECK(std::abs(static_cast<int>(out.r) - v) <= 1);
            }
            // Validar fórmulas clave de blendChannel
            TEST_CHECK(std::abs(color::blendChannel(BlendMode::Multiply, 0.5f, 0.5f) - 0.25f) < 1e-4f);
            TEST_CHECK(std::abs(color::blendChannel(BlendMode::Screen, 0.5f, 0.5f) - 0.75f) < 1e-4f);
            TEST_CHECK(std::abs(color::blendChannel(BlendMode::Overlay, 0.25f, 0.5f) - 0.25f) < 1e-4f);
            TEST_CHECK(std::abs(color::blendChannel(BlendMode::Overlay, 0.75f, 0.5f) - 0.75f) < 1e-4f);
            TEST_CHECK(std::abs(color::blendChannel(BlendMode::Darken, 0.3f, 0.7f) - 0.3f) < 1e-4f);
            TEST_CHECK(std::abs(color::blendChannel(BlendMode::Lighten, 0.3f, 0.7f) - 0.7f) < 1e-4f);
            TEST_CHECK(std::abs(color::blendChannel(BlendMode::ColorDodge, 0.0f, 1.0f) - 0.0f) < 1e-4f);
            TEST_CHECK(std::abs(color::blendChannel(BlendMode::ColorBurn, 1.0f, 0.0f) - 1.0f) < 1e-4f);
            TEST_CHECK(std::abs(color::blendChannel(BlendMode::LinearBurn, 0.3f, 0.5f) - 0.0f) < 1e-4f);
            TEST_CHECK(std::abs(color::blendChannel(BlendMode::LinearBurn, 0.8f, 0.7f) - 0.5f) < 1e-4f);

            // sRGB vs Linear difieren en tonos medios al mezclar 50% rojo + verde
            std::uint8_t pxSrgb[4] = {255, 0, 0, 255};
            std::uint8_t pxLin[4] = {255, 0, 0, 255};
            color::compositeLayerRgba8(BlendMode::Normal, pxSrgb, 0.0f, 255.0f, 0.0f, 0.5f, false);
            color::compositeLayerRgba8(BlendMode::Normal, pxLin, 0.0f, 255.0f, 0.0f, 0.5f, true);
            TEST_CHECK(pxLin[0] > pxSrgb[0] + 40);
            TEST_CHECK(pxLin[1] > pxSrgb[1] + 40);

            // Transparencia Porter-Duff correcta (no fuerza alfa 255 sobre destino transparente)
            std::uint8_t pxTrans[4] = {0, 0, 0, 0};
            color::compositeLayerRgba8(BlendMode::Normal, pxTrans, 100.0f, 150.0f, 200.0f, 0.5f, false);
            TEST_CHECK(pxTrans[3] >= 126 && pxTrans[3] <= 129);
        }

        // 20b. SurfaceSystem: RoughPaper, rotación, offset, inversión, textura personalizada y mipmaps
        {
            SurfaceSystem ss;
            SurfaceParams p{};
            p.type = PaperSurfaceType::RoughPaper;
            p.scale = 1.0;
            p.strength = 0.85;
            const float h0 = ss.sampleCalibratedHeight(p, 40.0, 50.0);
            p.invert = true;
            const float hInv = ss.sampleCalibratedHeight(p, 40.0, 50.0);
            TEST_CHECK(std::abs((h0 + hInv) - 1.0f) < 0.01f);

            p.invert = false;
            p.offsetX = 17.5;
            const float hOff = ss.sampleCalibratedHeight(p, 57.5, 50.0);
            TEST_CHECK(std::abs(h0 - hOff) < 0.01f);

            // Custom seamless texture + mip pyramid
            std::vector<float> custom(32 * 32, 0.0f);
            for (int y = 0; y < 32; ++y) {
                for (int x = 0; x < 32; ++x) {
                    custom[static_cast<std::size_t>(y * 32 + x)] = ((x + y) % 2 == 0) ? 1.0f : 0.0f;
                }
            }
            TEST_CHECK(ss.setCustomTexture(32, 32, custom, "Checker32", true));
            TEST_CHECK(ss.hasCustomTexture());
            SurfaceParams cp{};
            cp.type = PaperSurfaceType::CustomTexture;
            cp.scale = 0.25; // comprime -> usa nivel mip (reduce aliasing)
            const float hLow = ss.sampleHeight(cp, 10.0, 10.0, 1.0, 1.0);
            TEST_CHECK(hLow >= 0.0f && hLow <= 1.0f);
        }

        // 20c. Interacción material-soporte: Grafito, Tiza, Tinta vs absorción y costura entre tiles
        {
            SurfaceSystem ss;
            auto makePreset = [](const char* id, BrushFamily fam, TipKind tip, const char* matId, DocumentSupportMode mode) {
                BrushPreset p{};
                p.id = id;
                p.name = id;
                p.family = fam;
                p.tipKind = tip;
                p.baseSizePx = 28.0;
                p.spacingRatio = 0.14;
                p.opacity = 0.90;
                p.flow = 0.45;
                p.hardness = 0.85;
                p.hasPaperGrain = true;
                p.canvasAbsorption = 1.0;
                p.grainStrength = 0.85;
                p.pressureToSize.enabled = false;
                p.pressureToFlow.enabled = false;
                p.surfaceConfig.materialId = matId;
                p.surfaceConfig.documentSupport = mode;
                p.color = ColorRGBA8{25, 25, 25, 255};
                return p;
            };

            auto strokeStats = [&](BrushPreset p, const SurfaceParams& sp, int passes, double y = 128.0) -> double {
                TiledLayerSurface surf(2, 1);
                BrushEngine eng;
                eng.setPreset(p);
                eng.setPaperSurfaceParams(&ss, sp);
                for (int pass = 0; pass < passes; ++pass) {
                    NormalizedInputSample s0{}; s0.docX = 180.0; s0.docY = y; s0.pressure = 0.55;
                    NormalizedInputSample s1{}; s1.docX = 330.0; s1.docY = y; s1.pressure = 0.55;
                    eng.beginStroke(surf, s0);
                    eng.continueStroke(surf, s1);
                    eng.endStroke(surf, 1);
                }
                double sumA = 0.0;
                int count = 0;
                for (int x = 190; x <= 320; ++x) {
                    const int tc = x / kTileSize;
                    const int lx = x % kTileSize;
                    const std::uint8_t* t = surf.tilePixels(tc, 0);
                    if (!t) continue;
                    sumA += t[(static_cast<std::size_t>(y) * kTileSize + lx) * 4 + 3];
                    ++count;
                }
                return count > 0 ? (sumA / count) : 0.0;
            };

            SurfaceParams smoothP{};
            smoothP.type = PaperSurfaceType::None;
            SurfaceParams roughP{};
            roughP.type = PaperSurfaceType::RoughPaper;
            roughP.strength = 0.90;
            roughP.roughness = 0.95;
            roughP.porosity = 0.85;
            roughP.absorption = 0.85;

            const auto gPreset = makePreset("g", BrushFamily::TexturedPencil, TipKind::BitmapGraphite, "graphite", DocumentSupportMode::ModulateByDocument);
            const double gSmooth = strokeStats(gPreset, smoothP, 1);
            const double gRough1 = strokeStats(gPreset, roughP, 1);
            const double gRough3 = strokeStats(gPreset, roughP, 3);
            TEST_CHECK(gRough1 < gSmooth);
            TEST_CHECK(gRough3 > gRough1);

            const auto igPreset = makePreset("ig", BrushFamily::TexturedPencil, TipKind::BitmapGraphite, "graphite", DocumentSupportMode::IgnoreDocument);
            TEST_CHECK(std::abs(strokeStats(igPreset, smoothP, 1) - strokeStats(igPreset, roughP, 1)) < 0.01);

            // Rolling grain determinista
            auto rollHash = [&]() -> std::uint64_t {
                TiledLayerSurface surf(1, 1);
                BrushEngine eng;
                auto rp = makePreset("roll", BrushFamily::TexturedPencil, TipKind::ProceduralCircle, "default", DocumentSupportMode::IgnoreDocument);
                rp.grainMode = GrainMode::Rolling;
                rp.surfaceConfig.materialAnchor = SurfaceAnchorMode::Rolling;
                rp.tipGrainStrength = 0.85;
                rp.seed = 42;
                eng.setPreset(rp);
                NormalizedInputSample s0{}; s0.docX = 40.0; s0.docY = 128.0; s0.pressure = 0.8;
                NormalizedInputSample s1{}; s1.docX = 210.0; s1.docY = 128.0; s1.pressure = 0.8;
                eng.beginStroke(surf, s0);
                eng.continueStroke(surf, s1);
                eng.endStroke(surf, 1);
                return surf.computeContentHash();
            };
            TEST_CHECK(rollHash() == rollHash());
        }

        std::cout << "[OK] Plan C: color/RGBA16F, 10 modos de capa, superficies avanzadas, perfiles de material y Rolling continuo" << std::endl;
    }

    // 21. Complemento Plan C: soporte global, bloqueo tras trazo, separacion visual/fisica,
    //     4 modos de interaccion, importacion RGB + RAM compartida, grandes coordenadas y benchmark
    {
        // 21a. Configuracion al crear, editable vacio, bloqueo tras trazo, capas no desbloquean y persistencia .canvas
        const std::string compCanvas = (std::filesystem::temp_directory_path() / "plan_c_complement_lock.canvas").string();
        std::filesystem::remove(compCanvas);
        std::filesystem::remove(compCanvas + "-wal");
        std::filesystem::remove(compCanvas + "-shm");

        {
            CanvasDocument doc;
            doc.newDocument(512, 512, "Soporte Global Test", ColorRGBA8{248, 245, 238, 255}, PaperSurfaceType::ColdPressWatercolor, 1.15, 0.72);
            TEST_CHECK(!doc.isPhysicalSupportLocked());
            TEST_CHECK(doc.paperSurfaceType() == PaperSurfaceType::ColdPressWatercolor);
            TEST_CHECK(doc.setPaperSurface(PaperSurfaceType::RoughPaper, 1.0, 0.85));
            TEST_CHECK(doc.paperSurfaceType() == PaperSurfaceType::RoughPaper);

            // Pintar un trazo bloquea el soporte fisico
            BrushEngine eng;
            auto presets = BrushEngine::defaultPresets();
            auto pencil = findPresetById(presets, "pencil_2b");
            eng.setPreset(pencil);
            const auto stroke = buildSyntheticStroke(60.0, 128.0, 440.0, 128.0, 40);
            TEST_CHECK(doc.beginStroke(eng, stroke.front()));
            for (std::size_t i = 1; i < stroke.size(); ++i) {
                TEST_CHECK(doc.continueStroke(eng, stroke[i]));
            }
            const auto tel = doc.endStroke(eng);
            TEST_CHECK(tel.dabsEmitted > 0);
            TEST_CHECK(doc.isPhysicalSupportLocked());

            // Cambios fisicos deben quedar rechazados
            TEST_CHECK(!doc.setPaperSurface(PaperSurfaceType::FineBristol, 1.0, 0.5));
            TEST_CHECK(!doc.setPaperCalibration(1.5, 0.4, 1.2, 0.1));
            TEST_CHECK(doc.paperSurfaceType() == PaperSurfaceType::RoughPaper);

            // Crear o duplicar capas NO desbloquea el soporte
            const auto extraId = doc.addLayer("Capa Extra");
            TEST_CHECK(extraId != 0);
            TEST_CHECK(doc.isPhysicalSupportLocked());
            TEST_CHECK(doc.duplicateActiveLayer() != 0);
            TEST_CHECK(doc.isPhysicalSupportLocked());

            // 21b. Separacion textura visual vs fisica (modificar visual no altera la capa de trazos)
            doc.selectLayer(doc.layers()[1].node.id); // Capa con trazo
            const auto* strokeLayer = doc.activeLayer();
            TEST_CHECK(strokeLayer && strokeLayer->surface);
            const std::uint64_t strokeHashBefore = strokeLayer->surface->computeContentHash();
            const auto flatBefore = doc.renderFlattenedRGBA();

            doc.setVisualPaperSurface("LinenCanvas");
            doc.setVisualPaperCalibration(1.3, 0.35, 1.35, 0.05);
            doc.setVisualPaperEnabled(true);
            TEST_CHECK(strokeLayer->surface->computeContentHash() == strokeHashBefore);
            const auto flatVisualChanged = doc.renderFlattenedRGBA();
            TEST_CHECK(flatVisualChanged != flatBefore);

            doc.setVisualPaperEnabled(false);
            const auto flatVisualOff = doc.renderFlattenedRGBA();
            TEST_CHECK(flatVisualOff != flatVisualChanged);
            TEST_CHECK(strokeLayer->surface->computeContentHash() == strokeHashBefore);

            TEST_CHECK(doc.saveAsAtomic(compCanvas));
        }

        {
            CanvasDocument reopened;
            TEST_CHECK(reopened.openCanvasFile(compCanvas));
            TEST_CHECK(reopened.isPhysicalSupportLocked());
            TEST_CHECK(reopened.paperSurfaceType() == PaperSurfaceType::RoughPaper);
            TEST_CHECK(!reopened.paperVisualEnabled());
            TEST_CHECK(reopened.paperVisualSurfaceKey() == "LinenCanvas");
            TEST_CHECK(!reopened.setPaperSurface(PaperSurfaceType::None, 1.0, 0.0));
        }
        std::filesystem::remove(compCanvas);
        std::filesystem::remove(compCanvas + "-wal");
        std::filesystem::remove(compCanvas + "-shm");

        // 21c. 4 modos de interaccion + comportamiento objetivo (Tinta, Grafito, Tiza, Pincel suave)
        {
            SurfaceSystem ss;
            SurfaceParams smoothP{};
            smoothP.type = PaperSurfaceType::None;
            SurfaceParams roughP{};
            roughP.type = PaperSurfaceType::RoughPaper;
            roughP.strength = 0.90;
            roughP.roughness = 0.92;
            roughP.porosity = 0.85;
            roughP.absorption = 0.88;

            const auto presets = BrushEngine::defaultPresets();

            auto measureLine = [&](BrushPreset p, const SurfaceParams& sp) {
                TiledLayerSurface surf(2, 1);
                BrushEngine eng;
                p.pressureToSize.enabled = false;
                p.pressureToOpacity.enabled = false;
                p.pressureToFlow.enabled = false;
                p.seed = 777;
                eng.setPreset(p);
                eng.setPaperSurfaceParams(&ss, sp);

                NormalizedInputSample s0{}; s0.docX = 160.0; s0.docY = 128.0; s0.pressure = 0.65;
                NormalizedInputSample s1{}; s1.docX = 352.0; s1.docY = 128.0; s1.pressure = 0.65;
                eng.beginStroke(surf, s0);
                eng.continueStroke(surf, s1);
                eng.endStroke(surf, 1);

                struct Stats {
                    double centerMean = 0.0;
                    double edgeMean = 0.0;
                    int holes = 0;
                    int centerMin = 255;
                } st{};

                int cCount = 0;
                int eCount = 0;
                const int halfR = std::max(2, static_cast<int>(p.baseSizePx * 0.45));
                for (int x = 180; x <= 332; ++x) {
                    const int tc = x / kTileSize;
                    const int lx = x % kTileSize;
                    const std::uint8_t* t = surf.tilePixels(tc, 0);
                    if (!t) continue;
                    const int ca = t[(128 * kTileSize + lx) * 4 + 3];
                    st.centerMean += ca;
                    st.centerMin = std::min(st.centerMin, ca);
                    if (ca < 220) ++st.holes;
                    ++cCount;

                    const int ey = 128 + halfR;
                    if (ey < kTileSize) {
                        st.edgeMean += t[(ey * kTileSize + lx) * 4 + 3];
                        ++eCount;
                    }
                }
                if (cCount > 0) st.centerMean /= cCount;
                if (eCount > 0) st.edgeMean /= eCount;
                return st;
            };

            // Aerografo digital suave ignora el soporte
            auto airbrush = findPresetById(presets, "airbrush_soft");
            airbrush.baseSizePx = 28.0;
            {
                BrushEngine chk;
                chk.setPreset(airbrush);
                TEST_CHECK(chk.resolveInteractionMode() == SurfaceInteractionMode::Ignore);
            }
            const auto abSmooth = measureLine(airbrush, smoothP);
            const auto abRough = measureLine(airbrush, roughP);
            TEST_CHECK(std::abs(abSmooth.centerMean - abRough.centerMean) < 0.01);
            TEST_CHECK(std::abs(abSmooth.edgeMean - abRough.edgeMean) < 0.01);

            // Tinta (EdgesOnly): nucleo limpio sin huecos de tiza, bordes sensibles a absorcion
            auto ink = findPresetById(presets, "inking_gpen");
            ink.baseSizePx = 24.0;
            {
                BrushEngine chk;
                chk.setPreset(ink);
                TEST_CHECK(chk.resolveInteractionMode() == SurfaceInteractionMode::EdgesOnly);
            }
            const auto inkRough = measureLine(ink, roughP);
            TEST_CHECK(inkRough.centerMin >= 245);
            TEST_CHECK(inkRough.holes == 0);

            // Comparacion directa de los 4 modos sobre el mismo pincel base (Tiza Pastel)
            BrushPreset baseChalk = findPresetById(presets, "chalk_pastel");
            baseChalk.baseSizePx = 28.0;
            baseChalk.opacity = 0.90;
            baseChalk.flow = 0.55;
            baseChalk.surfaceConfig.supportInfluence = 1.0;

            auto mIgnore = baseChalk; mIgnore.surfaceConfig.interactionMode = SurfaceInteractionMode::Ignore;
            auto mEdges = baseChalk; mEdges.surfaceConfig.interactionMode = SurfaceInteractionMode::EdgesOnly;
            auto mDep = baseChalk; mDep.surfaceConfig.interactionMode = SurfaceInteractionMode::DepositionOnly;
            auto mBoth = baseChalk; mBoth.surfaceConfig.interactionMode = SurfaceInteractionMode::EdgesAndDeposition;

            const auto sIgnore = measureLine(mIgnore, roughP);
            const auto sEdges = measureLine(mEdges, roughP);
            const auto sDep = measureLine(mDep, roughP);
            const auto sBoth = measureLine(mBoth, roughP);

            TEST_CHECK(sEdges.centerMean > sDep.centerMean + 2.0);
            TEST_CHECK(std::abs(sIgnore.edgeMean - sEdges.edgeMean) > 0.5 || std::abs(sIgnore.centerMean - sBoth.centerMean) > 3.0);
            TEST_CHECK(sBoth.centerMean < sIgnore.centerMean);
            TEST_CHECK(sDep.centerMean < sIgnore.centerMean);

            // Influencia configurable (0.25 vs 1.25)
            auto mLowInf = mBoth; mLowInf.surfaceConfig.supportInfluence = 0.25;
            auto mHighInf = mBoth; mHighInf.surfaceConfig.supportInfluence = 1.25;
            const auto sLow = measureLine(mLowInf, roughP);
            const auto sHigh = measureLine(mHighInf, roughP);
            TEST_CHECK(sLow.centerMean > sHigh.centerMean);

            // Grafito liso vs rugoso (Complemento Plan C §10)
            auto pencil = findPresetById(presets, "pencil_2b");
            pencil.baseSizePx = 22.0;
            const auto penSmooth = measureLine(pencil, smoothP);
            const auto penRough = measureLine(pencil, roughP);
            TEST_CHECK(penRough.centerMean < penSmooth.centerMean);

            std::cout << "[OK] Complemento Plan C Modos (alpha centro/borde): "
                      << "Ignore=" << sIgnore.centerMean << "/" << sIgnore.edgeMean
                      << " | EdgesOnly=" << sEdges.centerMean << "/" << sEdges.edgeMean
                      << " | DepositionOnly=" << sDep.centerMean << "/" << sDep.edgeMean
                      << " | Edges+Dep=" << sBoth.centerMean << "/" << sBoth.edgeMean
                      << " | InkMin=" << inkRough.centerMin
                      << " | PencilLiso/Rugoso=" << penSmooth.centerMean << "/" << penRough.centerMean
                      << std::endl;
        }

        // 21d. Importacion de imagen RGB no-tileable -> aviso de aproximacion, seamless y RAM compartida
        {
            const int w = 64, h = 64;
            std::vector<std::uint8_t> rgbImg(static_cast<std::size_t>(w * h * 4), 255);
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    const std::size_t idx = static_cast<std::size_t>((y * w + x) * 4);
                    // Gradiente cromatico fuerte no-tileable (borde x=0 muy distinto a x=63)
                    rgbImg[idx + 0] = static_cast<std::uint8_t>(20 + x * 3);
                    rgbImg[idx + 1] = static_cast<std::uint8_t>(60 + y * 2);
                    rgbImg[idx + 2] = static_cast<std::uint8_t>(200 - x * 2);
                    rgbImg[idx + 3] = 255;
                }
            }
            const auto pngBytes = ImageExchange::encodeRgbaToPng(rgbImg.data(), w, h);
            TEST_CHECK(!pngBytes.empty());

            CanvasDocument docA, docB;
            docA.newDocument(256, 256, "SharedA");
            docB.newDocument(256, 256, "SharedB");

            bool approxA = false, approxB = false;
            TEST_CHECK(ImageExchange::importSurfaceFromPngBytes(pngBytes.data(), pngBytes.size(), docA, "CustomRGB", true, approxA));
            TEST_CHECK(approxA);
            TEST_CHECK(docA.isCustomSurfaceApproximatedFromRgb());

            TEST_CHECK(ImageExchange::importSurfaceFromPngBytes(pngBytes.data(), pngBytes.size(), docB, "CustomRGB", true, approxB));
            TEST_CHECK(docA.surfaceSystem().customPyramidUseCount() >= 2);

            // Sin saltos bruscos en el limite periodico de la textura sintetizada seamless
            SurfaceParams cp{};
            cp.type = PaperSurfaceType::CustomTexture;
            cp.scale = 1.0;
            const float hEdgeL = docA.surfaceSystem().sampleHeight(cp, 63.0, 32.0, 1.0, 1.0);
            const float hEdgeR = docA.surfaceSystem().sampleHeight(cp, 64.0, 32.0, 1.0, 1.0);
            TEST_CHECK(std::abs(hEdgeL - hEdgeR) < 0.08f);
        }

        // 21e. Continuidad espacial entre tiles y a grandes coordenadas (canvas infinito)
        {
            SurfaceSystem ss;
            SurfaceParams sp{};
            sp.type = PaperSurfaceType::RoughPaper;
            sp.scale = 1.0;
            sp.strength = 0.85;

            // Equivalencia periodica exacta incluso a +/- 10 millones de pixeles (sin overflow int32)
            const double bigOffset = 256.0 * 40000.0; // 10,240,000 px
            const float hOrigin = ss.sampleCalibratedHeight(sp, 37.25, 91.75);
            const float hHugePos = ss.sampleCalibratedHeight(sp, 37.25 + bigOffset, 91.75 + bigOffset);
            const float hHugeNeg = ss.sampleCalibratedHeight(sp, 37.25 - bigOffset, 91.75 - bigOffset);
            TEST_CHECK(std::abs(hOrigin - hHugePos) < 1e-4f);
            TEST_CHECK(std::abs(hOrigin - hHugeNeg) < 1e-4f);

            // Continuidad en el limite de tile x=255 -> 256
            const float hTileL = ss.sampleCalibratedHeight(sp, 255.9, 128.0);
            const float hTileR = ss.sampleCalibratedHeight(sp, 256.1, 128.0);
            TEST_CHECK(std::abs(hTileL - hTileR) < 0.05f);
        }

        // 21f. Benchmark de rendimiento comparativo: Ignore vs EdgesAndDeposition vs CustomTexture
        {
            SurfaceSystem ss;
            std::vector<float> custom(128 * 128, 0.5f);
            for (int y = 0; y < 128; ++y) {
                for (int x = 0; x < 128; ++x) {
                    custom[static_cast<std::size_t>(y * 128 + x)] = 0.35f + 0.55f * (0.5f + 0.5f * std::sin(x * 0.25f) * std::cos(y * 0.25f));
                }
            }
            TEST_CHECK(ss.setCustomTexture(128, 128, custom, "Bench128", true));

            const auto stroke = buildSyntheticStroke(100.0, 200.0, 920.0, 520.0, 120);
            const auto runBench = [&](SurfaceInteractionMode mode, PaperSurfaceType pt) -> double {
                TiledLayerSurface surf(4, 3);
                BrushEngine eng;
                BrushPreset p = findPresetById(BrushEngine::defaultPresets(), "chalk_pastel");
                p.baseSizePx = 36.0;
                p.surfaceConfig.interactionMode = mode;
                eng.setPreset(p);
                SurfaceParams sp{};
                sp.type = pt;
                sp.strength = 0.85;
                eng.setPaperSurfaceParams(&ss, sp);

                const auto t0 = std::chrono::steady_clock::now();
                eng.beginStroke(surf, stroke.front());
                for (std::size_t i = 1; i < stroke.size(); ++i) {
                    eng.continueStroke(surf, stroke[i]);
                }
                eng.endStroke(surf, 1);
                return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            };

            const double msIgnore = runBench(SurfaceInteractionMode::Ignore, PaperSurfaceType::RoughPaper);
            const double msInteract = runBench(SurfaceInteractionMode::EdgesAndDeposition, PaperSurfaceType::RoughPaper);
            const double msCustom = runBench(SurfaceInteractionMode::EdgesAndDeposition, PaperSurfaceType::CustomTexture);
            TEST_CHECK(msIgnore < 250.0 && msInteract < 250.0 && msCustom < 250.0);
            std::cout << "[OK] Complemento Plan C Bench (120 muestras): Ignore=" << msIgnore
                      << " ms | EdgesAndDeposition=" << msInteract
                      << " ms | CustomTexture=" << msCustom << " ms" << std::endl;
        }

        std::cout << "[OK] Complemento Plan C: bloqueo global, separacion visual/fisica, 4 modos, RGB seamless compartido y grandes coordenadas" << std::endl;
    }

    // 22. Fidelidad de importación (.tpl / .abr v6+), compuertas de dinámicas, color embebido y Restablecer
    {
        auto pushBe16 = [](std::vector<std::uint8_t>& out, std::uint16_t v) {
            out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
            out.push_back(static_cast<std::uint8_t>(v & 0xFF));
        };
        auto pushBe32 = [](std::vector<std::uint8_t>& out, std::uint32_t v) {
            out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
            out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
            out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
            out.push_back(static_cast<std::uint8_t>(v & 0xFF));
        };
        auto pushBe64Double = [&](std::vector<std::uint8_t>& out, double val) {
            std::uint64_t bits = 0;
            std::memcpy(&bits, &val, sizeof(bits));
            pushBe32(out, static_cast<std::uint32_t>((bits >> 32) & 0xFFFFFFFFULL));
            pushBe32(out, static_cast<std::uint32_t>(bits & 0xFFFFFFFFULL));
        };
        auto pushRaw = [](std::vector<std::uint8_t>& out, const char* s, std::size_t n) {
            out.insert(out.end(), reinterpret_cast<const std::uint8_t*>(s), reinterpret_cast<const std::uint8_t*>(s) + n);
        };
        auto pushUtf16 = [&](std::vector<std::uint8_t>& out, const std::string& s, bool nullTerm = false) {
            pushBe32(out, static_cast<std::uint32_t>(s.size() + (nullTerm ? 1 : 0)));
            for (unsigned char c : s) pushBe16(out, c);
            if (nullTerm) pushBe16(out, 0);
        };
        auto pushKey = [&](std::vector<std::uint8_t>& out, const std::string& k) {
            if (k.size() == 4) {
                pushBe32(out, 0);
                pushRaw(out, k.data(), 4);
            } else {
                pushBe32(out, static_cast<std::uint32_t>(k.size()));
                pushRaw(out, k.data(), k.size());
            }
        };
        auto buildGrayPatternPayload = [&](const std::string& patName, const std::string& patUuid, std::uint8_t val) {
            std::vector<std::uint8_t> patPayload;
            pushBe32(patPayload, 1); // version
            pushBe32(patPayload, 1); // grayscale
            pushBe16(patPayload, 4); // h
            pushBe16(patPayload, 4); // w
            pushUtf16(patPayload, patName, true);
            patPayload.push_back(static_cast<std::uint8_t>(patUuid.size()));
            pushRaw(patPayload, patUuid.data(), patUuid.size());
            pushBe32(patPayload, 3); // vma version
            std::vector<std::uint8_t> chanData;
            pushBe32(chanData, 8);
            pushBe32(chanData, 0); pushBe32(chanData, 0); pushBe32(chanData, 4); pushBe32(chanData, 4);
            pushBe16(chanData, 8);
            chanData.push_back(0);
            chanData.insert(chanData.end(), 16, val);
            const std::uint32_t vmaLen = static_cast<std::uint32_t>(16 + 4 + 4 + chanData.size());
            pushBe32(patPayload, vmaLen);
            pushBe32(patPayload, 0); pushBe32(patPayload, 0); pushBe32(patPayload, 4); pushBe32(patPayload, 4);
            pushBe32(patPayload, 1);
            pushBe32(patPayload, 1);
            pushBe32(patPayload, static_cast<std::uint32_t>(chanData.size()));
            patPayload.insert(patPayload.end(), chanData.begin(), chanData.end());
            return patPayload;
        };

        // 22a. .TPL sintético con opacidad/flujo, FrgC RGB/HSBC, dureza 0%, tamaño 420px, espaciado 1%,
        //      direction bVTy=7, TxtC=true + profundidad sin doble atenuación, y compuertas apagadas
        {
            std::vector<std::uint8_t> tpbd;
            {
                std::vector<std::uint8_t> item;
                const std::string tipUuid = "aaaa1111-1111-1111-1111-111111111111";
                item.push_back(static_cast<std::uint8_t>(tipUuid.size()));
                pushRaw(item, tipUuid.data(), tipUuid.size());
                item.resize(item.size() + 10, 0);
                pushBe32(item, 0); pushBe32(item, 0); pushBe32(item, 4); pushBe32(item, 4);
                pushBe16(item, 8);
                item.push_back(0);
                item.insert(item.end(), 16, 210);
                pushBe32(tpbd, static_cast<std::uint32_t>(item.size()));
                tpbd.insert(tpbd.end(), item.begin(), item.end());
                while ((tpbd.size() % 4) != 0) tpbd.push_back(0);
            }

            const std::string patUuid = "bbbb2222-2222-2222-2222-222222222222";
            const auto patPayload = buildGrayPatternPayload("PapelFiel", patUuid, 140);
            std::vector<std::uint8_t> tppa;
            pushBe32(tppa, static_cast<std::uint32_t>(patPayload.size()));
            tppa.insert(tppa.end(), patPayload.begin(), patPayload.end());

            auto appendRichTool = [&](std::vector<std::uint8_t>& out,
                                      const std::string& name,
                                      bool dynEnabled,
                                      bool hsbColor) {
                pushUtf16(out, name, false);
                pushBe32(out, 16);
                pushUtf16(out, "", false);
                pushKey(out, "PbTl");
                pushBe32(out, 16); // items

                pushKey(out, "Opct"); pushRaw(out, "UntF#Prc", 8); pushBe64Double(out, dynEnabled ? 68.0 : 80.0);
                pushKey(out, "flow"); pushRaw(out, "UntF#Prc", 8); pushBe64Double(out, dynEnabled ? 42.0 : 50.0);
                pushKey(out, "useTipDynamics"); pushRaw(out, "bool", 4); out.push_back(dynEnabled ? 1 : 0);
                pushKey(out, "useTransfer"); pushRaw(out, "bool", 4); out.push_back(dynEnabled ? 1 : 0);
                pushKey(out, "useScatter"); pushRaw(out, "bool", 4); out.push_back(dynEnabled ? 1 : 0);
                pushKey(out, "useTexture"); pushRaw(out, "bool", 4); out.push_back(dynEnabled ? 1 : 0);
                pushKey(out, "TxtC"); pushRaw(out, "bool", 4); out.push_back(1);
                pushKey(out, "textureDepth"); pushRaw(out, "UntF#Prc", 8); pushBe64Double(out, 50.0);

                // FrgC (RGBC or HSBC)
                pushKey(out, "FrgC"); pushRaw(out, "Objc", 4);
                pushUtf16(out, "", false); pushKey(out, hsbColor ? "HSBC" : "RGBC");
                pushBe32(out, 3);
                if (hsbColor) {
                    pushKey(out, "H   "); pushRaw(out, "UntF#Ang", 8); pushBe64Double(out, 0.0);
                    pushKey(out, "Strt"); pushRaw(out, "doub", 4); pushBe64Double(out, 100.0);
                    pushKey(out, "Brgh"); pushRaw(out, "doub", 4); pushBe64Double(out, 100.0);
                } else {
                    pushKey(out, "Rd  "); pushRaw(out, "doub", 4); pushBe64Double(out, 210.0);
                    pushKey(out, "Grn "); pushRaw(out, "doub", 4); pushBe64Double(out, 75.0);
                    pushKey(out, "Bl  "); pushRaw(out, "doub", 4); pushBe64Double(out, 30.0);
                }

                // Brsh
                pushKey(out, "Brsh"); pushRaw(out, "Objc", 4);
                pushUtf16(out, "", false); pushKey(out, "sampledBrush");
                pushBe32(out, 4);
                pushKey(out, "Dmtr"); pushRaw(out, "UntF#Pxl", 8); pushBe64Double(out, 420.0);
                pushKey(out, "Hrdn"); pushRaw(out, "UntF#Prc", 8); pushBe64Double(out, 0.0);
                pushKey(out, "Spcn"); pushRaw(out, "UntF#Prc", 8); pushBe64Double(out, 1.0);
                pushKey(out, "sampledData"); pushRaw(out, "TEXT", 4); pushUtf16(out, "aaaa1111-1111-1111-1111-111111111111", true);

                // Txtr
                pushKey(out, "Txtr"); pushRaw(out, "Objc", 4);
                pushUtf16(out, "", false); pushKey(out, "Ptrn");
                pushBe32(out, 2);
                pushKey(out, "Idnt"); pushRaw(out, "TEXT", 4); pushUtf16(out, patUuid, true);
                pushKey(out, "Scl "); pushRaw(out, "UntF#Prc", 8); pushBe64Double(out, 150.0);

                // szVr (bVTy=2, Mnm=0)
                pushKey(out, "szVr"); pushRaw(out, "Objc", 4);
                pushUtf16(out, "", false); pushKey(out, "brVr");
                pushBe32(out, 2);
                pushKey(out, "bVTy"); pushRaw(out, "long", 4); pushBe32(out, 2);
                pushKey(out, "Mnm "); pushRaw(out, "UntF#Prc", 8); pushBe64Double(out, 0.0);

                // angleDynamics (bVTy=7 -> Direction)
                pushKey(out, "angleDynamics"); pushRaw(out, "Objc", 4);
                pushUtf16(out, "", false); pushKey(out, "brVr");
                pushBe32(out, 1);
                pushKey(out, "bVTy"); pushRaw(out, "long", 4); pushBe32(out, 7);

                // opVr (bVTy=2, Mnm=15)
                pushKey(out, "opVr"); pushRaw(out, "Objc", 4);
                pushUtf16(out, "", false); pushKey(out, "brVr");
                pushBe32(out, 2);
                pushKey(out, "bVTy"); pushRaw(out, "long", 4); pushBe32(out, 2);
                pushKey(out, "Mnm "); pushRaw(out, "UntF#Prc", 8); pushBe64Double(out, 15.0);

                // prVr (bVTy=2, Mnm=30)
                pushKey(out, "prVr"); pushRaw(out, "Objc", 4);
                pushUtf16(out, "", false); pushKey(out, "brVr");
                pushBe32(out, 2);
                pushKey(out, "bVTy"); pushRaw(out, "long", 4); pushBe32(out, 2);
                pushKey(out, "Mnm "); pushRaw(out, "UntF#Prc", 8); pushBe64Double(out, 30.0);

                // scatterDynamics
                pushKey(out, "scatterDynamics"); pushRaw(out, "Objc", 4);
                pushUtf16(out, "", false); pushKey(out, "brVr");
                pushBe32(out, 1);
                pushKey(out, "jitter"); pushRaw(out, "UntF#Prc", 8); pushBe64Double(out, 85.0);
            };

            std::vector<std::uint8_t> tptp;
            pushBe32(tptp, 2);
            appendRichTool(tptp, "FielActivo", true, false);
            appendRichTool(tptp, "FielApagado", false, true);

            std::vector<std::uint8_t> tplBytes;
            pushRaw(tplBytes, "8BTP", 4);
            pushBe32(tplBytes, 3);
            pushBe32(tplBytes, 3);
            pushRaw(tplBytes, "8BIMtpbd", 8); pushBe32(tplBytes, static_cast<std::uint32_t>(tpbd.size())); tplBytes.insert(tplBytes.end(), tpbd.begin(), tpbd.end());
            pushRaw(tplBytes, "8BIMtppa", 8); pushBe32(tplBytes, static_cast<std::uint32_t>(tppa.size())); tplBytes.insert(tplBytes.end(), tppa.begin(), tppa.end());
            pushRaw(tplBytes, "8BIMtptp", 8); pushBe32(tplBytes, static_cast<std::uint32_t>(tptp.size())); tplBytes.insert(tplBytes.end(), tptp.begin(), tptp.end());

            const BrushImportBatch batch = BrushImporter::importTplBytes(tplBytes, "PackFiel");
            TEST_CHECK(batch.success && batch.presets.size() == 2);

            BrushPreset pAct = batch.presets[0];
            TEST_CHECK(pAct.name == "FielActivo");
            TEST_CHECK(std::abs(pAct.baseSizePx - 420.0) < 1e-4);
            TEST_CHECK(std::abs(pAct.opacity - 0.68) < 1e-4);
            TEST_CHECK(std::abs(pAct.flow - 0.42) < 1e-4);
            TEST_CHECK(std::abs(pAct.hardness - 0.0) < 1e-4);
            TEST_CHECK(std::abs(pAct.spacingRatio - 0.01) < 1e-4);
            TEST_CHECK(pAct.hasPresetColor);
            TEST_CHECK(pAct.color.r == 210 && pAct.color.g == 75 && pAct.color.b == 30);
            TEST_CHECK(pAct.followStrokeDirection);
            TEST_CHECK(pAct.pressureToSize.enabled && std::abs(pAct.pressureToSize.minOut - 0.0) < 1e-4);
            TEST_CHECK(pAct.pressureToOpacity.enabled && std::abs(pAct.pressureToOpacity.minOut - 0.15) < 1e-4);
            TEST_CHECK(pAct.pressureToFlow.enabled && std::abs(pAct.pressureToFlow.minOut - 0.30) < 1e-4);
            TEST_CHECK(std::abs(pAct.scatterRatio - 0.85) < 1e-4);
            TEST_CHECK(pAct.hasPaperGrain);
            TEST_CHECK(pAct.grainMode == GrainMode::Rolling);
            TEST_CHECK(std::abs(pAct.tipGrainStrength - 1.0) < 1e-4);
            TEST_CHECK(std::abs(pAct.textureDepth - 0.50) < 1e-4);
            TEST_CHECK(std::abs(pAct.tipGrainScale - 1.50) < 1e-4);
            TEST_CHECK(pAct.customGrainWidth == 4 && pAct.customGrainHeight == 4);

            // 22c. Verificar Restablecer (restoreBrushDefaults) sobre pincel importado
            pAct.baseSizePx = 12.0;
            pAct.opacity = 0.20;
            pAct.flow = 0.99;
            pAct.hardness = 0.95;
            pAct.spacingRatio = 0.55;
            pAct.followStrokeDirection = false;
            pAct.grainMode = GrainMode::Texturized;
            pAct.softTexturing = false;
            pAct.textureDepth = 0.10;
            pAct.dualBrushEnabled = true;
            pAct.pressureToOpacity.enabled = false;
            pAct.hasPresetColor = false;
            pAct.color = ColorRGBA8{0, 0, 0, 255};
            TEST_CHECK(restoreBrushDefaults(pAct));
            TEST_CHECK(pAct.name == "FielActivo");
            TEST_CHECK(std::abs(pAct.baseSizePx - 420.0) < 1e-4);
            TEST_CHECK(std::abs(pAct.opacity - 0.68) < 1e-4);
            TEST_CHECK(std::abs(pAct.flow - 0.42) < 1e-4);
            TEST_CHECK(std::abs(pAct.hardness - 0.0) < 1e-4);
            TEST_CHECK(std::abs(pAct.spacingRatio - 0.01) < 1e-4);
            TEST_CHECK(pAct.followStrokeDirection);
            TEST_CHECK(pAct.grainMode == GrainMode::Rolling);
            TEST_CHECK(pAct.softTexturing);
            TEST_CHECK(std::abs(pAct.textureDepth - 0.50) < 1e-4);
            TEST_CHECK(!pAct.dualBrushEnabled);
            TEST_CHECK(pAct.pressureToOpacity.enabled);
            TEST_CHECK(pAct.hasPresetColor && pAct.color.r == 210 && pAct.color.g == 75 && pAct.color.b == 30);
            TEST_CHECK(pAct.customTipWidth == 4 && pAct.customGrainWidth == 4);

            const BrushPreset& pOff = batch.presets[1];
            TEST_CHECK(pOff.name == "FielApagado");
            TEST_CHECK(std::abs(pOff.opacity - 0.80) < 1e-4);
            TEST_CHECK(std::abs(pOff.flow - 0.50) < 1e-4);
            TEST_CHECK(pOff.hasPresetColor && pOff.color.r == 255 && pOff.color.g == 0 && pOff.color.b == 0);
            TEST_CHECK(!pOff.followStrokeDirection);
            TEST_CHECK(!pOff.pressureToSize.enabled);
            TEST_CHECK(!pOff.pressureToOpacity.enabled);
            TEST_CHECK(!pOff.pressureToFlow.enabled);
            TEST_CHECK(std::abs(pOff.scatterRatio - 0.0) < 1e-4);
            TEST_CHECK(!pOff.hasPaperGrain);
            TEST_CHECK(std::abs(pOff.tipGrainStrength - 0.0) < 1e-4);
        }

        // 22b. .ABR v6+ con 8BIMpatt + 8BIMdesc (sin grano falso cuando useTexture=false)
        {
            const std::string abrPatUuid = "cccc3333-3333-3333-3333-333333333333";
            const auto patPayload = buildGrayPatternPayload("AbrPat", abrPatUuid, 120);
            std::vector<std::uint8_t> pattBlock;
            pushBe32(pattBlock, static_cast<std::uint32_t>(patPayload.size()));
            pattBlock.insert(pattBlock.end(), patPayload.begin(), patPayload.end());

            std::vector<std::uint8_t> descBlock;
            pushBe32(descBlock, 16); // version
            pushUtf16(descBlock, "", false);
            pushKey(descBlock, "null");
            pushBe32(descBlock, 1); // 1 key ("Brsh")
            pushKey(descBlock, "Brsh");
            pushRaw(descBlock, "VlLs", 4);
            pushBe32(descBlock, 2); // 2 presets

            auto appendAbrPreset = [&](const std::string& nm, bool textured) {
                pushRaw(descBlock, "Objc", 4);
                pushUtf16(descBlock, "", false);
                pushKey(descBlock, "brushPreset");
                pushBe32(descBlock, textured ? 13 : 3);

                pushKey(descBlock, "Nm  "); pushRaw(descBlock, "TEXT", 4); pushUtf16(descBlock, nm, true);
                pushKey(descBlock, "Brsh"); pushRaw(descBlock, "Objc", 4);
                pushUtf16(descBlock, "", false); pushKey(descBlock, "computedBrush");
                pushBe32(descBlock, 3);
                pushKey(descBlock, "Dmtr"); pushRaw(descBlock, "UntF#Pxl", 8); pushBe64Double(descBlock, textured ? 64.0 : 20.0);
                pushKey(descBlock, "Hrdn"); pushRaw(descBlock, "UntF#Prc", 8); pushBe64Double(descBlock, 25.0);
                pushKey(descBlock, "Spcn"); pushRaw(descBlock, "UntF#Prc", 8); pushBe64Double(descBlock, 10.0);

                if (textured) {
                    pushKey(descBlock, "Opct"); pushRaw(descBlock, "UntF#Prc", 8); pushBe64Double(descBlock, 72.0);
                    pushKey(descBlock, "flow"); pushRaw(descBlock, "UntF#Prc", 8); pushBe64Double(descBlock, 55.0);
                    pushKey(descBlock, "useTipDynamics"); pushRaw(descBlock, "bool", 4); descBlock.push_back(1);
                    pushKey(descBlock, "useTransfer"); pushRaw(descBlock, "bool", 4); descBlock.push_back(1);
                    pushKey(descBlock, "useTexture"); pushRaw(descBlock, "bool", 4); descBlock.push_back(1);
                    pushKey(descBlock, "TxtC"); pushRaw(descBlock, "bool", 4); descBlock.push_back(1);
                    pushKey(descBlock, "textureDepth"); pushRaw(descBlock, "UntF#Prc", 8); pushBe64Double(descBlock, 60.0);

                    pushKey(descBlock, "Txtr"); pushRaw(descBlock, "Objc", 4);
                    pushUtf16(descBlock, "", false); pushKey(descBlock, "Ptrn");
                    pushBe32(descBlock, 1);
                    pushKey(descBlock, "Idnt"); pushRaw(descBlock, "TEXT", 4); pushUtf16(descBlock, abrPatUuid, true);

                    pushKey(descBlock, "angleDynamics"); pushRaw(descBlock, "Objc", 4);
                    pushUtf16(descBlock, "", false); pushKey(descBlock, "brVr");
                    pushBe32(descBlock, 1);
                    pushKey(descBlock, "bVTy"); pushRaw(descBlock, "long", 4); pushBe32(descBlock, 7);

                    pushKey(descBlock, "opVr"); pushRaw(descBlock, "Objc", 4);
                    pushUtf16(descBlock, "", false); pushKey(descBlock, "brVr");
                    pushBe32(descBlock, 2);
                    pushKey(descBlock, "bVTy"); pushRaw(descBlock, "long", 4); pushBe32(descBlock, 2);
                    pushKey(descBlock, "Mnm "); pushRaw(descBlock, "UntF#Prc", 8); pushBe64Double(descBlock, 20.0);

                    pushKey(descBlock, "prVr"); pushRaw(descBlock, "Objc", 4);
                    pushUtf16(descBlock, "", false); pushKey(descBlock, "brVr");
                    pushBe32(descBlock, 2);
                    pushKey(descBlock, "bVTy"); pushRaw(descBlock, "long", 4); pushBe32(descBlock, 2);
                    pushKey(descBlock, "Mnm "); pushRaw(descBlock, "UntF#Prc", 8); pushBe64Double(descBlock, 35.0);
                } else {
                    pushKey(descBlock, "useTexture"); pushRaw(descBlock, "bool", 4); descBlock.push_back(0);
                }
            };

            appendAbrPreset("AbrTexturizado", true);
            appendAbrPreset("AbrLimpio", false);

            std::vector<std::uint8_t> abrBytes;
            pushBe16(abrBytes, 6);
            pushBe16(abrBytes, 2);
            auto push8bim = [&](const char tag[4], const std::vector<std::uint8_t>& block) {
                pushRaw(abrBytes, "8BIM", 4);
                pushRaw(abrBytes, tag, 4);
                pushBe32(abrBytes, static_cast<std::uint32_t>(block.size()));
                abrBytes.insert(abrBytes.end(), block.begin(), block.end());
                while ((abrBytes.size() % 4) != 0) abrBytes.push_back(0);
            };
            push8bim("patt", pattBlock);
            push8bim("desc", descBlock);

            const BrushImportBatch abrBatch = BrushImporter::importAbrBytes(abrBytes, "AbrV6Fiel");
            TEST_CHECK(abrBatch.success && abrBatch.presets.size() == 2);
            const BrushPreset& a0 = abrBatch.presets[0];
            TEST_CHECK(a0.name == "AbrTexturizado");
            TEST_CHECK(std::abs(a0.opacity - 0.72) < 1e-4);
            TEST_CHECK(std::abs(a0.flow - 0.55) < 1e-4);
            TEST_CHECK(a0.followStrokeDirection);
            TEST_CHECK(a0.pressureToOpacity.enabled && std::abs(a0.pressureToOpacity.minOut - 0.20) < 1e-4);
            TEST_CHECK(a0.pressureToFlow.enabled && std::abs(a0.pressureToFlow.minOut - 0.35) < 1e-4);
            TEST_CHECK(a0.hasPaperGrain && a0.grainMode == GrainMode::Rolling);
            TEST_CHECK(std::abs(a0.tipGrainStrength - 1.0) < 1e-4 && std::abs(a0.textureDepth - 0.60) < 1e-4);
            TEST_CHECK(a0.customGrainWidth == 4 && a0.customGrainHeight == 4);

            const BrushPreset& a1 = abrBatch.presets[1];
            TEST_CHECK(a1.name == "AbrLimpio");
            TEST_CHECK(std::abs(a1.opacity - 1.0) < 1e-4);
            TEST_CHECK(std::abs(a1.flow - 1.0) < 1e-4);
            TEST_CHECK(!a1.hasPaperGrain);
            TEST_CHECK(std::abs(a1.tipGrainStrength - 0.0) < 1e-4);
        }

        std::cout << "[OK] Fidelidad de importacion (.tpl/.abr v6+), dinamicas, color embebido y Restablecer verificados" << std::endl;
    }

    std::cout << "=== Todas las pruebas del nucleo aprobadas ===" << std::endl;
    return 0;
}
