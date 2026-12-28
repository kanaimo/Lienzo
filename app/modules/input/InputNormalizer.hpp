#pragma once

#include "InputTypes.hpp"

namespace studio {

// Normalizador de entrada (02_TABLET_INPUT): suavizado EMA temporal sin fabricar ejes ausentes.
class InputNormalizer {
public:
    void reset() noexcept;

    NormalizedInputSample normalize(const RawInputSample& raw,
                                    double docX,
                                    double docY) noexcept;

private:
    bool m_hasPrev = false;
    double m_prevDocX = 0.0;
    double m_prevDocY = 0.0;
    std::int64_t m_prevTimestampUs = 0;
    double m_smoothedSpeed = 0.0;
};

} // namespace studio
