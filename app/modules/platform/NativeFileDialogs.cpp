#include "NativeFileDialogs.hpp"

#include <QQuickWindow>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#include <shlobj.h>
#include <algorithm>
#include <array>
#endif

namespace studio {

namespace {
#ifdef _WIN32
QString runOpenDialog(QQuickWindow* ownerWindow, const wchar_t* filter, const wchar_t* title, const wchar_t* defExt) {
    std::array<wchar_t, 2048> fileBuf{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = ownerWindow ? reinterpret_cast<HWND>(ownerWindow->winId()) : nullptr;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = fileBuf.data();
    ofn.nMaxFile = static_cast<DWORD>(fileBuf.size());
    ofn.lpstrTitle = title;
    ofn.lpstrDefExt = defExt;
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameW(&ofn)) {
        return QString::fromWCharArray(fileBuf.data());
    }
    return {};
}

QString runSaveDialog(QQuickWindow* ownerWindow,
                      const wchar_t* filter,
                      const wchar_t* title,
                      const wchar_t* defExt,
                      const QString& suggestedName) {
    std::array<wchar_t, 2048> fileBuf{};
    if (!suggestedName.isEmpty()) {
        const std::wstring wName = suggestedName.toStdWString();
        const std::size_t copyLen = std::min(wName.size(), fileBuf.size() - 1);
        for (std::size_t i = 0; i < copyLen; ++i) {
            fileBuf[i] = wName[i];
        }
    }

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = ownerWindow ? reinterpret_cast<HWND>(ownerWindow->winId()) : nullptr;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = fileBuf.data();
    ofn.nMaxFile = static_cast<DWORD>(fileBuf.size());
    ofn.lpstrTitle = title;
    ofn.lpstrDefExt = defExt;
    ofn.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetSaveFileNameW(&ofn)) {
        return QString::fromWCharArray(fileBuf.data());
    }
    return {};
}
#endif
} // namespace

QString NativeFileDialogs::openCanvasFile(QQuickWindow* ownerWindow) {
#ifdef _WIN32
    return runOpenDialog(
        ownerWindow,
        L"Documentos Canvas (*.canvas)\0*.canvas\0Todos los archivos (*.*)\0*.*\0",
        L"Abrir documento .canvas",
        L"canvas");
#else
    Q_UNUSED(ownerWindow);
    return {};
#endif
}

QString NativeFileDialogs::openAnyArtworkFile(QQuickWindow* ownerWindow) {
#ifdef _WIN32
    return runOpenDialog(
        ownerWindow,
        L"Todos los formatos (*.canvas;*.ora;*.png;*.jpg;*.jpeg)\0*.canvas;*.ora;*.png;*.jpg;*.jpeg\0"
        L"Documentos Canvas (*.canvas)\0*.canvas\0"
        L"OpenRaster (*.ora)\0*.ora\0"
        L"Imágenes PNG/JPEG (*.png;*.jpg;*.jpeg)\0*.png;*.jpg;*.jpeg\0",
        L"Abrir proyecto o imagen",
        L"canvas");
#else
    Q_UNUSED(ownerWindow);
    return {};
#endif
}

QString NativeFileDialogs::openImageLayerFile(QQuickWindow* ownerWindow) {
#ifdef _WIN32
    return runOpenDialog(
        ownerWindow,
        L"Imágenes (*.png;*.jpg;*.jpeg)\0*.png;*.jpg;*.jpeg\0Todos los archivos (*.*)\0*.*\0",
        L"Importar imagen como capa",
        L"png");
#else
    Q_UNUSED(ownerWindow);
    return {};
#endif
}

QString NativeFileDialogs::openBrushFile(QQuickWindow* ownerWindow) {
#ifdef _WIN32
    return runOpenDialog(
        ownerWindow,
        L"Pinceles compatibles (*.abr;*.tpl;*.kpp;*.bundle;*.sut;*.myb;*.gbr)\0*.abr;*.tpl;*.kpp;*.bundle;*.sut;*.myb;*.gbr\0"
        L"Photoshop Brush / Tool Presets (.abr;*.tpl)\0*.abr;*.tpl\0"
        L"Krita Preset / Bundle (.kpp;*.bundle)\0*.kpp;*.bundle\0"
        L"Clip Studio SubTool (.sut)\0*.sut\0"
        L"MyPaint / GIMP (.myb;*.gbr)\0*.myb;*.gbr\0"
        L"Todos los archivos (*.*)\0*.*\0",
        L"Importar pincel (.abr / .tpl / .kpp / .sut / .myb / .gbr)",
        L"abr");
#else
    Q_UNUSED(ownerWindow);
    return {};
#endif
}

QString NativeFileDialogs::saveCanvasFile(QQuickWindow* ownerWindow, const QString& suggestedName) {
#ifdef _WIN32
    return runSaveDialog(
        ownerWindow,
        L"Documentos Canvas (*.canvas)\0*.canvas\0Todos los archivos (*.*)\0*.*\0",
        L"Guardar documento .canvas",
        L"canvas",
        suggestedName);
#else
    Q_UNUSED(ownerWindow);
    Q_UNUSED(suggestedName);
    return {};
#endif
}

QString NativeFileDialogs::exportArtworkFile(QQuickWindow* ownerWindow, const QString& suggestedName) {
#ifdef _WIN32
    return runSaveDialog(
        ownerWindow,
        L"Imagen PNG (*.png)\0*.png\0"
        L"OpenRaster con capas (*.ora)\0*.ora\0"
        L"Imagen JPEG (*.jpg;*.jpeg)\0*.jpg;*.jpeg\0",
        L"Exportar ilustración",
        L"png",
        suggestedName);
#else
    Q_UNUSED(ownerWindow);
    Q_UNUSED(suggestedName);
    return {};
#endif
}

QString NativeFileDialogs::pickVaultFolder(QQuickWindow* ownerWindow, const QString& initialPath) {
#ifdef _WIN32
    Q_UNUSED(initialPath);
    BROWSEINFOW bi{};
    bi.hwndOwner = ownerWindow ? reinterpret_cast<HWND>(ownerWindow->winId()) : nullptr;
    bi.lpszTitle = L"Seleccionar carpeta de Bóveda (Proyectos .canvas)";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_USENEWUI;

    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (!pidl) {
        return {};
    }
    std::array<wchar_t, 2048> pathBuf{};
    const BOOL ok = SHGetPathFromIDListW(pidl, pathBuf.data());
    CoTaskMemFree(pidl);
    return ok ? QString::fromWCharArray(pathBuf.data()) : QString{};
#else
    Q_UNUSED(ownerWindow);
    Q_UNUSED(initialPath);
    return {};
#endif
}

} // namespace studio
