#pragma once

#include "BrushPreset.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace studio {

struct BrushImportBatch {
    bool success = false;
    std::string sourceFormat = "Unknown";
    std::string groupName;
    std::string errorMessage;
    std::vector<BrushPreset> presets;
    std::vector<PresetCompatibilityReport> reports;
};

// Importador multi-formato clean-room en C++20 puro (0 código GPL):
// - Adobe Photoshop (.abr v1/v2 y v6+ 8BIM samp/desc/patt, y .tpl 8BTP)
// - Krita (.kpp PNG+XML y .bundle ZIP)
// - Clip Studio Paint (.sut SQLite Node/Variant/MaterialFile)
// - MyPaint (.myb JSON con curvas multipunto) y GIMP (.gbr)
class BrushImporter {
public:
    static PresetCompatibilityReport importFromFile(const std::string& filePath, BrushPreset& outPreset);
    static BrushImportBatch importBatchFromFile(const std::string& filePath);

    static BrushImportBatch importAbrBytes(const std::vector<std::uint8_t>& bytes,
                                           const std::string& fallbackName);
    static BrushImportBatch importAbrFile(const std::string& filePath);

    static BrushImportBatch importTplBytes(const std::vector<std::uint8_t>& bytes,
                                           const std::string& fallbackName);
    static BrushImportBatch importTplFile(const std::string& filePath);

    static PresetCompatibilityReport importKppBytes(const std::vector<std::uint8_t>& pngBytes,
                                                      const std::string& fallbackName,
                                                      BrushPreset& outPreset);
    static PresetCompatibilityReport importKppFile(const std::string& filePath, BrushPreset& outPreset);
    static BrushImportBatch importKritaBundleFile(const std::string& filePath);

    static PresetCompatibilityReport importSutFile(const std::string& filePath, BrushPreset& outPreset);

    static PresetCompatibilityReport importMyPaintJsonString(const std::string& jsonText,
                                                             const std::string& fallbackName,
                                                             BrushPreset& outPreset);
    static PresetCompatibilityReport importGimpGbrFile(const std::string& filePath, BrushPreset& outPreset);
};

} // namespace studio
