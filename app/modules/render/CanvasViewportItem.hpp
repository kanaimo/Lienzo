#pragma once

#include "../brush/BrushEngine.hpp"
#include "../brush/BrushImporter.hpp"
#include "../document/CanvasDocument.hpp"
#include "../geometry/RulerSystem.hpp"
#include "../input/InputNormalizer.hpp"
#include "../input/InputTypes.hpp"

#include <QColor>
#include <QImage>
#include <QMap>
#include <QPointer>
#include <QQuickItem>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <memory>
#include <vector>

namespace studio {

class BrushPreviewItem;

class CanvasViewportItem : public QQuickItem {
    Q_OBJECT
    // Cámara / Navegación
    Q_PROPERTY(qreal panX READ panX WRITE setPanX NOTIFY viewChanged)
    Q_PROPERTY(qreal panY READ panY WRITE setPanY NOTIFY viewChanged)
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY viewChanged)
    Q_PROPERTY(qreal rotationDeg READ rotationDeg WRITE setRotationDeg NOTIFY viewChanged)
    Q_PROPERTY(bool panMode READ panMode WRITE setPanMode NOTIFY viewChanged)
    Q_PROPERTY(bool mirrorView READ mirrorView WRITE setMirrorView NOTIFY viewChanged)
    Q_PROPERTY(bool eyedropperMode READ eyedropperMode WRITE setEyedropperMode NOTIFY brushChanged)

    // Estación de Herramienta (Pincel v2) y Estación de Pintura (Color/Opacidad/Flujo)
    Q_PROPERTY(int activePresetIndex READ activePresetIndex NOTIFY brushChanged)
    Q_PROPERTY(QVariantList presetsModel READ presetsModel NOTIFY brushChanged)
    Q_PROPERTY(QVariantList brushGroupsModel READ brushGroupsModel NOTIFY brushChanged)
    Q_PROPERTY(qreal brushSizePx READ brushSizePx WRITE setBrushSize NOTIFY brushChanged)
    Q_PROPERTY(qreal brushOpacity READ brushOpacity WRITE setBrushOpacity NOTIFY brushChanged)
    Q_PROPERTY(qreal brushFlow READ brushFlow WRITE setBrushFlow NOTIFY brushChanged)
    Q_PROPERTY(qreal brushHardness READ brushHardness WRITE setBrushHardness NOTIFY brushChanged)
    Q_PROPERTY(bool eraserMode READ eraserMode WRITE setEraserMode NOTIFY brushChanged)
    Q_PROPERTY(QColor brushColor READ brushColor NOTIFY brushChanged)
    Q_PROPERTY(QVariantList colorHistory READ colorHistory NOTIFY brushChanged)
    Q_PROPERTY(QVariantList recentBrushes READ recentBrushes NOTIFY brushChanged)
    Q_PROPERTY(QVariantMap activeBrushDetails READ activeBrushDetails NOTIFY brushChanged)
    Q_PROPERTY(QVariantList pendingImportBatch READ pendingImportBatch NOTIFY pendingImportBatchChanged)
    Q_PROPERTY(QString pendingImportGroup READ pendingImportGroup NOTIFY pendingImportBatchChanged)

    // Papel y Superficie Física anclada al documento (Doc 05 + Plan C Complemento)
    Q_PROPERTY(int paperSurfaceType READ paperSurfaceType NOTIFY documentChanged)
    Q_PROPERTY(qreal paperGrainScale READ paperGrainScale NOTIFY documentChanged)
    Q_PROPERTY(qreal paperGrainStrength READ paperGrainStrength NOTIFY documentChanged)
    Q_PROPERTY(qreal paperContrast READ paperContrast NOTIFY documentChanged)
    Q_PROPERTY(qreal paperBrightness READ paperBrightness NOTIFY documentChanged)
    Q_PROPERTY(bool paperVisible READ paperVisible NOTIFY layersChanged)
    Q_PROPERTY(bool physicalSupportLocked READ physicalSupportLocked NOTIFY documentChanged)
    Q_PROPERTY(QString customSurfaceName READ customSurfaceName NOTIFY documentChanged)
    Q_PROPERTY(bool customSurfaceApproximated READ customSurfaceApproximated NOTIFY documentChanged)

