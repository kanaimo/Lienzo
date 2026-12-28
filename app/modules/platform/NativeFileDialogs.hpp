#pragma once

#include <QString>

class QQuickWindow;

namespace studio {

// Diálogos nativos Win32 directos (comdlg32 / shell32) para evitar ventanas auxiliares _q_titlebar de QtQuick.Dialogs.
class NativeFileDialogs {
public:
    static QString openCanvasFile(QQuickWindow* ownerWindow);
    static QString openAnyArtworkFile(QQuickWindow* ownerWindow);
    static QString openImageLayerFile(QQuickWindow* ownerWindow);
    static QString openBrushFile(QQuickWindow* ownerWindow);
    static QString saveCanvasFile(QQuickWindow* ownerWindow, const QString& suggestedName = QStringLiteral("ilustracion.canvas"));
    static QString exportArtworkFile(QQuickWindow* ownerWindow, const QString& suggestedName = QStringLiteral("ilustracion.png"));
    static QString pickVaultFolder(QQuickWindow* ownerWindow, const QString& initialPath = {});
};

} // namespace studio
