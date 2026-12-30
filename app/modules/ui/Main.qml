import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StudioApp 1.0

ApplicationWindow {
    id: root
    width: 1540
    height: 940
    minimumWidth: 380
    minimumHeight: 540
    visible: true
    color: m3.surfaceDim
    title: "Taller de Dibujo 2D"

    // Adaptación modular horizontal <-> vertical (Windows / Android)
    readonly property bool compactMode: width < 1080 || height > width * 1.02

    // Escala tipográfica y táctil Material Design 3 (cómoda para escritorio y táctil)
    readonly property int uiFontXs: compactMode ? 12 : 11
    readonly property int uiFontSm: compactMode ? 13 : 12
    readonly property int uiFontMd: compactMode ? 15 : 14
    readonly property int uiFontLg: compactMode ? 18 : 16
    readonly property int uiBtnH: compactMode ? 38 : 34
    readonly property int uiBtnSmH: compactMode ? 34 : 30
    readonly property int uiSliderH: compactMode ? 30 : 26

    // Estado del espacio de trabajo
    property bool zenMode: false
    property bool showVaultPanel: !compactMode
    property bool showToolsDock: true
    property bool showLayerTreeDrawer: false
    property bool rulerDockerOpen: false

    // Acordeones en escritorio / pestaña activa en modo compacto
    property bool secColorOpen: true
    property bool secGodetOpen: true
    property bool secBrushOpen: true
    property bool secSurfaceOpen: true
    property int compactStudioTab: 2

    // Popover de ajustes de hoja / capa activa
    property var popoverLayerData: null
    property int brushStudioTab: 0
    property var collapsedBrushGroups: ({})
    property int pendingDeleteBrushIndex: -1
    property string pendingDeleteBrushName: ""
    property string importTargetGroupChoice: ""

    function isBrushGroupOpen(groupName) {
        return !Boolean(root.collapsedBrushGroups[groupName])
    }

    function toggleBrushGroup(groupName) {
        var next = ({})
        for (var k in root.collapsedBrushGroups) {
            next[k] = root.collapsedBrushGroups[k]
        }
        next[groupName] = !Boolean(next[groupName])
        root.collapsedBrushGroups = next
    }

    function brushesInGroup(groupName) {
        var out = []
        var list = canvas.presetsModel
        for (var i = 0; i < list.length; i++) {
            var cat = list[i].category || "Usuario"
            if (cat === groupName) out.push(list[i])
        }
        return out
    }

    property int themeIndex: 0
    property real currentHueDeg: 215
    property real currentSat: 0.72
    property real currentVal: 0.25

    onCompactModeChanged: {
        if (compactMode) {
            root.showVaultPanel = false
        }
    }

    // =========================================================================
    // MATERIAL DESIGN 3 — TOKENS DE COLOR TONAL Y ELEVACIÓN
    // =========================================================================
    readonly property var themes: [
        {
            name: "M3 Azul Tonal",
            surfaceDim: "#111318",
            surfaceContainerLowest: "#0C0E13",
            surfaceContainerLow: "#191C22",
            surfaceContainer: "#1E2128",
            surfaceContainerHigh: "#282B33",
            surfaceContainerHighest: "#33363F",
            onSurface: "#E3E2E9",
            onSurfaceVariant: "#C4C6D0",
            primary: "#A8C7FA",
            onPrimary: "#062E6F",
            primaryContainer: "#22467E",
            onPrimaryContainer: "#D6E3FF",
            secondaryContainer: "#3A4659",
            onSecondaryContainer: "#D6E3FF",
            outline: "#8E9099",
            outlineVariant: "#383B44",
            errorContainer: "#691E24",
            onErrorContainer: "#FFDAD6"
        },
        {
            name: "M3 Amatista",
            surfaceDim: "#121116",
            surfaceContainerLowest: "#0D0C11",
            surfaceContainerLow: "#1A1920",
            surfaceContainer: "#201F27",
            surfaceContainerHigh: "#2B2933",
            surfaceContainerHighest: "#36343E",
            onSurface: "#E6E1E9",
            onSurfaceVariant: "#CAC4D0",
            primary: "#D0BCFF",
            onPrimary: "#381E72",
            primaryContainer: "#4F378B",
            onPrimaryContainer: "#EADDFF",
            secondaryContainer: "#4A4458",
            onSecondaryContainer: "#E8DEF8",
            outline: "#938F99",
            outlineVariant: "#3F3B47",
            errorContainer: "#691E24",
            onErrorContainer: "#FFDAD6"
        },
        {
            name: "M3 Papel Claro",
            surfaceDim: "#FAF9FD",
            surfaceContainerLowest: "#E8E8EE",
            surfaceContainerLow: "#F3F2F8",
            surfaceContainer: "#ECEBF2",
            surfaceContainerHigh: "#E5E4EC",
            surfaceContainerHighest: "#DDDCE5",
            onSurface: "#1A1B20",
            onSurfaceVariant: "#44474F",
            primary: "#2F58A8",
            onPrimary: "#FFFFFF",
            primaryContainer: "#D8E2FF",
            onPrimaryContainer: "#001A41",
            secondaryContainer: "#DCE2F9",
            onSecondaryContainer: "#151B2C",
            outline: "#74777F",
            outlineVariant: "#C4C6D0",
            errorContainer: "#FFDAD6",
            onErrorContainer: "#690005"
        }
    ]
    readonly property var m3: themes[themeIndex]

    // =========================================================================
    // MATERIAL DESIGN 3 — COMPONENTES REUTILIZABLES (PARA COHESIÓN DE SUITE)
    // =========================================================================
    component M3Button: Button {
        id: btnRoot
        property string variant: "tonal" // "filled" | "tonal" | "outlined" | "text" | "danger"
        property bool active: false
        property int radiusPx: 14
        property int fontSizePx: root.uiFontXs
        property bool boldText: false
        property color customTextColor: "transparent"

        implicitHeight: root.uiBtnSmH
        leftPadding: 12
        rightPadding: 12

        readonly property color fillBg: {
            if (variant === "filled" || active) return m3.primary
            if (variant === "danger") return m3.errorContainer
            if (variant === "tonal") return m3.surfaceContainerHigh
            return "transparent"
        }
        readonly property color labelFg: {
            if (customTextColor.a > 0.01) return customTextColor
            if (variant === "filled" || active) return m3.onPrimary
            if (variant === "danger") return m3.onErrorContainer
            if (variant === "text") return m3.onSurfaceVariant
            return m3.onSurface
        }

        background: Rectangle {
            radius: btnRoot.radiusPx
            color: btnRoot.fillBg
            border.color: (btnRoot.variant === "outlined") ? m3.outlineVariant : "transparent"
            border.width: (btnRoot.variant === "outlined") ? 1 : 0
            opacity: btnRoot.enabled ? 1.0 : 0.42

            // Capa de estado Material 3 (State Layer)
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                color: btnRoot.labelFg
                opacity: btnRoot.pressed ? 0.14 : (btnRoot.hovered ? 0.08 : 0.0)
                Behavior on opacity { NumberAnimation { duration: 110 } }
            }
        }

        contentItem: Text {
            text: btnRoot.text
            color: btnRoot.labelFg
            font.pixelSize: btnRoot.fontSizePx
            font.weight: (btnRoot.boldText || btnRoot.active || btnRoot.variant === "filled") ? Font.DemiBold : Font.Medium
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            opacity: btnRoot.enabled ? 1.0 : 0.50
        }
    }

    component M3Slider: Slider {
        id: sldRoot
        implicitHeight: root.uiSliderH
        padding: 0

        background: Item {
            x: sldRoot.leftPadding
            y: sldRoot.topPadding + (sldRoot.availableHeight - height) / 2
            width: sldRoot.availableWidth
            height: 6

            // Pista inactiva
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                x: Math.min(parent.width, sldRoot.visualPosition * parent.width + 6)
                width: Math.max(0, parent.width - x)
                height: 4
                radius: 2
                color: m3.surfaceContainerHighest
            }
            // Pista activa
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                x: 0
                width: Math.max(0, sldRoot.visualPosition * parent.width - 6)
                height: 6
                radius: 3
                color: m3.primary
            }
        }

        handle: Item {
            x: sldRoot.leftPadding + sldRoot.visualPosition * (sldRoot.availableWidth - width)
            y: sldRoot.topPadding + (sldRoot.availableHeight - height) / 2
            width: 14
            height: 24

            Rectangle {
                anchors.centerIn: parent
                width: sldRoot.pressed ? 3 : 4
                height: sldRoot.pressed ? 24 : 20
                radius: 2
                color: m3.primary
                Behavior on width { NumberAnimation { duration: 90 } }
                Behavior on height { NumberAnimation { duration: 90 } }
            }
        }
    }

    component M3TextField: TextField {
        id: tfRoot
        implicitHeight: root.uiBtnH
        color: m3.onSurface
        placeholderTextColor: m3.onSurfaceVariant
        font.pixelSize: root.uiFontSm
        leftPadding: 12
        rightPadding: 12
        verticalAlignment: TextInput.AlignVCenter
        background: Rectangle {
            radius: 10
            color: m3.surfaceContainerHighest
            border.color: tfRoot.activeFocus ? m3.primary : m3.outlineVariant
            border.width: tfRoot.activeFocus ? 2 : 1
        }
    }

    component M3Switch: Switch {
        id: swRoot
        implicitWidth: 46
        implicitHeight: 28
        padding: 0
        indicator: Rectangle {
            implicitWidth: 46
            implicitHeight: 26
            x: swRoot.leftPadding
            y: parent.height / 2 - height / 2
            radius: 13
            color: swRoot.checked ? m3.primary : m3.surfaceContainerHighest
            border.color: swRoot.checked ? m3.primary : m3.outline
            border.width: swRoot.checked ? 0 : 1.5

            Rectangle {
                x: swRoot.checked ? parent.width - width - 4 : 5
                anchors.verticalCenter: parent.verticalCenter
                width: swRoot.checked ? 18 : 14
                height: swRoot.checked ? 18 : 14
                radius: width / 2
                color: swRoot.checked ? m3.onPrimary : m3.outline
                Behavior on x { NumberAnimation { duration: 120 } }
            }
        }
    }

    component M3ScrollBar: ScrollBar {
        id: sbRoot
        policy: ScrollBar.AsNeeded
        implicitWidth: orientation === Qt.Vertical ? 10 : 48
        implicitHeight: orientation === Qt.Horizontal ? 10 : 48
        padding: 2

        background: Rectangle {
            radius: 5
            color: (sbRoot.hovered || sbRoot.pressed) ? m3.surfaceContainerHighest : "transparent"
            opacity: 0.45
        }

        contentItem: Rectangle {
            implicitWidth: sbRoot.orientation === Qt.Vertical ? 6 : 36
            implicitHeight: sbRoot.orientation === Qt.Horizontal ? 6 : 36
            radius: 3
            color: sbRoot.pressed ? m3.primary : (sbRoot.hovered ? m3.onSurfaceVariant : m3.outline)
            opacity: sbRoot.active ? 0.92 : 0.48
            Behavior on opacity { NumberAnimation { duration: 140 } }
        }
    }

    function syncHsvFromCanvas() {
        var c = canvas.brushColor
        var maxC = Math.max(c.r, Math.max(c.g, c.b))
        var minC = Math.min(c.r, Math.min(c.g, c.b))
        var delta = maxC - minC
        var h = currentHueDeg
        if (delta > 0.0001) {
            if (maxC === c.r) h = 60 * (((c.g - c.b) / delta) % 6)
            else if (maxC === c.g) h = 60 * ((c.b - c.r) / delta + 2)
            else h = 60 * ((c.r - c.g) / delta + 4)
            if (h < 0) h += 360
        }
        currentHueDeg = h
        if (maxC > 0.0001) currentSat = delta / maxC
        currentVal = maxC
        if (svCanvas) svCanvas.requestPaint()
    }

    function openLayerOptionsFor(tabItem, layerData) {
        if (!tabItem || !layerData) return
        root.popoverLayerData = layerData
        var pt = tabItem.mapToItem(root.contentItem, 0, tabItem.height + 6)
        layerOptionsPopup.x = Math.max(8, Math.min(root.width - layerOptionsPopup.width - 8, pt.x))
        layerOptionsPopup.y = Math.max(8, Math.min(root.height - 290, pt.y))
        layerOptionsPopup.open()
    }

    function refreshPopoverData() {
        if (!layerOptionsPopup.opened || !root.popoverLayerData) return
        var tabs = canvas.topLayerTabsModel
        for (var i = 0; i < tabs.length; i++) {
            if (tabs[i].id === root.popoverLayerData.id) {
                root.popoverLayerData = tabs[i]
                return
            }
        }
        layerOptionsPopup.close()
    }

    function openCommandPalette() {
        cmdSearchField.text = ""
        rebuildCommandList("")
        commandPalettePopup.open()
        cmdSearchField.forceActiveFocus()
    }

    function rebuildCommandList(q) {
        commandModel.clear()
        var query = q.trim().toLowerCase()

        var actions = [
            { kind: "Acción", title: "Nuevo lienzo / proyecto", actionId: "new_doc" },
            { kind: "Acción", title: "Abrir .canvas / .ora / imagen", actionId: "open_any" },
            { kind: "Acción", title: "Guardar proyecto .canvas", actionId: "save_doc" },
            { kind: "Acción", title: "Exportar PNG / JPEG / OpenRaster (.ora)", actionId: "export_art" },
            { kind: "Acción", title: "Importar PNG/JPG como hoja", actionId: "import_layer" },
            { kind: "Pincel", title: "Importar pincel (.abr / .tpl / .kpp / .sut / .myb / .gbr)", actionId: "import_brush" },
            { kind: "Pincel", title: "Abrir Estudio Avanzado de Pinceles", actionId: "brush_studio" },
            { kind: "Pincel", title: "Ver compatibilidad del pincel activo", actionId: "brush_report" },
            { kind: "Flipbook", title: "Alternar modo Flipbook (hojas de bloc)", actionId: "toggle_flipbook" },
            { kind: "Vista", title: "Alternar vista dividida / duplicada", actionId: "toggle_split" },
            { kind: "Vista", title: "Centrar lienzo en pantalla", actionId: "reset_cam" },
            { kind: "Vista", title: "Alternar espejo horizontal de vista", actionId: "mirror_view" },
            { kind: "Vista", title: "Alternar modo concentración (Tab)", actionId: "toggle_zen" },
            { kind: "Vista", title: "Cambiar tema tonal M3", actionId: "cycle_theme" },
            { kind: "Regla", title: "Desactivar regla geométrica", actionId: "ruler_0" },
            { kind: "Regla", title: "Activar Regla Lineal", actionId: "ruler_1" },
            { kind: "Regla", title: "Activar Líneas Paralelas", actionId: "ruler_2" },
            { kind: "Regla", title: "Activar Regla Elipse", actionId: "ruler_3" },
            { kind: "Regla", title: "Activar Simetría / Espejo", actionId: "ruler_4" },
            { kind: "Capas", title: "Añadir nueva hoja / capa", actionId: "add_layer" },
            { kind: "Capas", title: "Añadir nuevo grupo", actionId: "add_group" }
        ]

        for (var i = 0; i < actions.length; i++) {
            var a = actions[i]
            if (query === "" || a.title.toLowerCase().indexOf(query) !== -1 || a.kind.toLowerCase().indexOf(query) !== -1) {
                commandModel.append({ kind: a.kind, title: a.title, actionId: a.actionId, targetId: 0 })
            }
        }

        var presets = canvas.presetsModel
        for (var b = 0; b < presets.length; b++) {
            var pr = presets[b]
            if (query === "" || pr.name.toLowerCase().indexOf(query) !== -1 || "pincel".indexOf(query) !== -1) {
                commandModel.append({
                    kind: "Pincel",
                    title: pr.name,
                    actionId: "select_brush",
                    targetId: pr.index
                })
            }
        }

        var ls = canvas.layersModel
        for (var j = 0; j < ls.length; j++) {
            var layer = ls[j]
            if (query === "" || layer.name.toLowerCase().indexOf(query) !== -1) {
                commandModel.append({
                    kind: layer.isGroup ? "Grupo" : "Ir a hoja",
                    title: layer.name,
                    actionId: "select_layer",
                    targetId: layer.id
                })
            }
        }
    }

    function executeCommand(actionId, targetId) {
        if (actionId === "new_doc") newDocPopup.open()
        else if (actionId === "open_any") canvas.openAnyFileWithDialog()
        else if (actionId === "save_doc") {
            if (canvas.currentFilePath.length > 0) canvas.saveDocument()
            else canvas.saveDocumentAsWithDialog()
        }
        else if (actionId === "export_art") canvas.exportArtworkWithDialog()
        else if (actionId === "import_layer") canvas.importImageAsLayerWithDialog()
        else if (actionId === "import_brush") importBrushTargetPopup.open()
        else if (actionId === "brush_studio") brushEditorPopup.open()
        else if (actionId === "brush_report") canvas.showActiveBrushReport()
        else if (actionId === "toggle_flipbook") canvas.toggleFlipbookMode()
        else if (actionId === "toggle_split") canvas.toggleSplitDuplicate()
        else if (actionId === "reset_cam") canvas.resetCamera()
        else if (actionId === "mirror_view") canvas.setMirrorView(!canvas.mirrorView)
        else if (actionId === "toggle_zen") root.zenMode = !root.zenMode
        else if (actionId === "cycle_theme") root.themeIndex = (root.themeIndex + 1) % root.themes.length
        else if (actionId === "ruler_0") canvas.setRulerType(0)
        else if (actionId === "ruler_1") canvas.setRulerType(1)
        else if (actionId === "ruler_2") canvas.setRulerType(2)
        else if (actionId === "ruler_3") canvas.setRulerType(3)
        else if (actionId === "ruler_4") canvas.setRulerType(4)
        else if (actionId === "add_layer") canvas.addLayer()
        else if (actionId === "add_group") canvas.addGroup()
        else if (actionId === "select_brush") canvas.selectPreset(targetId)
        else if (actionId === "select_layer") canvas.selectLayer(targetId)
        commandPalettePopup.close()
    }

    ListModel { id: commandModel }

    // Atajos globales
    Shortcut { sequence: "Ctrl+Z"; onActivated: canvas.undo() }
    Shortcut { sequence: "Ctrl+Y"; onActivated: canvas.redo() }
    Shortcut { sequence: "Ctrl+Shift+Z"; onActivated: canvas.redo() }
    Shortcut {
        sequence: "Ctrl+S"
        onActivated: {
            if (canvas.currentFilePath.length > 0) canvas.saveDocument()
            else canvas.saveDocumentAsWithDialog()
        }
    }
    Shortcut { sequence: "Ctrl+K"; onActivated: root.openCommandPalette() }
    Shortcut { sequence: "Ctrl+P"; onActivated: root.openCommandPalette() }
    Shortcut { sequence: "Ctrl+N"; onActivated: newDocPopup.open() }
    Shortcut { sequence: "Tab"; onActivated: root.zenMode = !root.zenMode }
    Shortcut { sequence: "E"; onActivated: canvas.setEraserMode(!canvas.eraserMode) }
    Shortcut { sequence: "I"; onActivated: canvas.setEyedropperMode(!canvas.eyedropperMode) }
    Shortcut { sequence: "M"; onActivated: canvas.setMirrorView(!canvas.mirrorView) }
    Shortcut { sequence: "Space"; onActivated: canvas.setPanMode(!canvas.panMode) }
    Shortcut { sequence: "["; onActivated: canvas.setBrushSize(canvas.brushSizePx - 4) }
    Shortcut { sequence: "]"; onActivated: canvas.setBrushSize(canvas.brushSizePx + 4) }
    Shortcut { sequence: "Left"; enabled: canvas.flipbookMode; onActivated: canvas.stepFlipbook(-1) }
    Shortcut { sequence: "Right"; enabled: canvas.flipbookMode; onActivated: canvas.stepFlipbook(1) }

    Connections {
        target: canvas
        function onBrushChanged() { root.syncHsvFromCanvas() }
        function onExchangeReportReady() { exchangeReportPopup.open() }
        function onBrushPackReady() {
            importPackGroupField.text = canvas.pendingImportGroup
            brushPackPopup.open()
        }
        function onRulerChanged() { rulerOverlay.requestPaint() }
        function onViewChanged() { rulerOverlay.requestPaint() }
        function onLayersChanged() { root.refreshPopoverData() }
    }

    Component.onCompleted: {
        root.syncHsvFromCanvas()
        canvas.setSplitPeer(canvasSplit)
        canvasSplit.setPrimaryOwner(canvas)
    }

    // =========================================================================
    // CAJÓN DE NAVEGACIÓN DE PROYECTOS (CONTENIDO COMPARTIDO M3)
    // =========================================================================
    Component {
        id: projectsPanelContent

        ColumnLayout {
            id: projCol
            anchors.fill: parent
            spacing: 0

            // Cabecera del Drawer M3
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: root.compactMode ? 52 : 46
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 10
                    spacing: 8
                    Text {
                        text: "Proyectos"
                        color: m3.onSurface
                        font.pixelSize: root.uiFontMd
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    M3Button {
                        text: "Carpeta"
                        variant: "outlined"
                        implicitHeight: root.uiBtnSmH
                        onClicked: canvas.pickVaultFolder()
                    }
                    M3Button {
                        text: root.compactMode ? "✕" : "◧"
                        variant: "text"
                        implicitWidth: root.uiBtnSmH
                        implicitHeight: root.uiBtnSmH
                        fontSizePx: root.uiFontMd
                        onClicked: root.showVaultPanel = false
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: m3.outlineVariant }
            }

            // Acciones rápidas de archivo (.canvas / .ora / PNG)
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 12
                Layout.bottomMargin: 8
                spacing: 6
                M3Button {
                    Layout.fillWidth: true
                    text: "Abrir"
                    variant: "tonal"
                    onClicked: canvas.openAnyFileWithDialog()
                }
                M3Button {
                    Layout.fillWidth: true
                    text: canvas.hasUnsavedChanges ? "Guardar*" : "Guardar"
                    variant: canvas.hasUnsavedChanges ? "filled" : "tonal"
                    onClicked: {
                        if (canvas.currentFilePath.length > 0) canvas.saveDocument()
                        else canvas.saveDocumentAsWithDialog()
                    }
                }
                M3Button {
                    Layout.fillWidth: true
                    text: "Exportar"
                    variant: "tonal"
                    onClicked: canvas.exportArtworkWithDialog()
                }
            }

            // Buscador + Nuevo proyecto (FAB compacto M3)
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                Layout.bottomMargin: 10
                spacing: 8
                M3TextField {
                    Layout.fillWidth: true
                    placeholderText: "Filtrar proyectos..."
                    text: canvas.vaultSearchQuery
                    onTextChanged: canvas.setVaultSearchQuery(text)
                }
                M3Button {
                    text: "+"
                    variant: "filled"
                    radiusPx: 12
                    fontSizePx: 18
                    implicitWidth: root.uiBtnH
                    implicitHeight: root.uiBtnH
                    onClicked: newDocPopup.open()
                }
            }

            // Lista escrolable: Fijados al principio + Categorías virtuales
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                Layout.bottomMargin: 12
                clip: true
                ScrollBar.vertical: M3ScrollBar {}
                ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AlwaysOff }

                Column {
                    width: projCol.width - 28
                    spacing: 14

                    // Tarjetas fijadas (M3 Filled Tonal Cards)
                    Column {
                        width: parent.width
                        spacing: 8
                        visible: {
                            var list = canvas.vaultFilesModel
                            for (var i = 0; i < list.length; i++) if (list[i].pinned) return true
                            return false
                        }

                        Text { text: "Fijados al principio"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs; font.weight: Font.Medium }

                        GridLayout {
                            width: parent.width
                            columns: 2
                            rowSpacing: 8
                            columnSpacing: 8
                            Repeater {
                                model: canvas.vaultFilesModel
                                delegate: Rectangle {
                                    visible: modelData.pinned
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: visible ? 62 : 0
                                    radius: 12
                                    color: modelData.active ? m3.secondaryContainer : m3.surfaceContainer
                                    border.color: modelData.active ? m3.primary : (modelData.isSplit ? m3.primary : m3.outlineVariant)
                                    border.width: modelData.active ? 1.5 : 1

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 9
                                        spacing: 3
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Text {
                                                text: modelData.name
                                                color: modelData.active ? m3.onSecondaryContainer : m3.onSurface
                                                font.pixelSize: root.uiFontSm
                                                font.weight: modelData.active ? Font.DemiBold : Font.Medium
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                            Text {
                                                text: "✕"
                                                color: m3.onSurfaceVariant
                                                font.pixelSize: root.uiFontXs
                                                MouseArea {
                                                    anchors.fill: parent; anchors.margins: -5
                                                    onClicked: canvas.toggleProjectPinned(modelData.path)
                                                }
                                            }
                                        }
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Text {
                                                text: modelData.category
                                                color: m3.onSurfaceVariant
                                                font.pixelSize: root.uiFontXs
                                                Layout.fillWidth: true
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                text: "⧉"
                                                color: modelData.isSplit ? m3.primary : m3.onSurfaceVariant
                                                font.pixelSize: root.uiFontSm
                                                MouseArea {
                                                    anchors.fill: parent; anchors.margins: -5
                                                    onClicked: canvas.openSplitVaultFile(modelData.path)
                                                }
                                            }
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent; z: -1
                                        onClicked: {
                                            canvas.openVaultFile(modelData.path)
                                            if (root.compactMode) root.showVaultPanel = false
                                        }
                                    }
                                }
                            }
                        }

                        Rectangle { width: parent.width; height: 1; color: m3.outlineVariant }
                    }

                    // Categorías virtuales (M3 Navigation Drawer Items)
                    Repeater {
                        model: ["Personajes", "Estudios", "Pruebas"]
                        delegate: Column {
                            id: catSection
                            width: parent.width
                            spacing: 6
                            readonly property string catName: modelData
                            visible: {
                                var list = canvas.vaultFilesModel
                                for (var i = 0; i < list.length; i++) {
                                    if (list[i].category === catName) return true
                                }
                                return false
                            }

                            Text { text: catSection.catName; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs; font.weight: Font.Medium }

                            Repeater {
                                model: canvas.vaultFilesModel
                                delegate: Rectangle {
                                    visible: modelData.category === catSection.catName
                                    width: catSection.width
                                    height: visible ? 52 : 0
                                    radius: 14
                                    color: modelData.active ? m3.secondaryContainer : m3.surfaceContainer
                                    border.color: modelData.active ? m3.primary : (modelData.isSplit ? m3.primary : "transparent")
                                    border.width: 1

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 10
                                        spacing: 8
                                        Column {
                                            Layout.fillWidth: true
                                            spacing: 2
                                            Text {
                                                width: parent.width
                                                text: modelData.name
                                                color: modelData.active ? m3.onSecondaryContainer : m3.onSurface
                                                font.pixelSize: root.uiFontSm
                                                font.weight: modelData.active ? Font.DemiBold : Font.Medium
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                width: parent.width
                                                text: modelData.active ? "Vista 1" : (modelData.isSplit ? "Vista 2" : (modelData.modified + " · " + modelData.sizeKB + " KB"))
                                                color: modelData.active ? m3.primary : (modelData.isSplit ? m3.primary : m3.onSurfaceVariant)
                                                font.pixelSize: root.uiFontXs
                                                elide: Text.ElideRight
                                            }
                                        }
                                        Text {
                                            text: "↑"
                                            color: m3.onSurfaceVariant
                                            font.pixelSize: root.uiFontSm
                                            MouseArea {
                                                anchors.fill: parent; anchors.margins: -5
                                                onClicked: canvas.moveProjectVirtualOrder(modelData.path, -1)
                                            }
                                        }
                                        Rectangle {
                                            width: 24; height: 24; radius: 8
                                            color: m3.surfaceContainerHigh
                                            Text { anchors.centerIn: parent; text: catSection.catName.charAt(0); color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                            MouseArea {
                                                anchors.fill: parent
                                                onClicked: canvas.cycleProjectCategory(modelData.path)
                                            }
                                        }
                                        Text {
                                            text: modelData.pinned ? "★" : "☆"
                                            color: modelData.pinned ? m3.primary : m3.onSurfaceVariant
                                            font.pixelSize: root.uiFontMd
                                            MouseArea {
                                                anchors.fill: parent; anchors.margins: -5
                                                onClicked: canvas.toggleProjectPinned(modelData.path)
                                            }
                                        }
                                        Text {
                                            text: "⧉"
                                            color: modelData.isSplit ? m3.primary : m3.onSurfaceVariant
                                            font.pixelSize: root.uiFontMd
                                            MouseArea {
                                                anchors.fill: parent; anchors.margins: -5
                                                onClicked: canvas.openSplitVaultFile(modelData.path)
                                            }
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent; z: -1
                                        onClicked: {
                                            canvas.openVaultFile(modelData.path)
                                            if (root.compactMode) root.showVaultPanel = false
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Text {
                        visible: canvas.vaultFilesModel.length === 0
                        width: parent.width
                        text: "Sin archivos .canvas aquí.\nPulsa + para crear uno."
                        color: m3.onSurfaceVariant
                        font.pixelSize: root.uiFontSm
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
    }

    // =========================================================================
    // ESTRUCTURA PRINCIPAL ADAPTATIVA MATERIAL DESIGN 3
    // =========================================================================
    RowLayout {
        anchors.fill: parent
        spacing: 0

        // 1A. DRAWER FIJO DE PROYECTOS (ESCRITORIO ANCHO)
        Rectangle {
            id: vaultExpandedPanel
            visible: !root.zenMode && !root.compactMode && root.showVaultPanel
            Layout.preferredWidth: 282
            Layout.fillHeight: true
            color: m3.surfaceContainerLow

            Rectangle { anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: m3.outlineVariant }

            Loader {
                anchors.fill: parent
                active: vaultExpandedPanel.visible
                sourceComponent: projectsPanelContent
            }
        }

        // 1B. RAIL DE NAVEGACIÓN COLAPSADO PARA PROYECTOS (ESCRITORIO)
        Rectangle {
            visible: !root.zenMode && !root.compactMode && !root.showVaultPanel
            Layout.preferredWidth: 38
            Layout.fillHeight: true
            color: m3.surfaceContainerLow
            Rectangle { anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: m3.outlineVariant }

            Item {
                anchors.centerIn: parent
                width: 24
                height: 150
                Text {
                    anchors.centerIn: parent
                    text: "◨  Proyectos"
                    color: m3.onSurfaceVariant
                    font.pixelSize: root.uiFontSm
                    font.weight: Font.Medium
                    rotation: -90
                }
            }
            MouseArea {
                anchors.fill: parent
                onClicked: root.showVaultPanel = true
            }
        }

        // 2. ZONA PRINCIPAL: BARRA DE PESTAÑAS + MÓDULOS ADAPTATIVOS
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // BARRA SUPERIOR M3 DE PESTAÑAS DE CAPAS + ACCIONES
            Rectangle {
                id: topTabsBar
                visible: !root.zenMode
                Layout.fillWidth: true
                Layout.preferredHeight: root.compactMode ? 96 : 48
                color: m3.surfaceContainerLowest
                z: 20

                Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: m3.outlineVariant; z: 0 }

                GridLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    anchors.topMargin: 6
                    anchors.bottomMargin: 0
                    columns: root.compactMode ? 1 : 2
                    rowSpacing: 4
                    columnSpacing: 10
                    z: 2

                    // TIRA DE PESTAÑAS DE CAPAS / HOJAS (M3 Primary Tabs adaptadas a hojas)
                    RowLayout {
                        Layout.row: root.compactMode ? 1 : 0
                        Layout.column: 0
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 6

                        Row {
                            visible: canvas.activeGroupId !== 0
                            spacing: 6
                            Layout.alignment: Qt.AlignVCenter
                            M3Button {
                                text: "Hojas"
                                variant: "text"
                                implicitHeight: root.uiBtnSmH
                                customTextColor: m3.primary
                                onClicked: canvas.exitGroupView()
                            }
                            Text { text: "›"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontSm; anchors.verticalCenter: parent.verticalCenter }
                            Text { text: canvas.activeGroupName; color: m3.onSurface; font.pixelSize: root.uiFontSm; font.weight: Font.DemiBold; anchors.verticalCenter: parent.verticalCenter }
                        }

                        Flickable {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            contentWidth: layerTabsRow.implicitWidth
                            contentHeight: height
                            clip: false
                            boundsBehavior: Flickable.StopAtBounds

                            Row {
                                id: layerTabsRow
                                height: parent.height
                                spacing: 2

                                Repeater {
                                    model: canvas.topLayerTabsModel
                                    delegate: Item {
                                        id: layerTabRoot
                                        width: Math.max(98, tabInnerRow.implicitWidth + 30)
                                        height: layerTabsRow.height
                                        property bool editingName: false
                                        readonly property bool isAct: Boolean(modelData.active)

                                        Rectangle {
                                            anchors.fill: parent
                                            topLeftRadius: 10
                                            topRightRadius: 10
                                            color: layerTabRoot.isAct ? m3.surfaceDim : (tabHoverMa.containsMouse ? m3.surfaceContainerLow : "transparent")
                                            border.color: layerTabRoot.isAct ? m3.outlineVariant : "transparent"
                                            border.width: layerTabRoot.isAct ? 1 : 0
                                        }

                                        // Indicador M3 superior en pestaña activa
                                        Rectangle {
                                            visible: layerTabRoot.isAct
                                            anchors.top: parent.top
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 12
                                            height: 3
                                            radius: 2
                                            color: m3.primary
                                        }

                                        // Fusión inferior con el espacio del lienzo
                                        Rectangle {
                                            visible: layerTabRoot.isAct
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.bottom: parent.bottom
                                            anchors.leftMargin: 1
                                            anchors.rightMargin: 1
                                            anchors.bottomMargin: -1
                                            height: 6
                                            color: m3.surfaceDim
                                        }

                                        Row {
                                            id: tabInnerRow
                                            anchors.centerIn: parent
                                            spacing: 7
                                            opacity: modelData.visible ? 1.0 : 0.48

                                            Image {
                                                visible: !modelData.isGroup
                                                width: 24; height: 16
                                                source: modelData.thumbUrl
                                                fillMode: Image.PreserveAspectCrop
                                                asynchronous: false
                                                anchors.verticalCenter: parent.verticalCenter
                                            }

                                            Text {
                                                visible: !layerTabRoot.editingName
                                                text: (modelData.clipping ? "↳ " : "") + (modelData.isGroup ? "📁 " : "") + modelData.name + (modelData.locked ? " 🔒" : "")
                                                color: layerTabRoot.isAct ? m3.onSurface : m3.onSurfaceVariant
                                                font.pixelSize: root.uiFontSm
                                                font.weight: layerTabRoot.isAct ? Font.DemiBold : Font.Medium
                                                maximumLineCount: 1
                                                anchors.verticalCenter: parent.verticalCenter
                                            }

                                            M3TextField {
                                                id: inlineTabRename
                                                visible: layerTabRoot.editingName
                                                text: modelData.name
                                                implicitWidth: 112
                                                implicitHeight: 28
                                                padding: 4
                                                onAccepted: {
                                                    canvas.renameLayer(modelData.id, text)
                                                    layerTabRoot.editingName = false
                                                }
                                                onActiveFocusChanged: {
                                                    if (!activeFocus && layerTabRoot.editingName) {
                                                        canvas.renameLayer(modelData.id, text)
                                                        layerTabRoot.editingName = false
                                                    }
                                                }
                                            }

                                            Text {
                                                visible: canvas.flipbookMode && !modelData.isGroup
                                                text: modelData.holdFrames + "f"
                                                color: m3.primary
                                                font.pixelSize: root.uiFontXs
                                                font.weight: Font.DemiBold
                                                anchors.verticalCenter: parent.verticalCenter
                                            }

                                            Text {
                                                text: modelData.visible ? "●" : "○"
                                                color: modelData.visible ? m3.primary : m3.onSurfaceVariant
                                                font.pixelSize: root.uiFontSm
                                                anchors.verticalCenter: parent.verticalCenter
                                                MouseArea {
                                                    anchors.fill: parent; anchors.margins: -6
                                                    onClicked: canvas.toggleLayerVisible(modelData.id)
                                                }
                                            }

                                            Text {
                                                visible: layerTabRoot.isAct && !modelData.isGroup
                                                text: "▾"
                                                color: m3.onSurfaceVariant
                                                font.pixelSize: root.uiFontSm
                                                anchors.verticalCenter: parent.verticalCenter
                                            }
                                        }

                                        MouseArea {
                                            id: tabHoverMa
                                            anchors.fill: parent; z: -1
                                            hoverEnabled: true
                                            onClicked: {
                                                if (modelData.isGroup) {
                                                    canvas.enterGroupOrSelectLayer(modelData.id)
                                                    layerOptionsPopup.close()
                                                } else if (layerTabRoot.isAct) {
                                                    if (layerOptionsPopup.opened && root.popoverLayerData && root.popoverLayerData.id === modelData.id) {
                                                        layerOptionsPopup.close()
                                                    } else {
                                                        root.openLayerOptionsFor(layerTabRoot, modelData)
                                                    }
                                                } else {
                                                    layerOptionsPopup.close()
                                                    canvas.selectLayer(modelData.id)
                                                }
                                            }
                                            onDoubleClicked: {
                                                layerTabRoot.editingName = true
                                                Qt.callLater(function() {
                                                    inlineTabRename.forceActiveFocus()
                                                    inlineTabRename.selectAll()
                                                })
                                            }
                                        }
                                    }
                                }

                                // Botón + pegado a la última pestaña
                                Item {
                                    width: 40; height: layerTabsRow.height
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: 28; height: 28; radius: 14
                                        color: addSheetMa.containsMouse ? m3.surfaceContainerHigh : "transparent"
                                    }
                                    Text {
                                        anchors.centerIn: parent
                                        text: "+"
                                        color: addSheetMa.containsMouse ? m3.onSurface : m3.onSurfaceVariant
                                        font.pixelSize: 18
                                        font.weight: Font.Medium
                                    }
                                    MouseArea {
                                        id: addSheetMa
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: canvas.addLayer()
                                    }
                                }
                            }
                        }
                    }

                    // BARRA DE ACCIONES M3
                    Flickable {
                        Layout.row: 0
                        Layout.column: root.compactMode ? 0 : 1
                        Layout.fillWidth: root.compactMode
                        Layout.preferredWidth: root.compactMode ? -1 : Math.min(topActionsRow.implicitWidth, root.width * 0.54)
                        Layout.preferredHeight: root.compactMode ? 42 : 36
                        Layout.alignment: Qt.AlignVCenter
                        contentWidth: topActionsRow.implicitWidth
                        contentHeight: height
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds

                        Row {
                            id: topActionsRow
                            height: parent.height
                            spacing: 6

                            M3Button {
                                visible: root.compactMode
                                text: "Proyectos"
                                active: root.showVaultPanel
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: root.showVaultPanel = !root.showVaultPanel
                            }

                            M3Button {
                                visible: root.compactMode
                                text: root.showToolsDock ? "Estudio ▾" : "Estudio ▸"
                                active: root.showToolsDock
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: root.showToolsDock = !root.showToolsDock
                            }

                            M3Button {
                                text: "↶"; enabled: canvas.canUndo
                                implicitWidth: root.uiBtnSmH; implicitHeight: root.uiBtnSmH
                                fontSizePx: root.uiFontMd
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: canvas.undo()
                            }
                            M3Button {
                                text: "↷"; enabled: canvas.canRedo
                                implicitWidth: root.uiBtnSmH; implicitHeight: root.uiBtnSmH
                                fontSizePx: root.uiFontMd
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: canvas.redo()
                            }

                            M3Button {
                                text: canvas.flipbookMode ? "Flipbook: ON" : "Flipbook"
                                active: canvas.flipbookMode
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: canvas.toggleFlipbookMode()
                            }

                            M3Button {
                                visible: canvas.flipbookMode
                                text: canvas.flipbookPlaying ? "Pausa" : "Play"
                                variant: "filled"
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: canvas.toggleFlipbookPlay()
                            }
                            M3Button {
                                visible: canvas.flipbookMode
                                text: "Cebolla"
                                active: canvas.onionSkin
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: canvas.toggleOnionSkin()
                            }
                            M3Button {
                                visible: canvas.flipbookMode
                                text: canvas.flipbookFps + " fps"
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: canvas.cycleFlipbookFps()
                            }

                            M3Button {
                                text: "Árbol"
                                active: root.showLayerTreeDrawer
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: root.showLayerTreeDrawer = !root.showLayerTreeDrawer
                            }

                            M3Button {
                                text: "⧉"
                                active: canvas.isSplitOpen
                                implicitWidth: root.uiBtnSmH; implicitHeight: root.uiBtnSmH
                                fontSizePx: root.uiFontMd
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: canvas.toggleSplitDuplicate()
                            }

                            M3Button {
                                text: m3.name
                                variant: "outlined"
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: root.themeIndex = (root.themeIndex + 1) % root.themes.length
                            }

                            M3Button {
                                text: "Zen"
                                variant: "outlined"
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: root.zenMode = true
                            }

                            M3Button {
                                text: root.compactMode ? "Buscar" : "Ctrl+K"
                                variant: "filled"
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: root.openCommandPalette()
                            }
                        }
                    }
                }
            }

            // ÁREA ADAPTATIVA DE TRABAJO: HORIZONTAL (ESCRITORIO) O VERTICAL (PANTALLA ESTRECHA)
            GridLayout {
                id: workspaceGrid
                Layout.fillWidth: true
                Layout.fillHeight: true
                columns: root.compactMode ? 1 : 4
                rowSpacing: 0
                columnSpacing: 0

                // -------------------------------------------------------------
                // MÓDULO ESTUDIO (COLAPSABLE IZQUIERDA EN ESCRITORIO / ABAJO EN VERTICAL)
                // -------------------------------------------------------------
                Item {
                    id: artistDockContainer
                    visible: !root.zenMode
                    Layout.row: root.compactMode ? 3 : 0
                    Layout.column: 0
                    Layout.fillWidth: root.compactMode
                    Layout.fillHeight: !root.compactMode
                    Layout.preferredWidth: root.compactMode ? -1 : (root.showToolsDock ? 306 : 38)
                    Layout.preferredHeight: root.compactMode ? (root.showToolsDock ? Math.min(368, Math.round(root.height * 0.40)) : 44) : -1

                    // ESTUDIO EXPANDIDO (M3 Navigation/Side Sheet)
                    Rectangle {
                        id: artistDockExpanded
                        anchors.fill: parent
                        visible: root.showToolsDock
                        color: m3.surfaceContainerLow

                        Rectangle {
                            visible: !root.compactMode
                            anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: m3.outlineVariant
                        }
                        Rectangle {
                            visible: root.compactMode
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: m3.outlineVariant
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 0

                            // Cabecera del Estudio (+ segmented tabs M3 en modo vertical)
                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: root.compactMode ? 50 : 44
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 14
                                    anchors.rightMargin: 10
                                    spacing: 8

                                    Text {
                                        visible: !root.compactMode
                                        text: "Estudio"
                                        color: m3.onSurface
                                        font.pixelSize: root.uiFontMd
                                        font.weight: Font.DemiBold
                                        Layout.fillWidth: true
                                    }

                                    // Segmented Button / Tabs M3 en modo vertical
                                    RowLayout {
                                        visible: root.compactMode
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Repeater {
                                            model: [
                                                { label: "Color", idx: 0 },
                                                { label: "Godet", idx: 1 },
                                                { label: "Pincel", idx: 2 },
                                                { label: "Papel", idx: 3 }
                                            ]
                                            delegate: M3Button {
                                                Layout.fillWidth: true
                                                implicitHeight: 34
                                                text: modelData.label
                                                active: root.compactStudioTab === modelData.idx
                                                radiusPx: 17
                                                onClicked: root.compactStudioTab = modelData.idx
                                            }
                                        }
                                    }

                                    M3Button {
                                        text: root.compactMode ? "▾" : "◧"
                                        variant: "text"
                                        implicitWidth: 32; implicitHeight: 30
                                        fontSizePx: root.uiFontMd
                                        onClicked: root.showToolsDock = false
                                    }
                                }
                                Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: m3.outlineVariant }
                            }

                            ScrollView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.margins: 12
                                clip: true
                                ScrollBar.vertical: M3ScrollBar {}
                                ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AlwaysOff }

                                Column {
                                    width: Math.max(220, artistDockExpanded.width - 28)
                                    spacing: 12

                                    // 1. PINTURA Y PIGMENTO (M3 Card)
                                    Rectangle {
                                        visible: !root.compactMode || root.compactStudioTab === 0
                                        width: parent.width
                                        height: sec1Col.implicitHeight
                                        radius: 14
                                        color: m3.surfaceContainer
                                        border.color: m3.outlineVariant

                                        Column {
                                            id: sec1Col
                                            width: parent.width

                                            Rectangle {
                                                visible: !root.compactMode
                                                width: parent.width; height: 40; radius: 14
                                                color: "transparent"
                                                RowLayout {
                                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 10
                                                    Text { text: (root.secColorOpen ? "▾ " : "▸ ") + "Pintura y Pigmento"; color: m3.onSurface; font.pixelSize: root.uiFontSm; font.weight: Font.DemiBold; Layout.fillWidth: true }
                                                    M3Button {
                                                        text: canvas.eyedropperMode ? "Gotero: ON" : "Gotero (I)"
                                                        active: canvas.eyedropperMode
                                                        implicitHeight: 28
                                                        onClicked: canvas.setEyedropperMode(!canvas.eyedropperMode)
                                                    }
                                                }
                                                MouseArea { anchors.fill: parent; z: -1; onClicked: root.secColorOpen = !root.secColorOpen }
                                            }

                                            Column {
                                                visible: root.compactMode ? (root.compactStudioTab === 0) : root.secColorOpen
                                                width: parent.width
                                                padding: 12
                                                topPadding: root.compactMode ? 12 : 4
                                                spacing: 12

                                                RowLayout {
                                                    width: parent.width - 24
                                                    spacing: 12

                                                    // Anillo HSV + Cuadro SV
                                                    Item {
                                                        width: 130; height: 130
                                                        Layout.alignment: Qt.AlignTop
                                                        Canvas {
                                                            id: hueRingCanvas
                                                            anchors.fill: parent
                                                            onPaint: {
                                                                var ctx = getContext("2d")
                                                                ctx.clearRect(0, 0, width, height)
                                                                var cx = width * 0.5, cy = height * 0.5
                                                                var rOut = width * 0.48, rIn = width * 0.36
                                                                for (var a = 0; a < 360; a += 2) {
                                                                    ctx.beginPath()
                                                                    var a0 = (a - 1) * Math.PI / 180, a1 = (a + 2) * Math.PI / 180
                                                                    ctx.arc(cx, cy, rOut, a0, a1)
                                                                    ctx.arc(cx, cy, rIn, a1, a0, true)
                                                                    ctx.closePath()
                                                                    ctx.fillStyle = "hsl(" + a + ", 90%, 50%)"
                                                                    ctx.fill()
                                                                }
                                                            }
                                                        }
                                                        MouseArea {
                                                            anchors.fill: parent
                                                            function updateHue(mx, my) {
                                                                var dx = mx - width * 0.5, dy = my - height * 0.5
                                                                if (Math.hypot(dx, dy) >= width * 0.33) {
                                                                    var deg = Math.atan2(dy, dx) * 180 / Math.PI
                                                                    if (deg < 0) deg += 360
                                                                    root.currentHueDeg = deg
                                                                    canvas.setBrushColorHsv(deg, root.currentSat, root.currentVal)
                                                                }
                                                            }
                                                            onPressed: function(mouse) { updateHue(mouse.x, mouse.y) }
                                                            onPositionChanged: function(mouse) { if (pressed) updateHue(mouse.x, mouse.y) }
                                                        }

                                                        Item {
                                                            anchors.centerIn: parent
                                                            width: 70; height: 70
                                                            Canvas {
                                                                id: svCanvas
                                                                anchors.fill: parent
                                                                onPaint: {
                                                                    var ctx = getContext("2d")
                                                                    ctx.clearRect(0, 0, width, height)
                                                                    var gradH = ctx.createLinearGradient(0, 0, width, 0)
                                                                    gradH.addColorStop(0, "#FFFFFF")
                                                                    gradH.addColorStop(1, "hsl(" + Math.round(root.currentHueDeg) + ", 100%, 50%)")
                                                                    ctx.fillStyle = gradH
                                                                    ctx.fillRect(0, 0, width, height)

                                                                    var gradV = ctx.createLinearGradient(0, 0, 0, height)
                                                                    gradV.addColorStop(0, "rgba(0,0,0,0)")
                                                                    gradV.addColorStop(1, "rgba(0,0,0,1)")
                                                                    ctx.fillStyle = gradV
                                                                    ctx.fillRect(0, 0, width, height)
                                                                }
                                                            }
                                                            Rectangle {
                                                                width: 11; height: 11; radius: 6
                                                                color: "transparent"
                                                                border.color: root.currentVal < 0.5 ? "#FFFFFF" : "#000000"
                                                                border.width: 2
                                                                x: Math.max(0, Math.min(parent.width - 11, root.currentSat * parent.width - 5))
                                                                y: Math.max(0, Math.min(parent.height - 11, (1.0 - root.currentVal) * parent.height - 5))
                                                            }
                                                            MouseArea {
                                                                anchors.fill: parent
                                                                function updateSV(mx, my) {
                                                                    root.currentSat = Math.max(0, Math.min(1, mx / width))
                                                                    root.currentVal = 1.0 - Math.max(0, Math.min(1, my / height))
                                                                    canvas.setBrushColorHsv(root.currentHueDeg, root.currentSat, root.currentVal)
                                                                }
                                                                onPressed: function(mouse) { updateSV(mouse.x, mouse.y) }
                                                                onPositionChanged: function(mouse) { if (pressed) updateSV(mouse.x, mouse.y) }
                                                            }
                                                        }
                                                    }

                                                    // Opacidad, Flujo y Gotero
                                                    ColumnLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 6
                                                        RowLayout {
                                                            Layout.fillWidth: true
                                                            spacing: 6
                                                            Rectangle {
                                                                Layout.fillWidth: true; height: 32; radius: 10
                                                                color: canvas.brushColor
                                                                border.color: m3.outlineVariant
                                                                Text {
                                                                    anchors.centerIn: parent
                                                                    text: canvas.brushColor.toString().toUpperCase()
                                                                    color: root.currentVal < 0.55 ? "#FFFFFF" : "#111827"
                                                                    font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold
                                                                }
                                                            }
                                                            M3Button {
                                                                visible: root.compactMode
                                                                text: canvas.eyedropperMode ? "Gotero: ON" : "Gotero"
                                                                active: canvas.eyedropperMode
                                                                implicitHeight: 32
                                                                onClicked: canvas.setEyedropperMode(!canvas.eyedropperMode)
                                                            }
                                                        }
                                                        RowLayout {
                                                            Layout.fillWidth: true
                                                            Text { text: "Opacidad"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                            Item { Layout.fillWidth: true }
                                                            Text { text: Math.round(canvas.brushOpacity * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                        }
                                                        M3Slider { Layout.fillWidth: true; from: 0.01; to: 1.0; value: canvas.brushOpacity; onMoved: canvas.setBrushOpacity(value) }
                                                        RowLayout {
                                                            Layout.fillWidth: true
                                                            Text { text: "Flujo"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                            Item { Layout.fillWidth: true }
                                                            Text { text: Math.round(canvas.brushFlow * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                        }
                                                        M3Slider { Layout.fillWidth: true; from: 0.01; to: 1.0; value: canvas.brushFlow; onMoved: canvas.setBrushFlow(value) }
                                                    }
                                                }

                                                // Historial de pigmentos usados
                                                Flow {
                                                    width: parent.width - 24
                                                    spacing: 7
                                                    Repeater {
                                                        model: canvas.colorHistory
                                                        delegate: Rectangle {
                                                            width: root.compactMode ? 42 : 36; height: root.compactMode ? 26 : 22; radius: 8
                                                            color: modelData
                                                            border.color: (canvas.brushColor.toString().toLowerCase() === modelData.toLowerCase()) ? m3.primary : m3.outlineVariant
                                                            border.width: (canvas.brushColor.toString().toLowerCase() === modelData.toLowerCase()) ? 2 : 1
                                                            MouseArea { anchors.fill: parent; onClicked: canvas.setBrushColorHex(modelData) }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    // 2. GODET DE MEZCLA REAL (M3 Card)
                                    Rectangle {
                                        visible: !root.compactMode || root.compactStudioTab === 1
                                        width: parent.width
                                        height: sec2Col.implicitHeight
                                        radius: 14
                                        color: m3.surfaceContainer
                                        border.color: m3.outlineVariant

                                        Column {
                                            id: sec2Col
                                            width: parent.width

                                            Rectangle {
                                                visible: !root.compactMode
                                                width: parent.width; height: 40; radius: 14
                                                color: "transparent"
                                                RowLayout {
                                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                                    Text { text: (root.secGodetOpen ? "▾ " : "▸ ") + "Godet de Mezcla"; color: m3.onSurface; font.pixelSize: root.uiFontSm; font.weight: Font.DemiBold; Layout.fillWidth: true }
                                                    Text {
                                                        text: "Limpiar"
                                                        color: m3.primary
                                                        font.pixelSize: root.uiFontXs
                                                        font.weight: Font.Medium
                                                        MouseArea { anchors.fill: parent; anchors.margins: -5; onClicked: mixingPad.resetPalettePool() }
                                                    }
                                                }
                                                MouseArea { anchors.fill: parent; z: -1; onClicked: root.secGodetOpen = !root.secGodetOpen }
                                            }

                                            Column {
                                                visible: root.compactMode ? (root.compactStudioTab === 1) : root.secGodetOpen
                                                width: parent.width
                                                padding: 12
                                                topPadding: root.compactMode ? 12 : 4
                                                spacing: 10

                                                Rectangle {
                                                    width: parent.width - 24
                                                    height: root.compactMode ? 118 : 98
                                                    radius: 10
                                                    color: "#2A2D36"
                                                    border.color: m3.outlineVariant
                                                    clip: true
                                                    MixingPadItem {
                                                        id: mixingPad
                                                        anchors.fill: parent
                                                        activeColor: canvas.brushColor
                                                        onColorPicked: function(c) {
                                                            canvas.setBrushColorRgb(Math.round(c.r * 255), Math.round(c.g * 255), Math.round(c.b * 255))
                                                            canvas.recordColorInHistory(c)
                                                        }
                                                    }
                                                }

                                                RowLayout {
                                                    width: parent.width - 24
                                                    spacing: 8
                                                    M3Button {
                                                        Layout.fillWidth: true
                                                        text: mixingPad.pickMode ? "Tomando..." : "Tomar mezcla"
                                                        active: mixingPad.pickMode
                                                        onClicked: mixingPad.pickMode = !mixingPad.pickMode
                                                    }
                                                    M3Button {
                                                        text: "+ Color"
                                                        variant: "tonal"
                                                        onClicked: mixingPad.depositActiveColor()
                                                    }
                                                    M3Button {
                                                        visible: root.compactMode
                                                        text: "Limpiar"
                                                        variant: "outlined"
                                                        onClicked: mixingPad.resetPalettePool()
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    // 3. HERRAMIENTA (PINCEL + IMPORTACIÓN .MYB / .GBR)
                                    Rectangle {
                                        visible: !root.compactMode || root.compactStudioTab === 2
                                        width: parent.width
                                        height: sec3Col.implicitHeight
                                        radius: 14
                                        color: m3.surfaceContainer
                                        border.color: m3.outlineVariant

                                        Column {
                                            id: sec3Col
                                            width: parent.width

                                            Rectangle {
                                                visible: !root.compactMode
                                                width: parent.width; height: 40; radius: 14
                                                color: "transparent"
                                                RowLayout {
                                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                                    Text { text: (root.secBrushOpen ? "▾ " : "▸ ") + "Herramienta (Pincel)"; color: m3.onSurface; font.pixelSize: root.uiFontSm; font.weight: Font.DemiBold; Layout.fillWidth: true }
                                                }
                                                MouseArea { anchors.fill: parent; onClicked: root.secBrushOpen = !root.secBrushOpen }
                                            }

                                            Column {
                                                visible: root.compactMode ? (root.compactStudioTab === 2) : root.secBrushOpen
                                                width: parent.width
                                                padding: 12
                                                topPadding: root.compactMode ? 12 : 4
                                                spacing: 10

                                                Column {
                                                    width: parent.width - 24
                                                    spacing: 8
                                                    Repeater {
                                                        model: canvas.brushGroupsModel
                                                        delegate: Column {
                                                            id: brushGroupSection
                                                            width: parent.width
                                                            spacing: 6
                                                            readonly property string gName: modelData.name || "Usuario"
                                                            readonly property bool gOpen: root.isBrushGroupOpen(gName)

                                                            Rectangle {
                                                                width: parent.width
                                                                height: 28
                                                                radius: 9
                                                                color: m3.surfaceContainerHigh

                                                                RowLayout {
                                                                    anchors.fill: parent
                                                                    anchors.leftMargin: 10
                                                                    anchors.rightMargin: 10
                                                                    spacing: 6
                                                                    Text {
                                                                        text: brushGroupSection.gOpen ? "▾" : "▸"
                                                                        color: m3.primary
                                                                        font.pixelSize: root.uiFontXs
                                                                        font.weight: Font.Bold
                                                                    }
                                                                    Text {
                                                                        text: brushGroupSection.gName
                                                                        color: m3.onSurface
                                                                        font.pixelSize: root.uiFontXs
                                                                        font.weight: Font.DemiBold
                                                                        elide: Text.ElideRight
                                                                        Layout.fillWidth: true
                                                                    }
                                                                    Text {
                                                                        text: String(modelData.count)
                                                                        color: m3.onSurfaceVariant
                                                                        font.pixelSize: root.uiFontXs
                                                                    }
                                                                }
                                                                MouseArea {
                                                                    anchors.fill: parent
                                                                    onClicked: root.toggleBrushGroup(brushGroupSection.gName)
                                                                }
                                                            }

                                                            GridLayout {
                                                                visible: brushGroupSection.gOpen
                                                                width: parent.width
                                                                columns: (root.compactMode && artistDockExpanded.width > 540) ? 3 : 2
                                                                rowSpacing: 6
                                                                columnSpacing: 6
                                                                Repeater {
                                                                    model: root.brushesInGroup(brushGroupSection.gName)
                                                                    delegate: Rectangle {
                                                                        Layout.fillWidth: true
                                                                        implicitHeight: root.uiBtnH
                                                                        radius: 10
                                                                        readonly property bool isActive: !canvas.eraserMode && canvas.activePresetIndex === modelData.index
                                                                        color: isActive ? m3.primary : m3.secondaryContainer
                                                                        border.color: isActive ? m3.primary : "transparent"
                                                                        border.width: 1

                                                                        RowLayout {
                                                                            anchors.fill: parent
                                                                            anchors.leftMargin: 10
                                                                            anchors.rightMargin: 6
                                                                            spacing: 4
                                                                            Text {
                                                                                text: modelData.name
                                                                                color: isActive ? m3.onPrimary : m3.onSecondaryContainer
                                                                                font.pixelSize: root.uiFontXs
                                                                                font.weight: isActive ? Font.DemiBold : Font.Medium
                                                                                elide: Text.ElideRight
                                                                                Layout.fillWidth: true
                                                                            }
                                                                            Rectangle {
                                                                                visible: canvas.presetsModel.length > 1
                                                                                implicitWidth: 20
                                                                                implicitHeight: 20
                                                                                radius: 10
                                                                                color: delBrushMa.containsMouse
                                                                                       ? m3.errorContainer
                                                                                       : "transparent"
                                                                                Text {
                                                                                    anchors.centerIn: parent
                                                                                    text: "✕"
                                                                                    font.pixelSize: 10
                                                                                    color: delBrushMa.containsMouse
                                                                                           ? m3.onErrorContainer
                                                                                           : (isActive ? m3.onPrimary : m3.onSurfaceVariant)
                                                                                }
                                                                                MouseArea {
                                                                                    id: delBrushMa
                                                                                    anchors.fill: parent
                                                                                    hoverEnabled: true
                                                                                    onClicked: {
                                                                                        root.pendingDeleteBrushIndex = modelData.index
                                                                                        root.pendingDeleteBrushName = modelData.name
                                                                                    }
                                                                                }
                                                                            }
                                                                        }

                                                                        MouseArea {
                                                                            anchors.fill: parent
                                                                            z: -1
                                                                            onClicked: {
                                                                                root.pendingDeleteBrushIndex = -1
                                                                                canvas.selectPreset(modelData.index)
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }

                                                Rectangle {
                                                    visible: root.pendingDeleteBrushIndex >= 0
                                                    width: parent.width - 24
                                                    implicitHeight: delConfirmRow.implicitHeight + 12
                                                    radius: 10
                                                    color: m3.errorContainer
                                                    RowLayout {
                                                        id: delConfirmRow
                                                        anchors.fill: parent
                                                        anchors.margins: 6
                                                        spacing: 6
                                                        Text {
                                                            text: "¿Eliminar «" + root.pendingDeleteBrushName + "»?"
                                                            color: m3.onErrorContainer
                                                            font.pixelSize: root.uiFontXs
                                                            elide: Text.ElideRight
                                                            Layout.fillWidth: true
                                                        }
                                                        M3Button {
                                                            text: "No"
                                                            variant: "text"
                                                            implicitHeight: 26
                                                            onClicked: root.pendingDeleteBrushIndex = -1
                                                        }
                                                        M3Button {
                                                            text: "Eliminar"
                                                            variant: "danger"
                                                            implicitHeight: 26
                                                            onClicked: {
                                                                canvas.deleteBrush(root.pendingDeleteBrushIndex)
                                                                root.pendingDeleteBrushIndex = -1
                                                            }
                                                        }
                                                    }
                                                }

                                                RowLayout {
                                                    width: parent.width - 24
                                                    spacing: 6
                                                    M3Button {
                                                        Layout.fillWidth: true
                                                        text: canvas.eraserMode ? "Borrador ON (E)" : "Borrador (E)"
                                                        variant: canvas.eraserMode ? "danger" : "outlined"
                                                        boldText: canvas.eraserMode
                                                        onClicked: canvas.setEraserMode(!canvas.eraserMode)
                                                    }
                                                    M3Button {
                                                        text: "+ Importar"
                                                        variant: "tonal"
                                                        onClicked: {
                                                            root.importTargetGroupChoice = ""
                                                            importCustomGroupField.text = ""
                                                            importBrushTargetPopup.open()
                                                        }
                                                    }
                                                    M3Button {
                                                        text: "Ajustes"
                                                        variant: "filled"
                                                        onClicked: brushEditorPopup.open()
                                                    }
                                                    M3Button {
                                                        text: "Info"
                                                        variant: "outlined"
                                                        onClicked: canvas.showActiveBrushReport()
                                                    }
                                                }

                                                RowLayout {
                                                    width: parent.width - 24
                                                    Text { text: "Tamaño"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                    Item { Layout.fillWidth: true }
                                                    Text { text: Math.round(canvas.brushSizePx) + " px"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                }
                                                M3Slider { width: parent.width - 24; from: 1; to: 1000; value: canvas.brushSizePx; onMoved: canvas.setBrushSize(value) }

                                                RowLayout {
                                                    width: parent.width - 24
                                                    Text { text: "Dureza"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                    Item { Layout.fillWidth: true }
                                                    Text { text: Math.round(canvas.brushHardness * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                }
                                                M3Slider { width: parent.width - 24; from: 0.0; to: 1.0; value: canvas.brushHardness; onMoved: canvas.setBrushHardness(value) }
                                            }
                                        }
                                    }

                                    // 4. PAPEL / SUPERFICIE FÍSICA ANCLADA (M3 Card)
                                    Rectangle {
                                        visible: !root.compactMode || root.compactStudioTab === 3
                                        width: parent.width
                                        height: sec4Col.implicitHeight
                                        radius: 14
                                        color: m3.surfaceContainer
                                        border.color: m3.outlineVariant

                                        Column {
                                            id: sec4Col
                                            width: parent.width
                                            property bool seamlessImport: true

                                            Rectangle {
                                                visible: !root.compactMode
                                                width: parent.width; height: 40; radius: 14
                                                color: "transparent"
                                                RowLayout {
                                                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                                                    Text { text: (root.secSurfaceOpen ? "▾ " : "▸ ") + "Papel / Superficie"; color: m3.onSurface; font.pixelSize: root.uiFontSm; font.weight: Font.DemiBold; Layout.fillWidth: true }
                                                    Text {
                                                        text: canvas.physicalSupportLocked ? "🔒 Físico fijo" : "Editable"
                                                        color: canvas.physicalSupportLocked ? m3.tertiary : m3.onSurfaceVariant
                                                        font.pixelSize: 10
                                                        font.weight: Font.DemiBold
                                                    }
                                                }
                                                MouseArea { anchors.fill: parent; onClicked: root.secSurfaceOpen = !root.secSurfaceOpen }
                                            }

                                            Column {
                                                visible: root.compactMode ? (root.compactStudioTab === 3) : root.secSurfaceOpen
                                                width: parent.width
                                                padding: 12
                                                topPadding: root.compactMode ? 12 : 4
                                                spacing: 10

                                                Rectangle {
                                                    width: parent.width - 24
                                                    radius: 10
                                                    color: canvas.physicalSupportLocked ? m3.surfaceContainerHigh : m3.secondaryContainer
                                                    border.color: m3.outlineVariant
                                                    implicitHeight: lockBannerTxt.implicitHeight + 12
                                                    Text {
                                                        id: lockBannerTxt
                                                        anchors.fill: parent
                                                        anchors.margins: 6
                                                        wrapMode: Text.WordWrap
                                                        font.pixelSize: 11
                                                        color: m3.onSurface
                                                        text: canvas.physicalSupportLocked
                                                            ? "Soporte físico global bloqueado (ya hay trazos). Crear o duplicar capas no lo desbloquea. Usa la sección inferior para cambiar solo el aspecto visual."
                                                            : "Soporte físico global editable mientras el lienzo esté vacío."
                                                    }
                                                }

                                                Text { text: "Soporte físico global"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }

                                                GridLayout {
                                                    width: parent.width - 24
                                                    enabled: !canvas.physicalSupportLocked
                                                    opacity: enabled ? 1.0 : 0.48
                                                    columns: (root.compactMode && artistDockExpanded.width > 540) ? 3 : 2
                                                    rowSpacing: 8
                                                    columnSpacing: 8
                                                    Repeater {
                                                        model: [
                                                            { label: "Liso", sType: 0 },
                                                            { label: "Bristol Fino", sType: 1 },
                                                            { label: "Acuarela", sType: 2 },
                                                            { label: "Lienzo Lino", sType: 3 },
                                                            { label: "Carboncillo", sType: 4 },
                                                            { label: "Rugoso", sType: 5 }
                                                        ]
                                                        delegate: M3Button {
                                                            Layout.fillWidth: true
                                                            implicitHeight: root.uiBtnSmH
                                                            radiusPx: 10
                                                            text: modelData.label
                                                            active: canvas.paperSurfaceType === modelData.sType
                                                            variant: active ? "filled" : "tonal"
                                                            onClicked: canvas.setPaperSurface(modelData.sType)
                                                        }
                                                    }
                                                }

                                                RowLayout {
                                                    width: parent.width - 24
                                                    spacing: 6
                                                    enabled: !canvas.physicalSupportLocked
                                                    opacity: enabled ? 1.0 : 0.48
                                                    M3Button {
                                                        Layout.fillWidth: true
                                                        implicitHeight: root.uiBtnSmH
                                                        radiusPx: 10
                                                        text: canvas.customSurfaceName.length > 0 ? ("Img: " + canvas.customSurfaceName) : "Importar textura..."
                                                        active: canvas.paperSurfaceType === 6
                                                        variant: active ? "filled" : "outlined"
                                                        onClicked: canvas.importCustomPaperImageWithDialog(sec4Col.seamlessImport)
                                                    }
                                                    M3Button {
                                                        visible: canvas.customSurfaceName.length > 0
                                                        implicitHeight: root.uiBtnSmH
                                                        radiusPx: 10
                                                        text: "Quitar"
                                                        variant: "text"
                                                        onClicked: canvas.clearCustomPaperTexture()
                                                    }
                                                }

                                                RowLayout {
                                                    width: parent.width - 24
                                                    enabled: !canvas.physicalSupportLocked
                                                    opacity: enabled ? 1.0 : 0.48
                                                    Text { text: "Hacer repetible (seamless)"; color: m3.onSurfaceVariant; font.pixelSize: 11; Layout.fillWidth: true }
                                                    M3Switch {
                                                        checked: sec4Col.seamlessImport
                                                        onToggled: sec4Col.seamlessImport = checked
                                                    }
                                                }

                                                Text {
                                                    visible: canvas.paperSurfaceType === 6 && canvas.customSurfaceApproximated
                                                    width: parent.width - 24
                                                    wrapMode: Text.WordWrap
                                                    color: m3.tertiary
                                                    font.pixelSize: 10
                                                    text: "Nota: imagen RGB convertida a mapa aproximado de grano por luminancia."
                                                }

                                                Column {
                                                    width: parent.width - 24
                                                    spacing: 6
                                                    enabled: !canvas.physicalSupportLocked
                                                    opacity: enabled ? 1.0 : 0.48

                                                    RowLayout {
                                                        width: parent.width
                                                        Text { text: "Escala física"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                        Item { Layout.fillWidth: true }
                                                        Text { text: canvas.paperGrainScale.toFixed(1) + "×"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                    }
                                                    M3Slider { width: parent.width; from: 0.5; to: 3.0; stepSize: 0.1; value: canvas.paperGrainScale; onMoved: canvas.setPaperGrainScale(value) }

                                                    RowLayout {
                                                        width: parent.width
                                                        Text { text: "Relieve físico"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                        Item { Layout.fillWidth: true }
                                                        Text { text: Math.round(canvas.paperGrainStrength * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                    }
                                                    M3Slider { width: parent.width; from: 0.0; to: 1.0; value: canvas.paperGrainStrength; onMoved: canvas.setPaperGrainStrength(value) }

                                                    RowLayout {
                                                        width: parent.width
                                                        Text { text: "Contraste físico"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                        Item { Layout.fillWidth: true }
                                                        Text { text: Math.round(canvas.paperContrast * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                    }
                                                    M3Slider { width: parent.width; from: 0.4; to: 2.2; stepSize: 0.05; value: canvas.paperContrast; onMoved: canvas.setPaperContrast(value) }

                                                    RowLayout {
                                                        width: parent.width
                                                        Text { text: "Neutro físico"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                        Item { Layout.fillWidth: true }
                                                        Text { text: (canvas.paperBrightness >= 0 ? "+" : "") + Math.round(canvas.paperBrightness * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                    }
                                                    M3Slider { width: parent.width; from: -0.4; to: 0.4; stepSize: 0.02; value: canvas.paperBrightness; onMoved: canvas.setPaperBrightness(value) }
                                                }

                                                Rectangle { width: parent.width - 24; height: 1; color: m3.outlineVariant }

                                                RowLayout {
                                                    width: parent.width - 24
                                                    Text { text: "Apariencia visual del papel"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold; Layout.fillWidth: true }
                                                    M3Switch {
                                                        checked: canvas.paperVisualEnabled
                                                        onToggled: canvas.setVisualPaperEnabled(checked)
                                                    }
                                                }

                                                Flow {
                                                    width: parent.width - 24
                                                    spacing: 6
                                                    enabled: canvas.paperVisualEnabled
                                                    opacity: enabled ? 1.0 : 0.48
                                                    Repeater {
                                                        model: [
                                                            { label: "Igual al físico", key: "SameAsPhysical" },
                                                            { label: "Liso", key: "None" },
                                                            { label: "Bristol", key: "FineBristol" },
                                                            { label: "Acuarela", key: "ColdPressWatercolor" },
                                                            { label: "Lino", key: "LinenCanvas" },
                                                            { label: "Carboncillo", key: "CharcoalLaid" },
                                                            { label: "Rugoso", key: "RoughPaper" }
                                                        ]
                                                        delegate: M3Button {
                                                            implicitHeight: 28
                                                            radiusPx: 14
                                                            text: modelData.label
                                                            active: canvas.paperVisualSurfaceKey === modelData.key
                                                            variant: active ? "filled" : "tonal"
                                                            onClicked: canvas.setVisualPaperSurfaceKey(modelData.key)
                                                        }
                                                    }
                                                }

                                                Column {
                                                    width: parent.width - 24
                                                    spacing: 6
                                                    enabled: canvas.paperVisualEnabled
                                                    opacity: enabled ? 1.0 : 0.48

                                                    RowLayout {
                                                        width: parent.width
                                                        Text { text: "Intensidad visual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                        Item { Layout.fillWidth: true }
                                                        Text { text: Math.round(canvas.paperVisualStrength * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                    }
                                                    M3Slider { width: parent.width; from: 0.0; to: 0.45; stepSize: 0.01; value: canvas.paperVisualStrength; onMoved: canvas.setVisualPaperStrength(value) }

                                                    RowLayout {
                                                        width: parent.width
                                                        Text { text: "Escala visual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                        Item { Layout.fillWidth: true }
                                                        Text { text: canvas.paperVisualScale.toFixed(1) + "×"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                    }
                                                    M3Slider { width: parent.width; from: 0.5; to: 3.0; stepSize: 0.1; value: canvas.paperVisualScale; onMoved: canvas.setVisualPaperScale(value) }

                                                    RowLayout {
                                                        width: parent.width
                                                        Text { text: "Contraste visual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                        Item { Layout.fillWidth: true }
                                                        Text { text: Math.round(canvas.paperVisualContrast * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                    }
                                                    M3Slider { width: parent.width; from: 0.4; to: 2.2; stepSize: 0.05; value: canvas.paperVisualContrast; onMoved: canvas.setVisualPaperContrast(value) }

                                                    RowLayout {
                                                        width: parent.width
                                                        Text { text: "Brillo visual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                                        Item { Layout.fillWidth: true }
                                                        Text { text: (canvas.paperVisualBrightness >= 0 ? "+" : "") + Math.round(canvas.paperVisualBrightness * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                                    }
                                                    M3Slider { width: parent.width; from: -0.4; to: 0.4; stepSize: 0.02; value: canvas.paperVisualBrightness; onMoved: canvas.setVisualPaperBrightness(value) }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // ESTUDIO COLAPSADO (RAIL M3 EN ESCRITORIO / BARRA INFERIOR EN VERTICAL)
                    Rectangle {
                        anchors.fill: parent
                        visible: !root.showToolsDock
                        color: m3.surfaceContainerLow

                        Rectangle {
                            visible: !root.compactMode
                            anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: m3.outlineVariant
                        }
                        Rectangle {
                            visible: root.compactMode
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: m3.outlineVariant
                        }

                        Item {
                            anchors.centerIn: parent
                            width: root.compactMode ? parent.width - 24 : 24
                            height: root.compactMode ? 30 : 170
                            Text {
                                anchors.centerIn: parent
                                text: root.compactMode ? "🎨  Pintura, Pincel y Superficie  ▴" : "🎨  Pintura y Pincel"
                                color: m3.onSurfaceVariant
                                font.pixelSize: root.uiFontSm
                                font.weight: Font.Medium
                                rotation: root.compactMode ? 0 : -90
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: root.showToolsDock = true
                        }
                    }
                }

                // -------------------------------------------------------------
                // LIENZO PRINCIPAL TOTALMENTE CONTENIDO EN SU VIEWPORT
                // -------------------------------------------------------------
                Item {
                    id: mainCanvasContainer
                    Layout.row: 0
                    Layout.column: root.compactMode ? 0 : 1
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: root.compactMode ? 220 : 120
                    clip: true

                    CanvasViewportItem {
                        id: canvas
                        objectName: "canvasViewport"
                        anchors.fill: parent
                    }

                    // Guías geométricas de reglas
                    Canvas {
                        id: rulerOverlay
                        anchors.fill: canvas
                        enabled: false
                        visible: canvas.rulerGuides.active === true
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            var guides = canvas.rulerGuides
                            if (!guides || !guides.active) return

                            var segs = guides.segments || []
                            for (var i = 0; i < segs.length; i++) {
                                var s = segs[i]
                                ctx.beginPath()
                                ctx.moveTo(s.x1, s.y1)
                                ctx.lineTo(s.x2, s.y2)
                                ctx.strokeStyle = s.primary ? "rgba(168, 199, 250, 0.90)" : "rgba(168, 199, 250, 0.35)"
                                ctx.lineWidth = s.primary ? 1.8 : 1.0
                                ctx.stroke()
                            }

                            var ells = guides.ellipses || []
                            for (var e = 0; e < ells.length; e++) {
                                var pts = ells[e]
                                if (!pts || pts.length < 2) continue
                                ctx.beginPath()
                                ctx.moveTo(pts[0].x, pts[0].y)
                                for (var p = 1; p < pts.length; p++) ctx.lineTo(pts[p].x, pts[p].y)
                                ctx.strokeStyle = "rgba(245, 158, 11, 0.85)"
                                ctx.lineWidth = 1.6
                                ctx.stroke()
                            }

                            ctx.beginPath()
                            ctx.arc(guides.anchorX, guides.anchorY, 6, 0, Math.PI * 2)
                            ctx.fillStyle = "rgba(168, 199, 250, 0.9)"
                            ctx.fill()
                            ctx.strokeStyle = "#FFFFFF"
                            ctx.lineWidth = 1.5
                            ctx.stroke()
                        }
                    }

                    // Título discreto sobre el espacio vacío arriba a la izquierda
                    Column {
                        visible: !root.zenMode
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: camAndRulerBox.left
                        anchors.topMargin: 14
                        anchors.leftMargin: 16
                        anchors.rightMargin: 12
                        spacing: 2
                        z: 5
                        Text {
                            width: parent.width
                            text: canvas.documentName + (canvas.hasUnsavedChanges ? " *" : "")
                            color: m3.onSurface
                            opacity: 0.80
                            font.pixelSize: root.uiFontMd
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Text {
                            width: parent.width
                            text: canvas.activeLayerName + (canvas.flipbookMode ? " · Flipbook" : "")
                            color: m3.onSurfaceVariant
                            opacity: 0.72
                            font.pixelSize: root.uiFontXs
                            elide: Text.ElideRight
                        }
                    }

                    // Arriba a la derecha: Toolbar flotante M3 de Reglas y Cámara
                    Column {
                        id: camAndRulerBox
                        visible: !root.zenMode
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.topMargin: 12
                        anchors.rightMargin: 14
                        spacing: 8
                        z: 10

                        Row {
                            anchors.right: parent.right
                            spacing: 8

                            M3Button {
                                text: (canvas.rulerType === 0 ? "Reglas" : (canvas.rulerType === 1 ? "Lineal" : (canvas.rulerType === 2 ? "Paralelas" : (canvas.rulerType === 3 ? "Elipse" : "Simetría")))) + (root.rulerDockerOpen ? " ▾" : " ▸")
                                active: canvas.rulerType !== 0 || root.rulerDockerOpen
                                variant: active ? "filled" : "tonal"
                                radiusPx: 16
                                onClicked: root.rulerDockerOpen = !root.rulerDockerOpen
                            }

                            Rectangle {
                                height: root.uiBtnSmH
                                width: camStripRow.implicitWidth + 20
                                radius: root.uiBtnSmH / 2
                                color: m3.surfaceContainerHigh
                                border.color: m3.outlineVariant

                                Row {
                                    id: camStripRow
                                    anchors.centerIn: parent
                                    spacing: root.compactMode ? 10 : 9

                                    Text {
                                        text: canvas.panMode ? "Mano:ON" : "Mano"
                                        color: canvas.panMode ? m3.primary : m3.onSurfaceVariant
                                        font.pixelSize: root.uiFontXs
                                        font.weight: canvas.panMode ? Font.DemiBold : Font.Medium
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: canvas.setPanMode(!canvas.panMode) }
                                    }
                                    Text {
                                        text: "⇄"
                                        color: canvas.mirrorView ? m3.primary : m3.onSurface
                                        font.pixelSize: root.uiFontMd
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: canvas.setMirrorView(!canvas.mirrorView) }
                                    }
                                    Text {
                                        text: "−"
                                        color: m3.onSurfaceVariant
                                        font.pixelSize: root.uiFontLg
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: canvas.setZoom(canvas.zoom * 0.85) }
                                    }
                                    Text {
                                        text: Math.round(canvas.zoom * 100) + "%"
                                        color: m3.onSurface
                                        font.pixelSize: root.uiFontXs
                                        font.weight: Font.Medium
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Text {
                                        text: "+"
                                        color: m3.onSurfaceVariant
                                        font.pixelSize: root.uiFontLg
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: canvas.setZoom(canvas.zoom * 1.18) }
                                    }
                                    Text {
                                        visible: !root.compactMode
                                        text: "↺"
                                        color: m3.onSurfaceVariant
                                        font.pixelSize: root.uiFontMd
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: canvas.rotationDeg = canvas.rotationDeg - 15 }
                                    }
                                    Text {
                                        visible: !root.compactMode
                                        text: "↻"
                                        color: m3.onSurfaceVariant
                                        font.pixelSize: root.uiFontMd
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: canvas.rotationDeg = canvas.rotationDeg + 15 }
                                    }
                                    Text {
                                        text: "Centrar"
                                        color: m3.primary
                                        font.pixelSize: root.uiFontXs
                                        font.weight: Font.Medium
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: canvas.resetCamera() }
                                    }
                                }
                            }
                        }

                        // Tarjeta M3 desplegable de Reglas
                        Rectangle {
                            visible: root.rulerDockerOpen
                            anchors.right: parent.right
                            width: Math.min(276, root.width - 24)
                            height: rulerDockerCol.implicitHeight + 24
                            radius: 16
                            color: m3.surfaceContainerHigh
                            border.color: m3.outlineVariant

                            Column {
                                id: rulerDockerCol
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 10

                                RowLayout {
                                    width: parent.width
                                    Text { text: "Reglas y Geometría"; color: m3.onSurface; font.pixelSize: root.uiFontSm; font.weight: Font.DemiBold; Layout.fillWidth: true }
                                    Text {
                                        text: "✕"
                                        color: m3.onSurfaceVariant
                                        font.pixelSize: root.uiFontMd
                                        MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: root.rulerDockerOpen = false }
                                    }
                                }

                                GridLayout {
                                    width: parent.width
                                    columns: 2
                                    rowSpacing: 8
                                    columnSpacing: 8
                                    Repeater {
                                        model: [
                                            { label: "Sin regla", rType: 0 },
                                            { label: "Lineal", rType: 1 },
                                            { label: "Paralelas", rType: 2 },
                                            { label: "Elipse", rType: 3 },
                                            { label: "Simetría", rType: 4 }
                                        ]
                                        delegate: M3Button {
                                            Layout.fillWidth: true
                                            radiusPx: 10
                                            text: modelData.label
                                            active: canvas.rulerType === modelData.rType
                                            variant: active ? "filled" : "tonal"
                                            onClicked: canvas.setRulerType(modelData.rType)
                                        }
                                    }
                                }

                                Column {
                                    visible: canvas.rulerType !== 0
                                    width: parent.width
                                    spacing: 8

                                    RowLayout {
                                        width: parent.width
                                        Text { text: "Ángulo"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                        Item { Layout.fillWidth: true }
                                        Text { text: Math.round(canvas.rulerAngleDeg) + "°"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                                    }
                                    M3Slider { width: parent.width; from: -180; to: 180; stepSize: 5; value: canvas.rulerAngleDeg; onMoved: canvas.setRulerAngleDeg(value) }

                                    RowLayout {
                                        visible: canvas.rulerType === 4
                                        width: parent.width
                                        Text { text: "Ejes simetría"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs; Layout.fillWidth: true }
                                        M3Button { text: "−"; implicitWidth: 30; implicitHeight: 28; onClicked: canvas.setRulerSymmetryAxes(canvas.rulerSymmetryAxes - 1) }
                                        Text { text: canvas.rulerSymmetryAxes; color: m3.onSurface; font.pixelSize: root.uiFontSm; font.weight: Font.DemiBold }
                                        M3Button { text: "+"; implicitWidth: 30; implicitHeight: 28; onClicked: canvas.setRulerSymmetryAxes(canvas.rulerSymmetryAxes + 1) }
                                    }

                                    M3Button {
                                        width: parent.width
                                        text: "Centrar ancla aquí"
                                        variant: "outlined"
                                        onClicked: canvas.centerRulerInView()
                                    }
                                }
                            }
                        }
                    }

                    // Botón flotante M3 en Modo Concentración (Zen Tab)
                    M3Button {
                        visible: root.zenMode
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: 14
                        z: 20
                        text: "Salir Zen (Tab)"
                        variant: "tonal"
                        radiusPx: 16
                        opacity: 0.90
                        onClicked: root.zenMode = false
                    }
                }

                // -------------------------------------------------------------
                // VISTA DIVIDIDA / DUPLICADA
                // -------------------------------------------------------------
                Item {
                    id: splitViewportContainer
                    visible: !root.zenMode && canvas.isSplitOpen
                    Layout.row: root.compactMode ? 1 : 0
                    Layout.column: root.compactMode ? 0 : 2
                    Layout.fillWidth: root.compactMode
                    Layout.fillHeight: !root.compactMode
                    Layout.preferredWidth: root.compactMode ? -1 : Math.round(root.width * 0.33)
                    Layout.preferredHeight: root.compactMode ? Math.round(root.height * 0.25) : -1
                    clip: true

                    Rectangle { visible: !root.compactMode; anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: m3.outlineVariant; z: 5 }
                    Rectangle { visible: root.compactMode; anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: m3.outlineVariant; z: 5 }

                    CanvasViewportItem {
                        id: canvasSplit
                        anchors.fill: parent
                    }

                    Rectangle {
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 12
                        height: 36
                        radius: 18
                        color: m3.surfaceContainerHigh
                        border.color: m3.outlineVariant
                        z: 10

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 12
                            spacing: 8
                            Text {
                                text: (canvas.isDuplicateSplit ? "Vista duplicada · " : "Referencia · ") + canvas.splitTitle
                                color: m3.onSurface
                                font.pixelSize: root.uiFontSm
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: "⇄"
                                color: canvasSplit.mirrorView ? m3.primary : m3.onSurfaceVariant
                                font.pixelSize: root.uiFontMd
                                MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: canvasSplit.setMirrorView(!canvasSplit.mirrorView) }
                            }
                            Text {
                                text: Math.round(canvasSplit.zoom * 100) + "%"
                                color: m3.onSurfaceVariant
                                font.pixelSize: root.uiFontXs
                            }
                            Text {
                                text: "Centrar"
                                color: m3.primary
                                font.pixelSize: root.uiFontXs
                                MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: canvasSplit.resetCamera() }
                            }
                            Text {
                                text: "✕"
                                color: m3.onSurfaceVariant
                                font.pixelSize: root.uiFontMd
                                MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: canvas.closeSplitView() }
                            }
                        }
                    }
                }

                // -------------------------------------------------------------
                // ÁRBOL DE CAPAS (M3 Side Sheet / Drawer)
                // -------------------------------------------------------------
                Rectangle {
                    id: layerTreeDrawer
                    visible: !root.zenMode && root.showLayerTreeDrawer
                    Layout.row: root.compactMode ? 2 : 0
                    Layout.column: root.compactMode ? 0 : 3
                    Layout.fillWidth: root.compactMode
                    Layout.fillHeight: !root.compactMode
                    Layout.preferredWidth: root.compactMode ? -1 : 310
                    Layout.preferredHeight: root.compactMode ? Math.round(root.height * 0.30) : -1
                    color: m3.surfaceContainerLow

                    Rectangle { visible: !root.compactMode; anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: m3.outlineVariant }
                    Rectangle { visible: root.compactMode; anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: m3.outlineVariant }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Text { text: "Capas"; color: m3.onSurface; font.pixelSize: root.uiFontMd; font.weight: Font.DemiBold }
                            Item { Layout.fillWidth: true }
                            M3Button {
                                text: "+ Hoja"
                                variant: "filled"
                                onClicked: canvas.addLayer()
                            }
                            M3Button {
                                text: "+ Grupo"
                                variant: "tonal"
                                onClicked: canvas.addGroup()
                            }
                            M3Button {
                                text: "Dup"
                                variant: "outlined"
                                onClicked: canvas.duplicateActiveLayer()
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            M3TextField {
                                Layout.fillWidth: true
                                implicitHeight: root.uiBtnSmH
                                placeholderText: "Buscar hoja / capa..."
                                text: canvas.layerSearchQuery
                                onTextChanged: canvas.setLayerSearchQuery(text)
                            }
                            M3Button {
                                text: canvas.layerFilterMode === "all" ? "Todas" : (canvas.layerFilterMode === "visible" ? "Visibles" : "Bloq")
                                variant: "outlined"
                                onClicked: {
                                    if (canvas.layerFilterMode === "all") canvas.setLayerFilterMode("visible")
                                    else if (canvas.layerFilterMode === "visible") canvas.setLayerFilterMode("locked")
                                    else canvas.setLayerFilterMode("all")
                                }
                            }
                        }

                        ListView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 8
                            model: canvas.layersModel
                            ScrollBar.vertical: M3ScrollBar {}
                            delegate: Rectangle {
                                width: ListView.view.width
                                height: 76
                                radius: 12
                                color: modelData.active ? m3.secondaryContainer : m3.surfaceContainer
                                border.color: modelData.active ? m3.primary : m3.outlineVariant
                                border.width: modelData.active ? 1.5 : 1
                                property bool editingRowName: false

                                Column {
                                    anchors.fill: parent
                                    anchors.margins: 9
                                    anchors.leftMargin: 9 + modelData.depth * 14
                                    spacing: 6

                                    RowLayout {
                                        width: parent.width
                                        spacing: 6
                                        M3Button {
                                            visible: modelData.isGroup
                                            text: modelData.expanded ? "▾" : "▸"
                                            variant: "text"
                                            implicitWidth: 24; implicitHeight: 24
                                            onClicked: canvas.toggleLayerExpanded(modelData.id)
                                        }
                                        M3Button {
                                            text: modelData.visible ? "👁" : "—"
                                            variant: "tonal"
                                            implicitWidth: 28; implicitHeight: 26
                                            customTextColor: modelData.visible ? m3.primary : m3.onSurfaceVariant
                                            onClicked: canvas.toggleLayerVisible(modelData.id)
                                        }
                                        Image {
                                            visible: !modelData.isGroup
                                            width: 28; height: 18
                                            source: modelData.thumbUrl
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: false
                                        }
                                        Text {
                                            visible: !editingRowName
                                            Layout.fillWidth: true
                                            text: (modelData.clipping ? "↳ " : "") + modelData.name
                                            color: modelData.active ? m3.onSecondaryContainer : m3.onSurface
                                            font.pixelSize: root.uiFontSm
                                            font.weight: modelData.active ? Font.DemiBold : Font.Medium
                                            elide: Text.ElideRight
                                        }
                                        M3TextField {
                                            id: rowRenameField
                                            visible: editingRowName
                                            Layout.fillWidth: true; implicitHeight: 26
                                            text: modelData.name
                                            padding: 4
                                            onAccepted: { canvas.renameLayer(modelData.id, text); editingRowName = false }
                                            onActiveFocusChanged: { if (!activeFocus && editingRowName) { canvas.renameLayer(modelData.id, text); editingRowName = false } }
                                        }
                                        M3Button {
                                            text: modelData.blendMode
                                            variant: "tonal"
                                            implicitHeight: 24
                                            customTextColor: m3.primary
                                            onClicked: canvas.cycleLayerBlendMode(modelData.id)
                                        }
                                        M3Button {
                                            visible: !modelData.isGroup
                                            text: "↳"
                                            active: modelData.clipping
                                            implicitWidth: 26; implicitHeight: 24
                                            onClicked: canvas.toggleLayerClipping(modelData.id)
                                        }
                                        M3Button {
                                            text: modelData.locked ? "🔒" : "🔓"
                                            variant: "tonal"
                                            implicitWidth: 26; implicitHeight: 24
                                            onClicked: canvas.toggleLayerLocked(modelData.id)
                                        }
                                    }

                                    RowLayout {
                                        width: parent.width
                                        spacing: 6
                                        Text { text: Math.round(modelData.opacity * 100) + "%"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs; Layout.preferredWidth: 36 }
                                        M3Slider { Layout.fillWidth: true; implicitHeight: 22; from: 0.0; to: 1.0; value: modelData.opacity; onMoved: canvas.setLayerOpacity(modelData.id, value) }
                                        M3Button {
                                            text: "↑"; variant: "tonal"; implicitWidth: 26; implicitHeight: 24
                                            onClicked: canvas.moveLayerUp(modelData.id)
                                        }
                                        M3Button {
                                            text: "↓"; variant: "tonal"; implicitWidth: 26; implicitHeight: 24
                                            onClicked: canvas.moveLayerDown(modelData.id)
                                        }
                                        M3Button {
                                            text: "✕"; variant: "danger"; implicitWidth: 26; implicitHeight: 24
                                            onClicked: canvas.removeLayer(modelData.id)
                                        }
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent; z: -1
                                    onClicked: canvas.selectLayer(modelData.id)
                                    onDoubleClicked: {
                                        editingRowName = true
                                        Qt.callLater(function() { rowRenameField.forceActiveFocus(); rowRenameField.selectAll() })
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            M3Button {
                                Layout.fillWidth: true
                                text: "Importar PNG/JPG"
                                variant: "tonal"
                                onClicked: canvas.importImageAsLayerWithDialog()
                            }
                            M3Button {
                                text: "Limpiar"
                                variant: "danger"
                                onClicked: canvas.clearActiveLayer()
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // DRAWER SUPERPUESTO DE PROYECTOS EN MODO COMPACTO / VERTICAL (M3 MODAL DRAWER)
    // =========================================================================
    Item {
        id: compactVaultOverlay
        anchors.fill: parent
        visible: !root.zenMode && root.compactMode && root.showVaultPanel
        z: 50

        Rectangle {
            anchors.fill: parent
            color: "#8A000000"
            MouseArea {
                anchors.fill: parent
                onClicked: root.showVaultPanel = false
            }
        }

        Rectangle {
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            width: Math.min(330, Math.round(parent.width * 0.86))
            topRightRadius: 16
            bottomRightRadius: 16
            color: m3.surfaceContainerLow

            Rectangle { anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: m3.outlineVariant }

            Loader {
                anchors.fill: parent
                active: compactVaultOverlay.visible
                sourceComponent: projectsPanelContent
            }
        }
    }

    // =========================================================================
    // POPOVER CONTEXTUAL DE PESTAÑA ACTIVA (M3 MENU / DIALOG SHEET)
    // =========================================================================
    Popup {
        id: layerOptionsPopup
        width: Math.min(316, root.width - 20)
        padding: 16
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle { color: m3.surfaceContainerHigh; border.color: m3.outlineVariant; border.width: 1; radius: 16 }

        contentItem: Column {
            spacing: 12
            visible: root.popoverLayerData !== null

            RowLayout {
                width: parent.width
                Text { text: "Ajustes de hoja / capa"; color: m3.onSurface; font.pixelSize: root.uiFontMd; font.weight: Font.DemiBold; Layout.fillWidth: true }
                Text {
                    text: "✕"
                    color: m3.onSurfaceVariant
                    font.pixelSize: root.uiFontMd
                    MouseArea { anchors.fill: parent; anchors.margins: -6; onClicked: layerOptionsPopup.close() }
                }
            }

            M3TextField {
                width: parent.width
                implicitHeight: root.uiBtnSmH
                text: root.popoverLayerData ? root.popoverLayerData.name : ""
                onAccepted: if (root.popoverLayerData) canvas.renameLayer(root.popoverLayerData.id, text)
            }

            Column {
                width: parent.width; spacing: 4
                RowLayout {
                    width: parent.width
                    Text { text: "Opacidad"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                    Item { Layout.fillWidth: true }
                    Text { text: (root.popoverLayerData ? Math.round(root.popoverLayerData.opacity * 100) : 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                }
                M3Slider {
                    width: parent.width
                    from: 0.0; to: 1.0
                    value: root.popoverLayerData ? root.popoverLayerData.opacity : 1.0
                    onMoved: if (root.popoverLayerData) canvas.setLayerOpacity(root.popoverLayerData.id, value)
                }
            }

            Column {
                width: parent.width; spacing: 4
                RowLayout {
                    width: parent.width
                    Text { text: "Duración al animar (Hold)"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                    Item { Layout.fillWidth: true }
                    Text { text: (root.popoverLayerData ? root.popoverLayerData.holdFrames : 1) + " frames"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                }
                M3Slider {
                    width: parent.width
                    from: 1; to: 8; stepSize: 1
                    value: root.popoverLayerData ? root.popoverLayerData.holdFrames : 1
                    onMoved: if (root.popoverLayerData) canvas.setLayerHoldFrames(root.popoverLayerData.id, Math.round(value))
                }
            }

            M3Button {
                width: parent.width
                text: "Modo: " + (root.popoverLayerData ? root.popoverLayerData.blendMode : "Normal")
                variant: "tonal"
                customTextColor: m3.primary
                onClicked: if (root.popoverLayerData) canvas.cycleLayerBlendMode(root.popoverLayerData.id)
            }

            GridLayout {
                width: parent.width; columns: 2; rowSpacing: 8; columnSpacing: 8
                M3Button {
                    Layout.fillWidth: true; implicitHeight: root.uiBtnH
                    radiusPx: 10
                    text: "↳ Máscara recorte"
                    active: root.popoverLayerData && root.popoverLayerData.clipping
                    onClicked: if (root.popoverLayerData) canvas.toggleLayerClipping(root.popoverLayerData.id)
                }
                M3Button {
                    Layout.fillWidth: true; implicitHeight: root.uiBtnH
                    radiusPx: 10
                    text: (root.popoverLayerData && root.popoverLayerData.locked) ? "🔒 Bloqueada" : "🔓 Bloquear"
                    variant: "outlined"
                    onClicked: if (root.popoverLayerData) canvas.toggleLayerLocked(root.popoverLayerData.id)
                }
                M3Button {
                    Layout.fillWidth: true; implicitHeight: root.uiBtnH
                    radiusPx: 10
                    text: "Duplicar hoja"
                    variant: "tonal"
                    onClicked: { canvas.duplicateActiveLayer(); layerOptionsPopup.close() }
                }
                M3Button {
                    Layout.fillWidth: true; implicitHeight: root.uiBtnH
                    radiusPx: 10
                    text: "Eliminar"
                    variant: "danger"
                    onClicked: { if (root.popoverLayerData) canvas.removeLayer(root.popoverLayerData.id); layerOptionsPopup.close() }
                }
            }

            Rectangle { width: parent.width; height: 1; color: m3.outlineVariant }

            RowLayout {
                width: parent.width
                Text { text: "Papel de fondo"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                M3Switch {
                    checked: canvas.paperVisible
                    onToggled: canvas.togglePaperVisible()
                }
            }
        }
    }

    // =========================================================================
    // DIÁLOGOS MATERIAL DESIGN 3 INTEGRADOS
    // =========================================================================
    Popup {
        id: newDocPopup
        anchors.centerIn: parent
        width: Math.min(410, root.width - 24)
        modal: true
        focus: true
        padding: 20
        property int selW: 2048
        property int selH: 1280
        property string selPaper: "#F6F4EE"
        property int selSurfaceType: 0
        property bool saveInVault: true

        background: Rectangle { color: m3.surfaceContainerHigh; border.color: m3.outlineVariant; border.width: 1; radius: 22 }

        contentItem: Column {
            spacing: 14
            Text { text: "Nuevo Proyecto / Cuaderno"; color: m3.onSurface; font.pixelSize: root.uiFontLg; font.weight: Font.DemiBold }
            M3TextField {
                id: newDocNameField
                width: parent.width
                text: "Boceto_" + Math.floor(Math.random() * 900 + 100)
                placeholderText: "Nombre del proyecto"
            }
            Text { text: "Formatos rápidos"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs; font.weight: Font.Medium }
            GridLayout {
                width: parent.width
                columns: 2; rowSpacing: 8; columnSpacing: 8
                Repeater {
                    model: [
                        { label: "HD Panorámico (2048×1280)", w: 2048, h: 1280 },
                        { label: "Cuadrado (2048×2048)", w: 2048, h: 2048 },
                        { label: "A4 Vertical (2480×3508)", w: 2480, h: 3508 },
                        { label: "4K UHD (3840×2160)", w: 3840, h: 2160 }
                    ]
                    delegate: M3Button {
                        Layout.fillWidth: true; implicitHeight: root.uiBtnH
                        radiusPx: 10
                        text: modelData.label
                        active: newDocPopup.selW === modelData.w && newDocPopup.selH === modelData.h
                        variant: active ? "filled" : "tonal"
                        onClicked: { newDocPopup.selW = modelData.w; newDocPopup.selH = modelData.h }
                    }
                }
            }
            Row {
                spacing: 10
                Text { text: "Color:"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontSm; anchors.verticalCenter: parent.verticalCenter }
                Repeater {
                    model: ["#F6F4EE", "#FFFFFF", "#D8D2C5", "#242730"]
                    delegate: Rectangle {
                        width: 30; height: 30; radius: 8; color: modelData
                        border.color: newDocPopup.selPaper === modelData ? m3.primary : m3.outlineVariant
                        border.width: newDocPopup.selPaper === modelData ? 2.5 : 1
                        MouseArea { anchors.fill: parent; onClicked: newDocPopup.selPaper = modelData }
                    }
                }
            }
            Text { text: "Soporte físico inicial"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs; font.weight: Font.Medium }
            Flow {
                width: parent.width
                spacing: 6
                Repeater {
                    model: [
                        { label: "Liso", sType: 0 },
                        { label: "Bristol", sType: 1 },
                        { label: "Acuarela", sType: 2 },
                        { label: "Lino", sType: 3 },
                        { label: "Carboncillo", sType: 4 },
                        { label: "Rugoso", sType: 5 }
                    ]
                    delegate: M3Button {
                        implicitHeight: 30
                        radiusPx: 15
                        text: modelData.label
                        active: newDocPopup.selSurfaceType === modelData.sType
                        variant: active ? "filled" : "tonal"
                        onClicked: newDocPopup.selSurfaceType = modelData.sType
                    }
                }
            }
            CheckBox {
                checked: newDocPopup.saveInVault
                text: "Guardar inmediatamente en Proyectos (.canvas)"
                onToggled: newDocPopup.saveInVault = checked
                contentItem: Text { text: parent.text; color: m3.onSurface; font.pixelSize: root.uiFontSm; leftPadding: parent.indicator.width + 8; verticalAlignment: Text.AlignVCenter }
            }
            RowLayout {
                width: parent.width
                spacing: 8
                Item { Layout.fillWidth: true }
                M3Button {
                    text: "Cancelar"
                    variant: "text"
                    implicitHeight: root.uiBtnH
                    onClicked: newDocPopup.close()
                }
                M3Button {
                    text: "Crear lienzo"
                    variant: "filled"
                    implicitHeight: root.uiBtnH
                    radiusPx: 18
                    onClicked: {
                        if (newDocPopup.saveInVault) canvas.createVaultProject(newDocPopup.selW, newDocPopup.selH, newDocNameField.text, newDocPopup.selPaper, newDocPopup.selSurfaceType)
                        else canvas.newDocumentTab(newDocPopup.selW, newDocPopup.selH, newDocNameField.text, newDocPopup.selPaper, newDocPopup.selSurfaceType)
                        newDocPopup.close()
                    }
                }
            }
        }
    }

    Popup {
        id: commandPalettePopup
        anchors.centerIn: parent
        width: Math.min(480, root.width - 24)
        height: Math.min(440, root.height - 40)
        modal: true; focus: true; padding: 16
        background: Rectangle { color: m3.surfaceContainerHigh; border.color: m3.outlineVariant; border.width: 1; radius: 22 }

        contentItem: ColumnLayout {
            spacing: 12
            M3TextField {
                id: cmdSearchField
                Layout.fillWidth: true; implicitHeight: 42
                placeholderText: "Buscar hoja, pincel, regla o acción..."
                font.pixelSize: root.uiFontMd
                onTextChanged: root.rebuildCommandList(text)
                onAccepted: {
                    if (commandModel.count > 0) {
                        var first = commandModel.get(0)
                        root.executeCommand(first.actionId, first.targetId)
                    }
                }
            }
            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true; spacing: 6; model: commandModel
                ScrollBar.vertical: M3ScrollBar {}
                delegate: Rectangle {
                    width: ListView.view.width; height: 42; radius: 12
                    color: cmdMa.containsMouse ? m3.secondaryContainer : m3.surfaceContainer
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
                        Text { text: model.kind; color: m3.primary; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold; Layout.preferredWidth: 78 }
                        Text { text: model.title; color: cmdMa.containsMouse ? m3.onSecondaryContainer : m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true; elide: Text.ElideRight }
                    }
                    MouseArea { id: cmdMa; anchors.fill: parent; hoverEnabled: true; onClicked: root.executeCommand(model.actionId, model.targetId) }
                }
            }
        }
    }

    // =========================================================================
    // ESTUDIO AVANZADO DE PINCELES (MODAL MATERIAL DESIGN 3 + PRUEBA EN VIVO)
    // =========================================================================
    Popup {
        id: brushEditorPopup
        anchors.centerIn: parent
        width: Math.min(548, root.width - 20)
        height: Math.min(660, root.height - 24)
        modal: true
        focus: true
        padding: 18
        property bool showSaveCopyBar: false
        onAboutToShow: {
            showSaveCopyBar = false
            activeBrushGroupField.text = canvas.activeBrushDetails.category || "Usuario"
        }

        background: Rectangle {
            color: m3.surfaceContainerHigh
            border.color: m3.outlineVariant
            border.width: 1
            radius: 22
        }

        contentItem: ColumnLayout {
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: canvas.activeBrushDetails.name || "Pincel"
                        color: m3.onSurface
                        font.pixelSize: root.uiFontLg
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Text {
                            text: (canvas.activeBrushDetails.category || "Usuario") + " · " + (canvas.activeBrushDetails.family || "") + " · " + (canvas.activeBrushDetails.tipKind || "")
                            color: m3.onSurfaceVariant
                            font.pixelSize: root.uiFontXs
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Rectangle {
                            visible: Boolean(canvas.activeBrushDetails.hasPresetColor)
                            width: 12; height: 12; radius: 3
                            color: canvas.activeBrushDetails.presetColor || "#000000"
                            border.color: m3.outlineVariant
                            border.width: 1
                        }
                        Text {
                            visible: Boolean(canvas.activeBrushDetails.hasPresetColor)
                            text: canvas.activeBrushDetails.presetColor || ""
                            color: m3.onSurfaceVariant
                            font.pixelSize: root.uiFontXs
                        }
                    }
                }
                M3Button {
                    text: "Eliminar"
                    variant: "danger"
                    enabled: canvas.presetsModel.length > 1
                    onClicked: {
                        if (canvas.deleteBrush(canvas.activePresetIndex)) {
                            brushEditorPopup.close()
                        }
                    }
                }
                M3Button {
                    text: "Guardar copia"
                    variant: "tonal"
                    onClicked: {
                        brushEditorPopup.showSaveCopyBar = !brushEditorPopup.showSaveCopyBar
                        if (brushEditorPopup.showSaveCopyBar) {
                            brushCopyNameField.text = (canvas.activeBrushDetails.name || "Pincel") + " (Copia)"
                            brushCopyNameField.forceActiveFocus()
                        }
                    }
                }
                M3Button {
                    text: "Restablecer"
                    variant: "outlined"
                    onClicked: canvas.resetActiveBrushToFactory()
                }
                M3Button {
                    text: "✕"
                    variant: "text"
                    implicitWidth: 34
                    fontSizePx: root.uiFontMd
                    onClicked: brushEditorPopup.close()
                }
            }

            RowLayout {
                visible: brushEditorPopup.showSaveCopyBar
                Layout.fillWidth: true
                spacing: 8
                M3TextField {
                    id: brushCopyNameField
                    Layout.fillWidth: true
                    implicitHeight: root.uiBtnSmH
                    placeholderText: "Nombre de la copia personalizada..."
                }
                M3Button {
                    text: "Crear copia"
                    variant: "filled"
                    onClicked: {
                        canvas.duplicateActiveBrush(brushCopyNameField.text)
                        brushEditorPopup.showSaveCopyBar = false
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: "Grupo:"
                    color: m3.onSurfaceVariant
                    font.pixelSize: root.uiFontXs
                }
                M3TextField {
                    id: activeBrushGroupField
                    Layout.fillWidth: true
                    implicitHeight: root.uiBtnSmH
                    text: canvas.activeBrushDetails.category || "Usuario"
                    placeholderText: "Ej: Usuario, Entintado, Pack..."
                    onAccepted: canvas.setBrushCategory(canvas.activePresetIndex, text)
                }
                M3Button {
                    text: "Mover"
                    variant: "tonal"
                    implicitHeight: root.uiBtnSmH
                    onClicked: canvas.setBrushCategory(canvas.activePresetIndex, activeBrushGroupField.text)
                }
            }

            // Área interactiva de prueba en vivo
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 136
                radius: 14
                color: m3.surfaceContainerLowest
                border.color: m3.outlineVariant
                clip: true

                BrushPreviewItem {
                    id: brushPreviewPad
                    anchors.fill: parent
                    Component.onCompleted: canvas.attachBrushPreview(brushPreviewPad)
                }

                RowLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: 8
                    spacing: 6
                    Rectangle {
                        radius: 8
                        color: "#B3191C22"
                        implicitWidth: previewHint.implicitWidth + 14
                        implicitHeight: 24
                        Text {
                            id: previewHint
                            anchors.centerIn: parent
                            text: "Prueba aquí con ratón o lápiz"
                            color: "#E3E2E9"
                            font.pixelSize: 11
                        }
                    }
                    Item { Layout.fillWidth: true }
                    M3Button {
                        text: "Trazo muestra"
                        variant: "tonal"
                        implicitHeight: 26
                        onClicked: brushPreviewPad.drawSampleStroke()
                    }
                    M3Button {
                        text: "Limpiar"
                        variant: "outlined"
                        implicitHeight: 26
                        onClicked: brushPreviewPad.clearPreview()
                    }
                }
            }

            // Selector de 5 secciones M3
            RowLayout {
                Layout.fillWidth: true
                spacing: 5
                Repeater {
                    model: [
                        { idx: 0, label: "Punta" },
                        { idx: 4, label: "Dual" },
                        { idx: 1, label: "Textura" },
                        { idx: 2, label: "Dinámicas" },
                        { idx: 3, label: "Mezcla" }
                    ]
                    delegate: M3Button {
                        Layout.fillWidth: true
                        implicitHeight: 34
                        radiusPx: 17
                        text: modelData.label
                        active: root.brushStudioTab === modelData.idx
                        variant: active ? "filled" : "tonal"
                        onClicked: root.brushStudioTab = modelData.idx
                    }
                }
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                ScrollBar.vertical: M3ScrollBar {}
                ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AlwaysOff }

                Column {
                    id: brushStudioCol
                    width: brushEditorPopup.width - 52
                    spacing: 12

                    // SECCIÓN 0: PUNTA Y TRAZO
                    Column {
                        visible: root.brushStudioTab === 0
                        width: parent.width
                        spacing: 10

                        RowLayout {
                            width: parent.width
                            Text { text: "Espaciado entre dabs"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.spacingRatio !== undefined ? canvas.activeBrushDetails.spacingRatio : 0.12) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.01; to: 1.5; stepSize: 0.01; value: canvas.activeBrushDetails.spacingRatio !== undefined ? canvas.activeBrushDetails.spacingRatio : 0.12; onMoved: canvas.updateActiveBrushParam("spacingRatio", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Ángulo fijo"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round(canvas.activeBrushDetails.angleDeg !== undefined ? canvas.activeBrushDetails.angleDeg : 0) + "°"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: -180; to: 180; stepSize: 1; value: canvas.activeBrushDetails.angleDeg !== undefined ? canvas.activeBrushDetails.angleDeg : 0; onMoved: canvas.updateActiveBrushParam("angleDeg", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Proporción / Achatamiento"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.aspectRatio !== undefined ? canvas.activeBrushDetails.aspectRatio : 1.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.10; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.aspectRatio !== undefined ? canvas.activeBrushDetails.aspectRatio : 1.0; onMoved: canvas.updateActiveBrushParam("aspectRatio", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Seguir dirección del trazo"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                            M3Switch {
                                checked: Boolean(canvas.activeBrushDetails.followStrokeDirection)
                                onToggled: canvas.updateActiveBrushParam("followStrokeDirection", checked)
                            }
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Suavizado de dirección"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.directionSmooth !== undefined ? canvas.activeBrushDetails.directionSmooth : 0.35) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 0.95; stepSize: 0.02; value: canvas.activeBrushDetails.directionSmooth !== undefined ? canvas.activeBrushDetails.directionSmooth : 0.35; onMoved: canvas.updateActiveBrushParam("directionSmooth", value) }
                    }

                    // SECCIÓN 1: TEXTURA DUAL (LIENZO GLOBAL + MATERIAL DEL PINCEL)
                    Column {
                        visible: root.brushStudioTab === 1
                        width: parent.width
                        spacing: 10

                        Rectangle {
                            width: parent.width
                            height: texInfoText.implicitHeight + 16
                            radius: 10
                            color: m3.surfaceContainer
                            border.color: m3.outlineVariant
                            Text {
                                id: texInfoText
                                anchors.fill: parent
                                anchors.margins: 8
                                text: "Textura dual: el grano propio del pincel (tiza, crayón, grafito o patrón) se combina con el diente del papel global del documento."
                                color: m3.onSurfaceVariant
                                font.pixelSize: root.uiFontXs
                                wrapMode: Text.WordWrap
                            }
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Activar interacción con textura"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                            M3Switch {
                                checked: Boolean(canvas.activeBrushDetails.hasPaperGrain)
                                onToggled: canvas.updateActiveBrushParam("hasPaperGrain", checked)
                            }
                        }

                        Text { text: "Interacción con el soporte global"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                        Flow {
                            width: parent.width
                            spacing: 6
                            Repeater {
                                model: [
                                    { mode: 0, label: "Auto" },
                                    { mode: 1, label: "Ignorar" },
                                    { mode: 2, label: "Solo bordes" },
                                    { mode: 3, label: "Solo deposición" },
                                    { mode: 4, label: "Bordes y dep." }
                                ]
                                delegate: M3Button {
                                    implicitHeight: 28
                                    radiusPx: 14
                                    text: modelData.label
                                    active: (canvas.activeBrushDetails.surfaceInteractionMode !== undefined ? canvas.activeBrushDetails.surfaceInteractionMode : 0) === modelData.mode
                                    variant: active ? "filled" : "tonal"
                                    onClicked: canvas.updateActiveBrushParam("surfaceInteractionMode", modelData.mode)
                                }
                            }
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Influencia del soporte"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.supportInfluence !== undefined ? canvas.activeBrushDetails.supportInfluence : 1.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.5; stepSize: 0.05; value: canvas.activeBrushDetails.supportInfluence !== undefined ? canvas.activeBrushDetails.supportInfluence : 1.0; onMoved: canvas.updateActiveBrushParam("supportInfluence", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Absorción del lienzo global"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.canvasAbsorption !== undefined ? canvas.activeBrushDetails.canvasAbsorption : 1.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.5; stepSize: 0.02; value: canvas.activeBrushDetails.canvasAbsorption !== undefined ? canvas.activeBrushDetails.canvasAbsorption : 1.0; onMoved: canvas.updateActiveBrushParam("canvasAbsorption", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Fuerza de textura propia del pincel"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.tipGrainStrength !== undefined ? canvas.activeBrushDetails.tipGrainStrength : 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.tipGrainStrength !== undefined ? canvas.activeBrushDetails.tipGrainStrength : 0.0; onMoved: canvas.updateActiveBrushParam("tipGrainStrength", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Escala de textura propia"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: (canvas.activeBrushDetails.tipGrainScale !== undefined ? canvas.activeBrushDetails.tipGrainScale : 1.0).toFixed(2) + "×"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.25; to: 4.0; stepSize: 0.05; value: canvas.activeBrushDetails.tipGrainScale !== undefined ? canvas.activeBrushDetails.tipGrainScale : 1.0; onMoved: canvas.updateActiveBrushParam("tipGrainScale", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Contraste de textura propia"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.tipGrainContrast !== undefined ? canvas.activeBrushDetails.tipGrainContrast : 1.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.3; to: 2.4; stepSize: 0.05; value: canvas.activeBrushDetails.tipGrainContrast !== undefined ? canvas.activeBrushDetails.tipGrainContrast : 1.0; onMoved: canvas.updateActiveBrushParam("tipGrainContrast", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Brillo de textura propia"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.tipGrainBrightness !== undefined ? canvas.activeBrushDetails.tipGrainBrightness : 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: -0.5; to: 0.5; stepSize: 0.02; value: canvas.activeBrushDetails.tipGrainBrightness !== undefined ? canvas.activeBrushDetails.tipGrainBrightness : 0.0; onMoved: canvas.updateActiveBrushParam("tipGrainBrightness", value) }

                        Text { text: "Modo de mezcla de textura"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                        Flow {
                            width: parent.width
                            spacing: 6
                            Repeater {
                                model: [
                                    { mode: 0, label: "Multiplicar" },
                                    { mode: 1, label: "Restar" },
                                    { mode: 2, label: "Altura lin." },
                                    { mode: 3, label: "Altura" },
                                    { mode: 4, label: "Subexp. col." },
                                    { mode: 5, label: "Superponer" },
                                    { mode: 6, label: "Sobreexp." }
                                ]
                                delegate: M3Button {
                                    implicitHeight: 30
                                    radiusPx: 15
                                    text: modelData.label
                                    active: (canvas.activeBrushDetails.textureBlendMode !== undefined ? canvas.activeBrushDetails.textureBlendMode : 2) === modelData.mode
                                    variant: active ? "filled" : "tonal"
                                    onClicked: canvas.updateActiveBrushParam("textureBlendMode", modelData.mode)
                                }
                            }
                        }

                        Text { text: "Modo de grano"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                        Flow {
                            width: parent.width
                            spacing: 6
                            Repeater {
                                model: [
                                    { mode: 0, label: "Texturizado" },
                                    { mode: 1, label: "Rodante" }
                                ]
                                delegate: M3Button {
                                    implicitHeight: 30
                                    radiusPx: 15
                                    text: modelData.label
                                    active: (canvas.activeBrushDetails.grainMode || 0) === modelData.mode
                                    variant: active ? "filled" : "tonal"
                                    onClicked: canvas.updateActiveBrushParam("grainMode", modelData.mode)
                                }
                            }
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Texturizado suave"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                            M3Switch {
                                checked: canvas.activeBrushDetails.softTexturing !== undefined ? Boolean(canvas.activeBrushDetails.softTexturing) : true
                                onToggled: canvas.updateActiveBrushParam("softTexturing", checked)
                            }
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Profundidad de textura"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.textureDepth !== undefined ? canvas.activeBrushDetails.textureDepth : 1.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.textureDepth !== undefined ? canvas.activeBrushDetails.textureDepth : 1.0; onMoved: canvas.updateActiveBrushParam("textureDepth", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Profundidad por presión"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                            M3Switch {
                                checked: Boolean(canvas.activeBrushDetails.texturePressureDepth)
                                onToggled: canvas.updateActiveBrushParam("texturePressureDepth", checked)
                            }
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Profundidad mínima"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.textureMinDepth || 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.textureMinDepth || 0.0; onMoved: canvas.updateActiveBrushParam("textureMinDepth", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Variación de profundidad"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.textureDepthJitter || 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.textureDepthJitter || 0.0; onMoved: canvas.updateActiveBrushParam("textureDepthJitter", value) }
                    }

                    // SECCIÓN 2: DINÁMICAS DE PRESIÓN, INCLINACIÓN Y DISPERSIÓN
                    Column {
                        visible: root.brushStudioTab === 2
                        width: parent.width
                        spacing: 10

                        RowLayout {
                            width: parent.width
                            Text { text: "Presión → Tamaño"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                            M3Switch {
                                checked: Boolean(canvas.activeBrushDetails.pressureToSize)
                                onToggled: canvas.updateActiveBrushParam("pressureToSize", checked)
                            }
                        }
                        M3Slider {
                            enabled: Boolean(canvas.activeBrushDetails.pressureToSize)
                            width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02
                            value: canvas.activeBrushDetails.pressureToSizeMin !== undefined ? canvas.activeBrushDetails.pressureToSizeMin : 0.25
                            onMoved: canvas.updateActiveBrushParam("pressureToSizeMin", value)
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Presión → Opacidad"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                            M3Switch {
                                checked: Boolean(canvas.activeBrushDetails.pressureToOpacity)
                                onToggled: canvas.updateActiveBrushParam("pressureToOpacity", checked)
                            }
                        }
                        M3Slider {
                            enabled: Boolean(canvas.activeBrushDetails.pressureToOpacity)
                            width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02
                            value: canvas.activeBrushDetails.pressureToOpacityMin !== undefined ? canvas.activeBrushDetails.pressureToOpacityMin : 0.20
                            onMoved: canvas.updateActiveBrushParam("pressureToOpacityMin", value)
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Presión → Flujo"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                            M3Switch {
                                checked: Boolean(canvas.activeBrushDetails.pressureToFlow)
                                onToggled: canvas.updateActiveBrushParam("pressureToFlow", checked)
                            }
                        }
                        M3Slider {
                            enabled: Boolean(canvas.activeBrushDetails.pressureToFlow)
                            width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02
                            value: canvas.activeBrushDetails.pressureToFlowMin !== undefined ? canvas.activeBrushDetails.pressureToFlowMin : 0.20
                            onMoved: canvas.updateActiveBrushParam("pressureToFlowMin", value)
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Inclinación → Sombreado plano"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.tiltToAspect !== undefined ? canvas.activeBrushDetails.tiltToAspect : 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.tiltToAspect !== undefined ? canvas.activeBrushDetails.tiltToAspect : 0.0; onMoved: canvas.updateActiveBrushParam("tiltToAspect", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Inclinación → Orientación"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.tiltToAngle !== undefined ? canvas.activeBrushDetails.tiltToAngle : 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.tiltToAngle !== undefined ? canvas.activeBrushDetails.tiltToAngle : 0.0; onMoved: canvas.updateActiveBrushParam("tiltToAngle", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Dispersión (Scatter)"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.scatterRatio !== undefined ? canvas.activeBrushDetails.scatterRatio : 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 2.0; stepSize: 0.02; value: canvas.activeBrushDetails.scatterRatio !== undefined ? canvas.activeBrushDetails.scatterRatio : 0.0; onMoved: canvas.updateActiveBrushParam("scatterRatio", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Variación aleatoria de tamaño"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.sizeJitter !== undefined ? canvas.activeBrushDetails.sizeJitter : 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.sizeJitter !== undefined ? canvas.activeBrushDetails.sizeJitter : 0.0; onMoved: canvas.updateActiveBrushParam("sizeJitter", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Variación aleatoria de rotación"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.rotationJitter !== undefined ? canvas.activeBrushDetails.rotationJitter : 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.rotationJitter !== undefined ? canvas.activeBrushDetails.rotationJitter : 0.0; onMoved: canvas.updateActiveBrushParam("rotationJitter", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Variación de redondez"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.roundnessJitter !== undefined ? canvas.activeBrushDetails.roundnessJitter : 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.roundnessJitter !== undefined ? canvas.activeBrushDetails.roundnessJitter : 0.0; onMoved: canvas.updateActiveBrushParam("roundnessJitter", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Conteo por huella"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: (canvas.activeBrushDetails.scatterCount !== undefined ? canvas.activeBrushDetails.scatterCount : 1) + "×"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 1; to: 8; stepSize: 1; value: canvas.activeBrushDetails.scatterCount !== undefined ? canvas.activeBrushDetails.scatterCount : 1; onMoved: canvas.updateActiveBrushParam("scatterCount", Math.round(value)) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Dispersión en ambos ejes"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                            M3Switch {
                                checked: canvas.activeBrushDetails.scatterBothAxes !== undefined ? Boolean(canvas.activeBrushDetails.scatterBothAxes) : true
                                onToggled: canvas.updateActiveBrushParam("scatterBothAxes", checked)
                            }
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Volteo aleatorio horizontal"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                            M3Switch {
                                checked: Boolean(canvas.activeBrushDetails.randomFlipX)
                                onToggled: canvas.updateActiveBrushParam("randomFlipX", checked)
                            }
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Volteo aleatorio vertical"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                            M3Switch {
                                checked: Boolean(canvas.activeBrushDetails.randomFlipY)
                                onToggled: canvas.updateActiveBrushParam("randomFlipY", checked)
                            }
                        }
                    }

                    // SECCIÓN 3: MEZCLA Y DILUCIÓN HÚMEDA
                    Column {
                        visible: root.brushStudioTab === 3
                        width: parent.width
                        spacing: 10

                        RowLayout {
                            width: parent.width
                            Text { text: "Arrastre / Mezcla (Smudge)"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.smudgeLength || 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.smudgeLength || 0.0; onMoved: canvas.updateActiveBrushParam("smudgeLength", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Recarga de pigmento (Color Rate)"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.colorRate !== undefined ? canvas.activeBrushDetails.colorRate : 1.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.colorRate !== undefined ? canvas.activeBrushDetails.colorRate : 1.0; onMoved: canvas.updateActiveBrushParam("colorRate", value) }

                        RowLayout {
                            width: parent.width
                            Text { text: "Dilución húmeda y borde acuarela"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Item { Layout.fillWidth: true }
                            Text { text: Math.round((canvas.activeBrushDetails.wetDilution || 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                        }
                        M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.wetDilution || 0.0; onMoved: canvas.updateActiveBrushParam("wetDilution", value) }
                    }

                    // SECCIÓN 4: PINCEL DUAL (SEGUNDA PUNTA MÓVIL)
                    Column {
                        visible: root.brushStudioTab === 4
                        width: parent.width
                        spacing: 10

                        Rectangle {
                            width: parent.width
                            height: dualInfoText.implicitHeight + 16
                            radius: 10
                            color: m3.surfaceContainer
                            border.color: m3.outlineVariant
                            Text {
                                id: dualInfoText
                                anchors.fill: parent
                                anchors.margins: 8
                                text: Boolean(canvas.activeBrushDetails.hasDualTip)
                                    ? "Pincel Dual activo con punta secundaria bitmap importada. Esculpe el borde de cada trazo de forma independiente al lienzo global."
                                    : "Pincel Dual: una segunda punta móvil esculpe o perfora la máscara principal. Es independiente del grano físico del papel global."
                                color: m3.onSurfaceVariant
                                font.pixelSize: root.uiFontXs
                                wrapMode: Text.WordWrap
                            }
                        }

                        RowLayout {
                            width: parent.width
                            Text { text: "Pincel dual activo"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                            M3Switch {
                                checked: Boolean(canvas.activeBrushDetails.dualBrushEnabled)
                                onToggled: canvas.updateActiveBrushParam("dualBrushEnabled", checked)
                            }
                        }

                        Column {
                            width: parent.width
                            spacing: 6
                            enabled: Boolean(canvas.activeBrushDetails.dualBrushEnabled)
                            opacity: enabled ? 1.0 : 0.45

                            Text { text: "Modo de combinación"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                            Flow {
                                width: parent.width
                                spacing: 6
                                Repeater {
                                    model: [
                                        { mode: 0, label: "Multiplicar" },
                                        { mode: 1, label: "Subexp. lin." },
                                        { mode: 2, label: "Subexp. col." },
                                        { mode: 3, label: "Oscurecer" },
                                        { mode: 4, label: "Restar" },
                                        { mode: 5, label: "Máscara" }
                                    ]
                                    delegate: M3Button {
                                        implicitHeight: 30
                                        radiusPx: 15
                                        text: modelData.label
                                        active: (canvas.activeBrushDetails.dualBrushMode || 0) === modelData.mode
                                        variant: active ? "filled" : "tonal"
                                        onClicked: canvas.updateActiveBrushParam("dualBrushMode", modelData.mode)
                                    }
                                }
                            }

                            RowLayout {
                                width: parent.width
                                Text { text: "Escala dual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                Item { Layout.fillWidth: true }
                                Text { text: Math.round((canvas.activeBrushDetails.dualSizeRatio !== undefined ? canvas.activeBrushDetails.dualSizeRatio : 1.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                            }
                            M3Slider { width: parent.width; from: 0.20; to: 5.0; stepSize: 0.05; value: canvas.activeBrushDetails.dualSizeRatio !== undefined ? canvas.activeBrushDetails.dualSizeRatio : 1.0; onMoved: canvas.updateActiveBrushParam("dualSizeRatio", value) }

                            RowLayout {
                                width: parent.width
                                Text { text: "Espaciado dual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                Item { Layout.fillWidth: true }
                                Text { text: Math.round((canvas.activeBrushDetails.dualSpacingRatio !== undefined ? canvas.activeBrushDetails.dualSpacingRatio : 0.80) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                            }
                            M3Slider { width: parent.width; from: 0.08; to: 2.0; stepSize: 0.02; value: canvas.activeBrushDetails.dualSpacingRatio !== undefined ? canvas.activeBrushDetails.dualSpacingRatio : 0.80; onMoved: canvas.updateActiveBrushParam("dualSpacingRatio", value) }

                            RowLayout {
                                width: parent.width
                                Text { text: "Dureza dual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                Item { Layout.fillWidth: true }
                                Text { text: Math.round((canvas.activeBrushDetails.dualHardness !== undefined ? canvas.activeBrushDetails.dualHardness : 0.25) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                            }
                            M3Slider { width: parent.width; from: 0.0; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.dualHardness !== undefined ? canvas.activeBrushDetails.dualHardness : 0.25; onMoved: canvas.updateActiveBrushParam("dualHardness", value) }

                            RowLayout {
                                width: parent.width
                                Text { text: "Dispersión dual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                Item { Layout.fillWidth: true }
                                Text { text: Math.round((canvas.activeBrushDetails.dualScatterRatio || 0.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                            }
                            M3Slider { width: parent.width; from: 0.0; to: 2.0; stepSize: 0.02; value: canvas.activeBrushDetails.dualScatterRatio || 0.0; onMoved: canvas.updateActiveBrushParam("dualScatterRatio", value) }

                            RowLayout {
                                width: parent.width
                                Text { text: "Ángulo dual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                Item { Layout.fillWidth: true }
                                Text { text: Math.round(canvas.activeBrushDetails.dualAngleDeg || 0) + "°"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                            }
                            M3Slider { width: parent.width; from: -180; to: 180; stepSize: 1; value: canvas.activeBrushDetails.dualAngleDeg || 0; onMoved: canvas.updateActiveBrushParam("dualAngleDeg", value) }

                            RowLayout {
                                width: parent.width
                                Text { text: "Proporción dual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                Item { Layout.fillWidth: true }
                                Text { text: Math.round((canvas.activeBrushDetails.dualAspectRatio !== undefined ? canvas.activeBrushDetails.dualAspectRatio : 1.0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                            }
                            M3Slider { width: parent.width; from: 0.12; to: 1.0; stepSize: 0.02; value: canvas.activeBrushDetails.dualAspectRatio !== undefined ? canvas.activeBrushDetails.dualAspectRatio : 1.0; onMoved: canvas.updateActiveBrushParam("dualAspectRatio", value) }

                            RowLayout {
                                width: parent.width
                                Text { text: "Conteo dual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                Item { Layout.fillWidth: true }
                                Text { text: (canvas.activeBrushDetails.dualCount !== undefined ? canvas.activeBrushDetails.dualCount : 1) + "×"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                            }
                            M3Slider { width: parent.width; from: 1; to: 6; stepSize: 1; value: canvas.activeBrushDetails.dualCount !== undefined ? canvas.activeBrushDetails.dualCount : 1; onMoved: canvas.updateActiveBrushParam("dualCount", Math.round(value)) }

                            RowLayout {
                                width: parent.width
                                Text { text: "Variación de ángulo dual"; color: m3.onSurfaceVariant; font.pixelSize: root.uiFontXs }
                                Item { Layout.fillWidth: true }
                                Text { text: Math.round((canvas.activeBrushDetails.dualAngleJitter || 0) * 100) + "%"; color: m3.onSurface; font.pixelSize: root.uiFontXs; font.weight: Font.DemiBold }
                            }
                            M3Slider { width: parent.width; from: 0; to: 1; stepSize: 0.01; value: canvas.activeBrushDetails.dualAngleJitter || 0; onMoved: canvas.updateActiveBrushParam("dualAngleJitter", value) }

                            RowLayout {
                                width: parent.width
                                Text { text: "Dispersión dual en ambos ejes"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                                M3Switch {
                                    checked: canvas.activeBrushDetails.dualBothAxes !== undefined ? Boolean(canvas.activeBrushDetails.dualBothAxes) : true
                                    onToggled: canvas.updateActiveBrushParam("dualBothAxes", checked)
                                }
                            }

                            RowLayout {
                                width: parent.width
                                Text { text: "Voltear punta dual horizontal"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                                M3Switch {
                                    checked: Boolean(canvas.activeBrushDetails.dualFlipX)
                                    onToggled: canvas.updateActiveBrushParam("dualFlipX", checked)
                                }
                            }

                            RowLayout {
                                width: parent.width
                                Text { text: "Volteo dual aleatorio horizontal"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                                M3Switch {
                                    checked: Boolean(canvas.activeBrushDetails.dualRandomFlipX)
                                    onToggled: canvas.updateActiveBrushParam("dualRandomFlipX", checked)
                                }
                            }

                            RowLayout {
                                width: parent.width
                                Text { text: "Volteo dual aleatorio vertical"; color: m3.onSurface; font.pixelSize: root.uiFontSm; Layout.fillWidth: true }
                                M3Switch {
                                    checked: Boolean(canvas.activeBrushDetails.dualRandomFlipY)
                                    onToggled: canvas.updateActiveBrushParam("dualRandomFlipY", checked)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // DESTINO DE IMPORTACIÓN (AUTO .TPL / USUARIO / GRUPO PERSONALIZADO)
    // =========================================================================
    Popup {
        id: importBrushTargetPopup
        anchors.centerIn: parent
        width: Math.min(420, root.width - 24)
        modal: true
        focus: true
        padding: 18
        onAboutToShow: {
            root.importTargetGroupChoice = ""
            importCustomGroupField.text = ""
        }

        background: Rectangle {
            color: m3.surfaceContainerHigh
            border.color: m3.outlineVariant
            border.width: 1
            radius: 22
        }

        contentItem: ColumnLayout {
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Importar pincel(es)"
                    color: m3.onSurface
                    font.pixelSize: root.uiFontLg
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                M3Button {
                    text: "✕"
                    variant: "text"
                    implicitWidth: 32
                    onClicked: importBrushTargetPopup.close()
                }
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "En automático, los paquetes .tpl/.bundle/.abr usan el nombre de sus metadatos o archivo, y los pinceles individuales van a «Usuario»."
                color: m3.onSurfaceVariant
                font.pixelSize: root.uiFontXs
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                M3Button {
                    Layout.fillWidth: true
                    text: "Automático"
                    active: root.importTargetGroupChoice === "" && importCustomGroupField.text.trim() === ""
                    variant: active ? "filled" : "tonal"
                    onClicked: {
                        root.importTargetGroupChoice = ""
                        importCustomGroupField.text = ""
                    }
                }
                M3Button {
                    Layout.fillWidth: true
                    text: "Usuario"
                    active: root.importTargetGroupChoice === "Usuario"
                    variant: active ? "filled" : "tonal"
                    onClicked: {
                        root.importTargetGroupChoice = "Usuario"
                        importCustomGroupField.text = "Usuario"
                    }
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: canvas.brushGroupsModel
                    delegate: M3Button {
                        visible: modelData.name !== "Usuario"
                        text: modelData.name
                        implicitHeight: 28
                        active: root.importTargetGroupChoice === modelData.name
                        variant: active ? "filled" : "outlined"
                        onClicked: {
                            root.importTargetGroupChoice = modelData.name
                            importCustomGroupField.text = modelData.name
                        }
                    }
                }
            }
            M3TextField {
                id: importCustomGroupField
                Layout.fillWidth: true
                implicitHeight: root.uiBtnSmH
                placeholderText: "O escribe un grupo nuevo..."
                onTextEdited: root.importTargetGroupChoice = text.trim()
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                M3Button {
                    text: "Cancelar"
                    variant: "text"
                    onClicked: importBrushTargetPopup.close()
                }
                Item { Layout.fillWidth: true }
                M3Button {
                    text: "Elegir archivo…"
                    variant: "filled"
                    radiusPx: 18
                    onClicked: {
                        var target = importCustomGroupField.text.trim()
                        importBrushTargetPopup.close()
                        canvas.importBrushWithDialog(target)
                    }
                }
            }
        }
    }

    // =========================================================================
    // SELECTOR DE PAQUETE DE PINCELES (.ABR / .TPL / .BUNDLE)
    // =========================================================================
    Popup {
        id: brushPackPopup
        anchors.centerIn: parent
        width: Math.min(480, root.width - 24)
        height: Math.min(560, root.height - 32)
        modal: true
        focus: true
        padding: 18

        background: Rectangle {
            color: m3.surfaceContainerHigh
            border.color: m3.outlineVariant
            border.width: 1
            radius: 22
        }

        contentItem: ColumnLayout {
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Pinceles en el paquete (" + canvas.pendingImportBatch.length + ")"
                    color: m3.onSurface
                    font.pixelSize: root.uiFontLg
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                M3Button {
                    text: "✕"
                    variant: "text"
                    implicitWidth: 32
                    onClicked: brushPackPopup.close()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: "Grupo:"
                    color: m3.onSurfaceVariant
                    font.pixelSize: root.uiFontXs
                }
                M3TextField {
                    id: importPackGroupField
                    Layout.fillWidth: true
                    implicitHeight: root.uiBtnSmH
                    text: canvas.pendingImportGroup
                    placeholderText: "Nombre del grupo destino..."
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 8
                model: canvas.pendingImportBatch
                ScrollBar.vertical: M3ScrollBar {}
                delegate: Rectangle {
                    width: ListView.view.width
                    height: 54
                    radius: 12
                    color: m3.surfaceContainer
                    border.color: m3.outlineVariant
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 10
                        spacing: 8
                        Column {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                width: parent.width
                                text: modelData.name
                                color: m3.onSurface
                                font.pixelSize: root.uiFontSm
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                            }
                            Text {
                                width: parent.width
                                text: modelData.sourceFormat + " · " + modelData.sizePx + " px" + (modelData.hasCustomTip ? " · Punta bitmap" : "") + (modelData.dualBrushEnabled ? " · Dual" : "") + (modelData.hasCustomGrain ? " · Textura" : "")
                                color: m3.onSurfaceVariant
                                font.pixelSize: root.uiFontXs
                                elide: Text.ElideRight
                            }
                        }
                        M3Button {
                            text: "Añadir"
                            variant: "tonal"
                            onClicked: canvas.importFromPendingBatch(modelData.index, importPackGroupField.text)
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                M3Button {
                    text: "Cerrar"
                    variant: "text"
                    onClicked: brushPackPopup.close()
                }
                Item { Layout.fillWidth: true }
                M3Button {
                    text: "Importar todos (" + canvas.pendingImportBatch.length + ")"
                    variant: "filled"
                    radiusPx: 18
                    onClicked: {
                        canvas.importAllPendingBatch(importPackGroupField.text)
                        brushPackPopup.close()
                    }
                }
            }
        }
    }

    Popup {
        id: exchangeReportPopup
        anchors.centerIn: parent
        width: Math.min(460, root.width - 24)
        height: Math.min(500, root.height - 40)
        modal: true; focus: true; padding: 20
        background: Rectangle { color: m3.surfaceContainerHigh; border.color: m3.outlineVariant; border.width: 1; radius: 22 }

        contentItem: ColumnLayout {
            spacing: 12
            Text { text: "Informe — " + (canvas.lastExchangeReport.format || ""); color: m3.onSurface; font.pixelSize: root.uiFontLg; font.weight: Font.DemiBold; Layout.fillWidth: true; wrapMode: Text.WordWrap }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                ScrollBar.vertical: M3ScrollBar {}
                ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AlwaysOff }
                Column {
                    width: exchangeReportPopup.width - 48
                    spacing: 8
                    Text {
                        visible: (canvas.lastExchangeReport.errorMessage || "").length > 0
                        text: canvas.lastExchangeReport.errorMessage || ""
                        color: m3.onErrorContainer; font.pixelSize: root.uiFontSm; wrapMode: Text.WordWrap; width: parent.width
                    }
                    Repeater { model: canvas.lastExchangeReport.preserved || []; delegate: Text { text: "✓ " + modelData; color: "#34D399"; font.pixelSize: root.uiFontSm; wrapMode: Text.WordWrap; width: exchangeReportPopup.width - 52 } }
                    Repeater { model: canvas.lastExchangeReport.approximated || []; delegate: Text { text: "~ " + modelData; color: "#FBBF24"; font.pixelSize: root.uiFontSm; wrapMode: Text.WordWrap; width: exchangeReportPopup.width - 52 } }
                    Repeater { model: canvas.lastExchangeReport.unsupported || []; delegate: Text { text: "! " + modelData; color: "#F87171"; font.pixelSize: root.uiFontSm; wrapMode: Text.WordWrap; width: exchangeReportPopup.width - 52 } }
                }
            }
            M3Button {
                Layout.alignment: Qt.AlignRight
                text: "Entendido"
                variant: "filled"
                radiusPx: 18
                implicitHeight: root.uiBtnH
                onClicked: exchangeReportPopup.close()
            }
        }
    }
}
