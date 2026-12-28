#pragma once

#include "../core/Types.hpp"
#include "../tiles/TiledLayerSurface.hpp"

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace studio {

struct TileDelta {
    int col = 0;
    int row = 0;
    ConstTilePtr before;
    ConstTilePtr after;
};

struct UndoStrokeEntry {
    std::uint64_t layerId = 0;
    std::string label;
    std::vector<TileDelta> deltas;
};

// Historial Undo/Redo por referencia Copy-on-Write de tiles tocados (04_DOCUMENT_LAYER_ANIMATION §6).
// Nunca clona el lienzo completo; solo guarda los tiles modificados por el trazo.
class UndoHistory {
public:
    explicit UndoHistory(std::size_t maxSteps = 64);

    void clear();
    void pushStroke(UndoStrokeEntry entry);

    bool canUndo() const noexcept { return !m_undoStack.empty(); }
    bool canRedo() const noexcept { return !m_redoStack.empty(); }
    std::size_t undoCount() const noexcept { return m_undoStack.size(); }
    std::size_t redoCount() const noexcept { return m_redoStack.size(); }

    bool popUndo(UndoStrokeEntry& outEntry);
    bool popRedo(UndoStrokeEntry& outEntry);
    void pushRedoAfterUndo(UndoStrokeEntry entry);
    void pushUndoAfterRedo(UndoStrokeEntry entry);

private:
    std::size_t m_maxSteps = 64;
    std::deque<UndoStrokeEntry> m_undoStack;
    std::deque<UndoStrokeEntry> m_redoStack;
};

} // namespace studio