    // Apariencia visual del papel (separada de la física del soporte)
    Q_PROPERTY(bool paperVisualEnabled READ paperVisualEnabled NOTIFY documentChanged)
    Q_PROPERTY(QString paperVisualSurfaceKey READ paperVisualSurfaceKey NOTIFY documentChanged)
    Q_PROPERTY(qreal paperVisualScale READ paperVisualScale NOTIFY documentChanged)
    Q_PROPERTY(qreal paperVisualStrength READ paperVisualStrength NOTIFY documentChanged)
    Q_PROPERTY(qreal paperVisualContrast READ paperVisualContrast NOTIFY documentChanged)
    Q_PROPERTY(qreal paperVisualBrightness READ paperVisualBrightness NOTIFY documentChanged)

    // Reglas y geometría (Doc 06)
    Q_PROPERTY(int rulerType READ rulerType WRITE setRulerType NOTIFY rulerChanged)
    Q_PROPERTY(qreal rulerAngleDeg READ rulerAngleDeg WRITE setRulerAngleDeg NOTIFY rulerChanged)
    Q_PROPERTY(int rulerSymmetryAxes READ rulerSymmetryAxes WRITE setRulerSymmetryAxes NOTIFY rulerChanged)
    Q_PROPERTY(bool rulerConcentric READ rulerConcentric WRITE setRulerConcentric NOTIFY rulerChanged)
    Q_PROPERTY(QVariantMap rulerGuides READ rulerGuides NOTIFY rulerChanged)

    // Pestañas de Capas/Hojas + Espacio de Proyectos + Vista Dividida
    Q_PROPERTY(QVariantList tabsModel READ tabsModel NOTIFY tabsChanged)
    Q_PROPERTY(int activeTabIndex READ activeTabIndex NOTIFY tabsChanged)
    Q_PROPERTY(QString vaultFolderPath READ vaultFolderPath NOTIFY vaultChanged)
    Q_PROPERTY(QString vaultSearchQuery READ vaultSearchQuery WRITE setVaultSearchQuery NOTIFY vaultChanged)
    Q_PROPERTY(QVariantList vaultFilesModel READ vaultFilesModel NOTIFY vaultChanged)

    Q_PROPERTY(bool isSplitOpen READ isSplitOpen NOTIFY splitChanged)
    Q_PROPERTY(bool isDuplicateSplit READ isDuplicateSplit NOTIFY splitChanged)
    Q_PROPERTY(QString splitTitle READ splitTitle NOTIFY splitChanged)

    // Capas, Grupos y Flipbook unificado ("hojas de un bloc")
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY documentChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY documentChanged)
    Q_PROPERTY(QVariantList layersModel READ layersModel NOTIFY layersChanged)
    Q_PROPERTY(QVariantList topLayerTabsModel READ topLayerTabsModel NOTIFY layersChanged)
    Q_PROPERTY(quint64 activeGroupId READ activeGroupId NOTIFY layersChanged)
    Q_PROPERTY(QString activeGroupName READ activeGroupName NOTIFY layersChanged)
    Q_PROPERTY(QString layerSearchQuery READ layerSearchQuery WRITE setLayerSearchQuery NOTIFY layersChanged)
    Q_PROPERTY(QString layerFilterMode READ layerFilterMode WRITE setLayerFilterMode NOTIFY layersChanged)
    Q_PROPERTY(int thumbnailRevision READ thumbnailRevision NOTIFY layersChanged)
    Q_PROPERTY(quint64 activeLayerId READ activeLayerId NOTIFY layersChanged)
    Q_PROPERTY(QString activeLayerName READ activeLayerName NOTIFY layersChanged)
    Q_PROPERTY(QString layerBreadcrumb READ layerBreadcrumb NOTIFY layersChanged)

    Q_PROPERTY(bool flipbookMode READ flipbookMode NOTIFY flipbookChanged)
    Q_PROPERTY(bool onionSkin READ onionSkin NOTIFY flipbookChanged)
    Q_PROPERTY(bool flipbookPlaying READ flipbookPlaying NOTIFY flipbookChanged)
    Q_PROPERTY(int flipbookFps READ flipbookFps NOTIFY flipbookChanged)

    Q_PROPERTY(QString documentName READ documentName NOTIFY documentChanged)
    Q_PROPERTY(QString currentFilePath READ currentFilePath NOTIFY documentChanged)
    Q_PROPERTY(int docWidthPx READ docWidthPx NOTIFY documentChanged)
    Q_PROPERTY(int docHeightPx READ docHeightPx NOTIFY documentChanged)
    Q_PROPERTY(bool hasUnsavedChanges READ hasUnsavedChanges NOTIFY documentChanged)
    Q_PROPERTY(QVariantMap lastExchangeReport READ lastExchangeReport NOTIFY exchangeReportReady)
    Q_PROPERTY(QString statusText READ statusText NOTIFY telemetryChanged)
    Q_PROPERTY(QString telemetryText READ telemetryText NOTIFY telemetryChanged)

