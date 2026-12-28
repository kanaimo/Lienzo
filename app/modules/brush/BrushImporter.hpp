#pragma once

#include "BrushPreset.hpp"

#include <string>

namespace studio {

// Importador de pinceles externos (.myb MyPaint JSON y .gbr GIMP bitmap v1/v2)
// implementado en C++20 puro (sin código GPL) con informe honesto de parámetros
// conservados, aproximados y no soportados (Documento 01).
class BrushImporter {
public:
    static PresetCompatibilityReport importFromFile(const std::string& filePath, BrushPreset& outPreset);
    static PresetCompatibilityReport importMyPaintJsonString(const std::string& jsonText,
                                                             const std::string& fallbackName,
                                                             BrushPreset& outPreset);
    static PresetCompatibilityReport importGimpGbrFile(const std::string& filePath, BrushPreset& outPreset);
};

} // namespace studio
