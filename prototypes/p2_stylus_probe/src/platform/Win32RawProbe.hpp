#pragma once

#include "../core/InputSessionLogger.hpp"

#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QString>
#include <memory>

namespace p2 {

// Filtro nativo opcional para Windows que inspecciona mensajes brutos:
// - WM_POINTER* (incluyendo GetPointerPenInfoHistory)
// - WT_PACKET de Wintab32.dll (cargada dinámicamente si existe en el sistema)
// No reemplaza ni bloquea los eventos de Qt: los registra en paralelo para comparar.
class Win32RawProbe : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
public:
    explicit Win32RawProbe(InputSessionLogger* logger, QObject* parent = nullptr);
    ~Win32RawProbe() override;

    bool initForWindow(quintptr hwndValue, bool enableWintabProbe);
    void setTestTag(const std::string& tag) { m_testTag = tag; }

    bool isWintabDllLoaded() const noexcept { return m_wintabLoaded; }
    bool isWintabContextOpen() const noexcept { return m_wintabContextOpen; }
    QString rawProbeSummary() const { return m_summary; }

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    InputSessionLogger* m_logger = nullptr;
    std::string m_testTag = "freehand";
    bool m_wintabLoaded = false;
    bool m_wintabContextOpen = false;
    QString m_summary = QStringLiteral("Sonda Win32 no inicializada");
};

} // namespace p2