public:
    explicit CanvasViewportItem(QQuickItem* parent = nullptr);

    void handleWin32Sample(const RawInputSample& sample);
    QImage renderLayerThumbnail(quint64 layerId, int reqW, int reqH) const;

    // Vinculación Vista Dividida / Duplicada compartiendo RAM de CanvasDocument
    Q_INVOKABLE void setSplitPeer(QObject* splitObj);
    Q_INVOKABLE void setPrimaryOwner(QObject* primaryObj);
    bool isSplitOpen() const noexcept;
    bool isDuplicateSplit() const noexcept;
    QString splitTitle() const;
    Q_INVOKABLE void toggleSplitDuplicate();
    Q_INVOKABLE bool openSplitVaultFile(const QString& filePath);
    Q_INVOKABLE void closeSplitView();

    // Cámara
    qreal panX() const noexcept;
    qreal panY() const noexcept;
    qreal zoom() const noexcept;
    qreal rotationDeg() const noexcept;
    bool panMode() const noexcept { return m_panMode; }
    bool mirrorView() const noexcept;
    bool eyedropperMode() const noexcept { return m_eyedropperMode; }

    Q_INVOKABLE void setPanX(qreal v);
    Q_INVOKABLE void setPanY(qreal v);
    Q_INVOKABLE void setZoom(qreal v);
    Q_INVOKABLE void setRotationDeg(qreal deg);
    Q_INVOKABLE void setPanMode(bool enabled);
    Q_INVOKABLE void setMirrorView(bool enabled);
    Q_INVOKABLE void setEyedropperMode(bool enabled);
    Q_INVOKABLE void resetCamera();

    // Pincel y Pintura
    int activePresetIndex() const noexcept { return m_activePresetIndex; }
    QVariantList presetsModel() const;
    QVariantList brushGroupsModel() const;
    qreal brushSizePx() const noexcept { return m_activeBrushSizePx; }
    qreal brushOpacity() const noexcept { return m_activeOpacity; }
    qreal brushFlow() const noexcept { return m_activeFlow; }
    qreal brushHardness() const noexcept { return m_activeHardness; }
    bool eraserMode() const noexcept { return m_eraserMode; }
    QColor brushColor() const noexcept { return m_activeColor; }
    QVariantList colorHistory() const { return m_colorHistory; }
    QVariantList recentBrushes() const { return m_recentBrushes; }
    QVariantMap activeBrushDetails() const;
    QVariantList pendingImportBatch() const;
    QString pendingImportGroup() const;

    Q_INVOKABLE void setBrushSize(qreal px);
    Q_INVOKABLE void setBrushOpacity(qreal opacity);
    Q_INVOKABLE void setBrushFlow(qreal flow);
    Q_INVOKABLE void setBrushHardness(qreal hardness);
    Q_INVOKABLE void setEraserMode(bool enabled);
    Q_INVOKABLE void selectPreset(int index);
    Q_INVOKABLE void setBrushColorHex(const QString& hex);
    Q_INVOKABLE void setBrushColorRgb(int r, int g, int b);
    Q_INVOKABLE void setBrushColorHsv(qreal hDeg, qreal s, qreal v);
    Q_INVOKABLE void recordColorInHistory(const QColor& c);
    Q_INVOKABLE bool importBrushWithDialog(const QString& targetGroup = QString());
    Q_INVOKABLE bool importFromPendingBatch(int index, const QString& targetGroup = QString());
    Q_INVOKABLE int importAllPendingBatch(const QString& targetGroup = QString());
    Q_INVOKABLE bool setBrushCategory(int index, const QString& category);
    Q_INVOKABLE bool deleteBrush(int index);
    Q_INVOKABLE void updateActiveBrushParam(const QString& key, const QVariant& value);
    Q_INVOKABLE void resetActiveBrushToFactory();
    Q_INVOKABLE bool duplicateActiveBrush(const QString& newName);
    Q_INVOKABLE void attachBrushPreview(QObject* previewObj);
    Q_INVOKABLE void showActiveBrushReport();

    // Papel y Superficie (Doc 05 + Plan C Complemento)
    int paperSurfaceType() const noexcept;
    qreal paperGrainScale() const noexcept;
    qreal paperGrainStrength() const noexcept;
    qreal paperContrast() const noexcept;
    qreal paperBrightness() const noexcept;
    bool paperVisible() const noexcept;
    bool physicalSupportLocked() const noexcept;
    QString customSurfaceName() const;
    bool customSurfaceApproximated() const noexcept;
    bool paperVisualEnabled() const noexcept;
    QString paperVisualSurfaceKey() const;
    qreal paperVisualScale() const noexcept;
    qreal paperVisualStrength() const noexcept;
    qreal paperVisualContrast() const noexcept;
    qreal paperVisualBrightness() const noexcept;

    Q_INVOKABLE void setPaperSurface(int type);
    Q_INVOKABLE void setPaperGrainScale(qreal scale);
    Q_INVOKABLE void setPaperGrainStrength(qreal strength);
    Q_INVOKABLE void setPaperContrast(qreal contrast);
    Q_INVOKABLE void setPaperBrightness(qreal brightness);
    Q_INVOKABLE bool importCustomPaperImageWithDialog(bool makeSeamless = true);
    Q_INVOKABLE bool clearCustomPaperTexture();
    Q_INVOKABLE void togglePaperVisible();
    Q_INVOKABLE void setVisualPaperEnabled(bool enabled);
    Q_INVOKABLE void setVisualPaperSurfaceKey(const QString& key);
    Q_INVOKABLE void setVisualPaperScale(qreal scale);
    Q_INVOKABLE void setVisualPaperStrength(qreal strength);
    Q_INVOKABLE void setVisualPaperContrast(qreal contrast);
    Q_INVOKABLE void setVisualPaperBrightness(qreal brightness);

    // Reglas geométricas (Doc 06)
    int rulerType() const noexcept;
    qreal rulerAngleDeg() const noexcept;
    int rulerSymmetryAxes() const noexcept;
    bool rulerConcentric() const noexcept;
    QVariantMap rulerGuides() const;

    Q_INVOKABLE void setRulerType(int type);
    Q_INVOKABLE void setRulerAngleDeg(qreal angleDeg);
    Q_INVOKABLE void setRulerSymmetryAxes(int axes);
    Q_INVOKABLE void setRulerConcentric(bool enabled);
    Q_INVOKABLE void centerRulerInView();

    // Pestañas y Espacio de Proyectos (workspace.json virtual)
    QVariantList tabsModel() const;
    int activeTabIndex() const noexcept { return m_activeTabIndex; }
    QString vaultFolderPath() const { return m_vaultFolderPath; }
    QString vaultSearchQuery() const { return m_vaultSearchQuery; }
    QVariantList vaultFilesModel() const;

    Q_INVOKABLE void newDocumentTab(int widthPx, int heightPx, const QString& name, const QString& paperHex = QStringLiteral("#F6F4EE"), int paperSurfaceType = 0);
    Q_INVOKABLE void switchTab(int index);
    Q_INVOKABLE void closeTab(int index);
    Q_INVOKABLE void setVaultSearchQuery(const QString& q);
    Q_INVOKABLE void refreshVaultFiles();
    Q_INVOKABLE void pickVaultFolder();
    Q_INVOKABLE bool openVaultFile(const QString& filePath);
    Q_INVOKABLE bool createVaultProject(int widthPx, int heightPx, const QString& name, const QString& paperHex = QStringLiteral("#F6F4EE"), int paperSurfaceType = 0);
    Q_INVOKABLE void toggleProjectPinned(const QString& filePath);
    Q_INVOKABLE void cycleProjectCategory(const QString& filePath);
    Q_INVOKABLE void moveProjectVirtualOrder(const QString& filePath, int delta);

    // Documento, Capas, Flipbook e Intercambio
    bool canUndo() const noexcept;
    bool canRedo() const noexcept;
    QVariantList layersModel() const;
    QVariantList topLayerTabsModel() const;
    quint64 activeGroupId() const noexcept;
    QString activeGroupName() const;
    QString layerSearchQuery() const { return m_layerSearchQuery; }
    QString layerFilterMode() const { return m_layerFilterMode; }
    int thumbnailRevision() const noexcept { return m_thumbnailRevision; }
    quint64 activeLayerId() const noexcept;
    QString activeLayerName() const;
    QString layerBreadcrumb() const;

    bool flipbookMode() const noexcept;
    bool onionSkin() const noexcept;
    bool flipbookPlaying() const noexcept { return m_flipbookPlaying; }
    int flipbookFps() const noexcept { return m_flipbookFps; }

    QString documentName() const;
    QString currentFilePath() const;
    int docWidthPx() const noexcept;
    int docHeightPx() const noexcept;
    bool hasUnsavedChanges() const noexcept;
    QVariantMap lastExchangeReport() const { return m_lastExchangeReport; }
    QString statusText() const { return m_statusText; }
    QString telemetryText() const { return m_telemetryText; }

    Q_INVOKABLE void setLayerSearchQuery(const QString& q);
    Q_INVOKABLE void setLayerFilterMode(const QString& mode);

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void clearActiveLayer();

    Q_INVOKABLE void addLayer();
    Q_INVOKABLE void addGroup();
    Q_INVOKABLE void duplicateActiveLayer();
    Q_INVOKABLE void removeLayer(quint64 layerId);
    Q_INVOKABLE void selectLayer(quint64 layerId);
    Q_INVOKABLE void enterGroupOrSelectLayer(quint64 layerId);
    Q_INVOKABLE void exitGroupView();
    Q_INVOKABLE void moveLayerUp(quint64 layerId);
    Q_INVOKABLE void moveLayerDown(quint64 layerId);
    Q_INVOKABLE void toggleLayerVisible(quint64 layerId);
    Q_INVOKABLE void toggleLayerLocked(quint64 layerId);
    Q_INVOKABLE void toggleLayerClipping(quint64 layerId);
    Q_INVOKABLE void toggleLayerExpanded(quint64 layerId);
    Q_INVOKABLE void setLayerOpacity(quint64 layerId, qreal opacity);
    Q_INVOKABLE void setLayerHoldFrames(quint64 layerId, int holdFrames);
    Q_INVOKABLE void cycleLayerBlendMode(quint64 layerId);
    Q_INVOKABLE void renameLayer(quint64 layerId, const QString& newName);

    Q_INVOKABLE void toggleFlipbookMode();
    Q_INVOKABLE void toggleOnionSkin();
    Q_INVOKABLE void toggleFlipbookPlay();
    Q_INVOKABLE void cycleFlipbookFps();
    Q_INVOKABLE void stepFlipbook(int dir);

    Q_INVOKABLE void newDocument(int widthPx, int heightPx, const QString& name);
    Q_INVOKABLE bool openCanvasFileUrl(const QString& fileUrlOrPath);
    Q_INVOKABLE bool openCanvasWithDialog();
    Q_INVOKABLE bool openAnyFileWithDialog();
    Q_INVOKABLE bool importImageAsLayerWithDialog();
    Q_INVOKABLE bool saveDocument();
    Q_INVOKABLE bool saveDocumentAsUrl(const QString& fileUrlOrPath);
    Q_INVOKABLE bool saveDocumentAsWithDialog();
    Q_INVOKABLE bool exportArtworkWithDialog();

