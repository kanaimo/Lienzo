#include "UndoHistory.hpp"

#include <algorithm>

namespace studio {

UndoHistory::UndoHistory(std::size_t maxSteps)
    : m_maxSteps(std::max<std::size_t>(1, maxSteps)) {}

void UndoHistory::clear() {
    m_undoStack.clear();
    m_redoStack.clear();
}

void UndoHistory::pushStroke(UndoStrokeEntry entry) {
    if (entry.deltas.empty()) {
        return;
    }
    m_redoStack.clear();
    m_undoStack.push_back(std::move(entry));
    while (m_undoStack.size() > m_maxSteps) {
        m_undoStack.pop_front();
    }
}

bool UndoHistory::popUndo(UndoStrokeEntry& outEntry) {
    if (m_undoStack.empty()) {
        return false;
    }
    outEntry = std::move(m_undoStack.back());
    m_undoStack.pop_back();
    return true;
}

bool UndoHistory::popRedo(UndoStrokeEntry& outEntry) {
    if (m_redoStack.empty()) {
        return false;
    }
    outEntry = std::move(m_redoStack.back());
    m_redoStack.pop_back();
    return true;
}

void UndoHistory::pushRedoAfterUndo(UndoStrokeEntry entry) {
    m_redoStack.push_back(std::move(entry));
    while (m_redoStack.size() > m_maxSteps) {
        m_redoStack.pop_front();
    }
}

void UndoHistory::pushUndoAfterRedo(UndoStrokeEntry entry) {
    m_undoStack.push_back(std::move(entry));
    while (m_undoStack.size() > m_maxSteps) {
        m_undoStack.pop_front();
    }
}

} // namespace studio