signals:
    void viewChanged();
    void brushChanged();
    void pendingImportBatchChanged();
    void brushPackReady();
    void rulerChanged();
    void tabsChanged();
    void vaultChanged();
    void splitChanged();
    void layersChanged();
    void flipbookChanged();
    void documentChanged();
    void exchangeReportReady();
    void telemetryChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    bool event(QEvent* ev) override;
    void mousePressEvent(QMouseEvent* ev) override;
    void mouseMoveEvent(QMouseEvent* ev) override;
    void mouseReleaseEvent(QMouseEvent* ev) override;
    void wheelEvent(QWheelEvent* ev) override;

private:
    friend class CanvasRenderNode;
    friend class CanvasRenderNodeFinal;

    struct DocumentTab {
        std::shared_ptr<CanvasDocument> doc;
        qreal panX = 0.0;
        qreal panY = 0.0;
        qreal zoom = 0.55;
        qreal rotationDeg = 0.0;
        bool mirrorView = false;
        bool initialFitDone = false;
        quint64 activeGroupId = 0;
        RulerSpec ruler{};
    };

    struct VaultMeta {
        bool pinned = false;
        QString category = QStringLiteral("Estudios");
        int sortOrder = 100000;
    };

    struct VaultEntry {
        QString name;
        QString fileName;
        QString path;
        QString modifiedText;
        qint64 sizeKB = 0;
        bool pinned = false;
        QString category = QStringLiteral("Estudios");
        int sortOrder = 100000;
    };

    CanvasDocument& activeDoc();
    const CanvasDocument& activeDoc() const;
    std::shared_ptr<CanvasDocument> activeDocShared() const;
    DocumentTab& activeTab();
    const DocumentTab& activeTab() const;

    static QString normalizeLocalPath(const QString& urlOrPath);
    static QString defaultCategoryForName(const QString& name);
    void itemToDoc(double itemX, double itemY, double& outDocX, double& outDocY) const noexcept;
    void docToItem(double docX, double docY, double& outItemX, double& outItemY) const noexcept;
    void pickColorAtItemPos(double itemX, double itemY);
    void processNormalizedSample(const RawInputSample& raw);
    void syncToolSettingsFromPrimary();
    void applyCurrentPreset();
    void refreshTelemetryText();
    void sampleMemoryPeak();
    void triggerCompositeSync(bool forceFullSync = false);
    void receivePeerDirtyUploads(const std::vector<TileDirtyUpload>& dirty);
    void receivePeerFullSync();
    void scheduleNextFlipbookTick();

    void loadWorkspaceMetadata();
    void saveWorkspaceMetadata() const;
    void scanVaultDirectory();
    void emitActiveDocumentState(bool fullTextureUpload);
    void syncBrushPreview();
    bool isFactoryPresetId(const std::string& id) const;
    QString userPresetsFilePath() const;
    void loadUserPresetsFromDisk();
    void saveUserPresetsToDisk() const;

    std::vector<DocumentTab> m_tabs;
    int m_activeTabIndex = 0;

    // Soporte de Vista Dividida / Duplicada
    QPointer<CanvasViewportItem> m_splitPeer;
    QPointer<CanvasViewportItem> m_primaryOwner;
    QPointer<BrushPreviewItem> m_brushPreview;
    std::shared_ptr<CanvasDocument> m_splitDoc;

    QString m_vaultFolderPath;
    QString m_vaultSearchQuery;
    std::vector<VaultEntry> m_vaultFiles;
    QMap<QString, VaultMeta> m_vaultMetaMap;

    QString m_layerSearchQuery;
    QString m_layerFilterMode = QStringLiteral("all");
    int m_thumbnailRevision = 1;

    InputNormalizer m_normalizer;
    BrushEngine m_brushEngine;
    std::vector<BrushPreset> m_factoryPresets;
    std::vector<BrushPreset> m_presets;
    QStringList m_deletedFactoryIds;
    BrushImportBatch m_pendingImportBatch;

    int m_activePresetIndex = 0;
    qreal m_activeBrushSizePx = 14.0;
    qreal m_activeOpacity = 1.0;
    qreal m_activeFlow = 1.0;
    qreal m_activeHardness = 0.90;
    bool m_eraserMode = false;
    bool m_eyedropperMode = false;
    QColor m_activeColor{20, 24, 32};
    QVariantList m_colorHistory;
    QVariantList m_recentBrushes;

    bool m_flipbookPlaying = false;
    int m_flipbookFps = 6;
    QTimer m_flipbookTimer;

    bool m_initialFitDone = false;
    bool m_panMode = false;
    bool m_needsFullUpload = true;
    std::vector<TileDirtyUpload> m_pendingDirty;

    bool m_nativeStrokeActive = false;
    bool m_qtMouseStrokeActive = false;
    bool m_qtTabletStrokeActive = false;
    bool m_panningWithMouse = false;
    QPointF m_lastPanPos{};
    std::int64_t m_lastNativeSampleUs = 0;

    int m_curSamples = 0;
    int m_curHistorical = 0;
    double m_curTotalStepMs = 0.0;
    std::string m_rhiBackend = "D3D11";
    double m_maxProcessRamMB = 0.0;
    int m_lastUploadedTiles = 0;

    QTimer m_autosaveTimer;
    QTimer m_deferredCompositeTimer;
    QVariantMap m_lastExchangeReport;
    QString m_statusText = QStringLiteral("Lienzo · Motor v2");
    QString m_telemetryText = QStringLiteral("Lienzo 2048×1280");
};

} // namespace studio
