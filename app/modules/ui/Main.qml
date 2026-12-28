import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StudioApp 1.0

ApplicationWindow {
    id: root
    width: 1540
    height: 940
    visible: true
    color: currentTheme.canvasBg
    title: "Taller de Dibujo 2D"

    // Estado de espacio de trabajo Obsidian + Blender
    property bool zenMode: false
    property bool showVaultPanel: true
    property bool showToolsDock: true
    property bool showLayerTreeDrawer: false
    property bool rulerDockerOpen: false

    // Acordeones colapsables estilo Blender dentro de Estudio
    property bool secColorOpen: true
    property bool secGodetOpen: true
    property bool secBrushOpen: true
    property bool secSurfaceOpen: false

    // Popover de ajustes de hoja / capa activa
    property var popoverLayerData: null

    property int themeIndex: 0
    property real currentHueDeg: 215
    property real currentSat: 0.72
    property real currentVal: 0.25

    readonly property var themes: [
        {
            name: "Grafito Obsidian",
            canvasBg: "#16181F",
            tabStripBg: "#0E1015",
            panelBg: "#14161D",
            cardBg: "#1E212B",
            cardHover: "#282C38",
            border: "#2B303E",
            textPrimary: "#F1F5F9",
            textSecondary: "#94A3B8",
            accent: "#7C3AED",
            accentSoft: "#2E2249"
        },
        {
            name: "Noche Pizarra",
            canvasBg: "#0E1118",
            tabStripBg: "#080A0F",
            panelBg: "#0C0F16",
            cardBg: "#161A26",
            cardHover: "#202638",
            border: "#242A3B",
            textPrimary: "#F8FAFC",
            textSecondary: "#9CA3AF",
            accent: "#0284C7",
            accentSoft: "#152F47"
        },
        {
            name: "Papel Cálido",
            canvasBg: "#E6E0D4",
            tabStripBg: "#CEC7B8",
            panelBg: "#DDD6C8",
            cardBg: "#D2CABE",
            cardHover: "#C6BEB0",
            border: "#B8AF9F",
            textPrimary: "#1E293B",
            textSecondary: "#57534E",
            accent: "#B45309",
            accentSoft: "#E5D3BA"
        }
    ]
    readonly property var currentTheme: themes[themeIndex]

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
        svCanvas.requestPaint()
    }

    function openLayerOptionsFor(tabItem, layerData) {
        if (!tabItem || !layerData) return
        root.popoverLayerData = layerData
        var pt = tabItem.mapToItem(root.contentItem, 0, tabItem.height + 4)
        layerOptionsPopup.x = Math.max(8, Math.min(root.width - layerOptionsPopup.width - 8, pt.x))
        layerOptionsPopup.y = Math.max(8, pt.y)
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
            { kind: "Pincel", title: "Importar pincel .myb (MyPaint) o .gbr (GIMP)", actionId: "import_brush" },
            { kind: "Pincel", title: "Ver compatibilidad del pincel activo", actionId: "brush_report" },
            { kind: "Flipbook", title: "Alternar modo Flipbook (hojas de bloc)", actionId: "toggle_flipbook" },
            { kind: "Vista", title: "Alternar vista dividida / duplicada", actionId: "toggle_split" },
            { kind: "Vista", title: "Centrar lienzo en pantalla", actionId: "reset_cam" },
            { kind: "Vista", title: "Alternar espejo horizontal de vista", actionId: "mirror_view" },
            { kind: "Vista", title: "Alternar modo concentración (Tab)", actionId: "toggle_zen" },
            { kind: "Vista", title: "Cambiar tema de estudio", actionId: "cycle_theme" },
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
        else if (actionId === "import_brush") canvas.importBrushWithDialog()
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
    // ESTRUCTURA PRINCIPAL: IZQUIERDA ARC+OBSIDIAN + CENTRO PESTAÑAS/LIENZO
    // =========================================================================
    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ---------------------------------------------------------------------
        // 1. ESPACIO DE PROYECTOS (ARC + OBSIDIAN, COLAPSABLE ESTILO BLENDER)
        // ---------------------------------------------------------------------
        Rectangle {
            id: vaultExpandedPanel
            visible: !root.zenMode && root.showVaultPanel
            Layout.preferredWidth: 252
            Layout.fillHeight: true
            color: currentTheme.panelBg

            Rectangle { anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: currentTheme.border }

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                // Cabecera
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 38
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 8
                        spacing: 6
                        Text {
                            text: "Espacio de Proyectos"
                            color: currentTheme.textPrimary
                            font.pixelSize: 12
                            font.bold: true
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                        Button {
                            text: "Carpeta"
                            implicitHeight: 24
                            onClicked: canvas.pickVaultFolder()
                            background: Rectangle { color: currentTheme.cardBg; radius: 4; border.color: currentTheme.border }
                            contentItem: Text { text: parent.text; color: currentTheme.textSecondary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }
                        Button {
                            text: "◧"
                            implicitWidth: 24; implicitHeight: 24
                            onClicked: root.showVaultPanel = false
                            background: Rectangle { color: parent.hovered ? currentTheme.cardHover : "transparent"; radius: 4 }
                            contentItem: Text { text: parent.text; color: currentTheme.textSecondary; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }
                    }
                    Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: currentTheme.border }
                }

                // Acciones rápidas de archivo (.canvas / .ora / PNG)
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    Layout.bottomMargin: 4
                    spacing: 4
                    Button {
                        Layout.fillWidth: true; implicitHeight: 24; text: "Abrir"
                        onClicked: canvas.openAnyFileWithDialog()
                        background: Rectangle { color: currentTheme.cardBg; radius: 4; border.color: currentTheme.border }
                        contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    }
                    Button {
                        Layout.fillWidth: true; implicitHeight: 24; text: canvas.hasUnsavedChanges ? "Guardar*" : "Guardar"
                        onClicked: {
                            if (canvas.currentFilePath.length > 0) canvas.saveDocument()
                            else canvas.saveDocumentAsWithDialog()
                        }
                        background: Rectangle { color: canvas.hasUnsavedChanges ? currentTheme.accent : currentTheme.cardBg; radius: 4; border.color: canvas.hasUnsavedChanges ? currentTheme.accent : currentTheme.border }
                        contentItem: Text { text: parent.text; color: canvas.hasUnsavedChanges ? "#FFFFFF" : currentTheme.textPrimary; font.pixelSize: 10; font.bold: canvas.hasUnsavedChanges; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    }
                    Button {
                        Layout.fillWidth: true; implicitHeight: 24; text: "Exportar"
                        onClicked: canvas.exportArtworkWithDialog()
                        background: Rectangle { color: currentTheme.cardBg; radius: 4; border.color: currentTheme.border }
                        contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    }
                }

                // Buscador + Nuevo proyecto
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    Layout.bottomMargin: 6
                    spacing: 6
                    TextField {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        placeholderText: "Filtrar proyectos..."
                        placeholderTextColor: currentTheme.textSecondary
                        color: currentTheme.textPrimary
                        font.pixelSize: 11
                        text: canvas.vaultSearchQuery
                        onTextChanged: canvas.setVaultSearchQuery(text)
                        background: Rectangle { color: currentTheme.cardBg; radius: 5; border.color: currentTheme.border }
                    }
                    Button {
                        text: "+"
                        implicitWidth: 28; implicitHeight: 28
                        onClicked: newDocPopup.open()
                        background: Rectangle { color: currentTheme.accent; radius: 5 }
                        contentItem: Text { text: parent.text; color: "#FFFFFF"; font.pixelSize: 14; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    }
                }

                // Lista escrolable: Fijados al principio + Categorías virtuales (Personajes, Estudios, Pruebas)
                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    Layout.bottomMargin: 8
                    clip: true

                    Column {
                        width: vaultExpandedPanel.width - 20
                        spacing: 10

                        // Tarjetas fijadas (Arc Pinned Tabs)
                        Column {
                            width: parent.width
                            spacing: 5
                            visible: {
                                var list = canvas.vaultFilesModel
                                for (var i = 0; i < list.length; i++) if (list[i].pinned) return true
                                return false
                            }

                            Text { text: "Fijados al principio"; color: currentTheme.textSecondary; font.pixelSize: 10; font.bold: true }

                            Grid {
                                width: parent.width
                                columns: 2
                                spacing: 6
                                Repeater {
                                    model: canvas.vaultFilesModel
                                    delegate: Rectangle {
                                        visible: modelData.pinned
                                        width: visible ? (vaultExpandedPanel.width - 28) / 2 : 0
                                        height: visible ? 52 : 0
                                        radius: 7
                                        color: modelData.active ? currentTheme.accentSoft : currentTheme.cardBg
                                        border.color: modelData.active ? currentTheme.accent : (modelData.isSplit ? "#0284C7" : currentTheme.border)
                                        border.width: 1

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 6
                                            spacing: 2
                                            RowLayout {
                                                Layout.fillWidth: true
                                                Text {
                                                    text: modelData.name
                                                    color: currentTheme.textPrimary
                                                    font.pixelSize: 11
                                                    font.bold: Boolean(modelData.active)
                                                    elide: Text.ElideRight
                                                    Layout.fillWidth: true
                                                }
                                                Text {
                                                    text: "✕"
                                                    color: currentTheme.textSecondary
                                                    font.pixelSize: 10
                                                    MouseArea {
                                                        anchors.fill: parent; anchors.margins: -3
                                                        onClicked: canvas.toggleProjectPinned(modelData.path)
                                                    }
                                                }
                                            }
                                            RowLayout {
                                                Layout.fillWidth: true
                                                Text {
                                                    text: modelData.category
                                                    color: currentTheme.textSecondary
                                                    font.pixelSize: 9
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                }
                                                Text {
                                                    text: "⧉"
                                                    color: modelData.isSplit ? "#38BDF8" : currentTheme.textSecondary
                                                    font.pixelSize: 11
                                                    MouseArea {
                                                        anchors.fill: parent; anchors.margins: -3
                                                        onClicked: canvas.openSplitVaultFile(modelData.path)
                                                    }
                                                }
                                            }
                                        }

                                        MouseArea {
                                            anchors.fill: parent; z: -1
                                            onClicked: canvas.openVaultFile(modelData.path)
                                        }
                                    }
                                }
                            }

                            Rectangle { width: parent.width; height: 1; color: currentTheme.border }
                        }

                        // Categorías virtuales persistidas en workspace.json
                        Repeater {
                            model: ["Personajes", "Estudios", "Pruebas"]
                            delegate: Column {
                                id: catSection
                                width: parent.width
                                spacing: 4
                                readonly property string catName: modelData
                                visible: {
                                    var list = canvas.vaultFilesModel
                                    for (var i = 0; i < list.length; i++) {
                                        if (list[i].category === catName) return true
                                    }
                                    return false
                                }

                                RowLayout {
                                    width: parent.width
                                    Text { text: catSection.catName; color: currentTheme.textSecondary; font.pixelSize: 10; font.bold: true }
                                    Item { Layout.fillWidth: true }
                                }

                                Repeater {
                                    model: canvas.vaultFilesModel
                                    delegate: Rectangle {
                                        visible: modelData.category === catSection.catName
                                        width: catSection.width
                                        height: visible ? 40 : 0
                                        radius: 6
                                        color: modelData.active ? currentTheme.accentSoft : currentTheme.cardBg
                                        border.color: modelData.active ? currentTheme.accent : (modelData.isSplit ? "#0284C7" : "transparent")
                                        border.width: 1

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 8
                                            anchors.rightMargin: 6
                                            spacing: 4
                                            Column {
                                                Layout.fillWidth: true
                                                Text {
                                                    width: parent.width
                                                    text: modelData.name
                                                    color: currentTheme.textPrimary
                                                    font.pixelSize: 11
                                                    font.bold: Boolean(modelData.active)
                                                    elide: Text.ElideRight
                                                }
                                                Text {
                                                    width: parent.width
                                                    text: modelData.active ? "Vista 1" : (modelData.isSplit ? "Vista 2" : (modelData.modified + " · " + modelData.sizeKB + " KB"))
                                                    color: modelData.active ? currentTheme.textPrimary : (modelData.isSplit ? "#38BDF8" : currentTheme.textSecondary)
                                                    font.pixelSize: 9
                                                    elide: Text.ElideRight
                                                }
                                            }
                                            Text {
                                                text: "↑"
                                                color: currentTheme.textSecondary
                                                font.pixelSize: 11
                                                MouseArea {
                                                    anchors.fill: parent; anchors.margins: -3
                                                    onClicked: canvas.moveProjectVirtualOrder(modelData.path, -1)
                                                }
                                            }
                                            Rectangle {
                                                width: 16; height: 16; radius: 3
                                                color: currentTheme.panelBg
                                                Text { anchors.centerIn: parent; text: catSection.catName.charAt(0); color: currentTheme.textSecondary; font.pixelSize: 9 }
                                                MouseArea {
                                                    anchors.fill: parent
                                                    onClicked: canvas.cycleProjectCategory(modelData.path)
                                                }
                                            }
                                            Text {
                                                text: modelData.pinned ? "★" : "☆"
                                                color: modelData.pinned ? "#FBBF24" : currentTheme.textSecondary
                                                font.pixelSize: 11
                                                MouseArea {
                                                    anchors.fill: parent; anchors.margins: -3
                                                    onClicked: canvas.toggleProjectPinned(modelData.path)
                                                }
                                            }
                                            Text {
                                                text: "⧉"
                                                color: modelData.isSplit ? "#38BDF8" : currentTheme.textSecondary
                                                font.pixelSize: 11
                                                MouseArea {
                                                    anchors.fill: parent; anchors.margins: -3
                                                    onClicked: canvas.openSplitVaultFile(modelData.path)
                                                }
                                            }
                                        }

                                        MouseArea {
                                            anchors.fill: parent; z: -1
                                            onClicked: canvas.openVaultFile(modelData.path)
                                        }
                                    }
                                }
                            }
                        }

                        Text {
                            visible: canvas.vaultFilesModel.length === 0
                            width: parent.width
                            text: "Sin archivos .canvas aquí.\nPulsa + para crear uno."
                            color: currentTheme.textSecondary
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }

        // Borde colapsado vertical estilo Blender para Proyectos
        Rectangle {
            visible: !root.zenMode && !root.showVaultPanel
            Layout.preferredWidth: 26
            Layout.fillHeight: true
            color: currentTheme.panelBg
            Rectangle { anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: currentTheme.border }

            Item {
                anchors.centerIn: parent
                width: 20
                height: 120
                Text {
                    anchors.centerIn: parent
                    text: "◨  Proyectos"
                    color: currentTheme.textSecondary
                    font.pixelSize: 11
                    font.bold: true
                    rotation: -90
                }
            }
            MouseArea {
                anchors.fill: parent
                onClicked: root.showVaultPanel = true
            }
        }

        // ---------------------------------------------------------------------
        // 2. ZONA PRINCIPAL: PESTAÑAS OBSIDIAN ARRIBA + ESTUDIO + LIENZO(S)
        // ---------------------------------------------------------------------
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // BARRA ÚNICA OBSIDIAN DE CAPAS / HOJAS DE FLIPBOOK
            Rectangle {
                id: topTabsBar
                visible: !root.zenMode
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                color: currentTheme.tabStripBg
                z: 20

                Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: currentTheme.border; z: 0 }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    anchors.rightMargin: 8
                    anchors.topMargin: 5
                    spacing: 4
                    z: 2

                    // Breadcrumb de grupo o icono
                    Row {
                        visible: canvas.activeGroupId !== 0
                        spacing: 4
                        Layout.alignment: Qt.AlignVCenter
                        Button {
                            text: "Hojas"
                            implicitHeight: 24
                            onClicked: canvas.exitGroupView()
                            background: Rectangle { color: "transparent" }
                            contentItem: Text { text: parent.text; color: currentTheme.textSecondary; font.pixelSize: 11; font.underline: true; verticalAlignment: Text.AlignVCenter }
                        }
                        Text { text: "›"; color: currentTheme.textSecondary; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: canvas.activeGroupName; color: currentTheme.textPrimary; font.pixelSize: 11; font.bold: true; anchors.verticalCenter: parent.verticalCenter }
                    }

                    // Tira horizontal de pestañas Obsidian unidas abajo al lienzo
                    Flickable {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentWidth: obsidianTabsRow.implicitWidth
                        contentHeight: height
                        clip: false
                        boundsBehavior: Flickable.StopAtBounds

                        Row {
                            id: obsidianTabsRow
                            height: parent.height
                            spacing: 0

                            Repeater {
                                model: canvas.topLayerTabsModel
                                delegate: Item {
                                    id: layerTabRoot
                                    width: tabInnerRow.implicitWidth + 24
                                    height: obsidianTabsRow.height
                                    property bool editingName: false
                                    readonly property bool isAct: Boolean(modelData.active)

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: layerTabRoot.isAct ? 7 : 0
                                        color: layerTabRoot.isAct ? currentTheme.canvasBg : "transparent"
                                        border.color: layerTabRoot.isAct ? currentTheme.border : "transparent"
                                        border.width: layerTabRoot.isAct ? 1 : 0
                                    }

                                    // Funde el borde inferior de la pestaña activa con el espacio del lienzo
                                    Rectangle {
                                        visible: layerTabRoot.isAct
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        anchors.leftMargin: 1
                                        anchors.rightMargin: 1
                                        anchors.bottomMargin: -1
                                        height: 6
                                        color: currentTheme.canvasBg
                                    }

                                    // Separador sutil entre pestañas inactivas
                                    Rectangle {
                                        visible: !layerTabRoot.isAct
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 1
                                        height: 15
                                        color: currentTheme.border
                                    }

                                    Row {
                                        id: tabInnerRow
                                        anchors.centerIn: parent
                                        spacing: 6
                                        opacity: modelData.visible ? 1.0 : 0.48

                                        Image {
                                            visible: !modelData.isGroup
                                            width: 20; height: 14
                                            source: modelData.thumbUrl
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: false
                                            anchors.verticalCenter: parent.verticalCenter
                                        }

                                        Text {
                                            visible: !layerTabRoot.editingName
                                            text: (modelData.clipping ? "↳ " : "") + (modelData.isGroup ? "📁 " : "") + modelData.name + (modelData.locked ? " 🔒" : "")
                                            color: layerTabRoot.isAct ? currentTheme.textPrimary : currentTheme.textSecondary
                                            font.pixelSize: 11
                                            font.bold: layerTabRoot.isAct
                                            maximumLineCount: 1
                                            anchors.verticalCenter: parent.verticalCenter
                                        }

                                        TextField {
                                            id: inlineTabRename
                                            visible: layerTabRoot.editingName
                                            text: modelData.name
                                            implicitWidth: 94
                                            implicitHeight: 22
                                            font.pixelSize: 11
                                            padding: 2
                                            color: currentTheme.textPrimary
                                            background: Rectangle { color: currentTheme.panelBg; border.color: currentTheme.accent; radius: 3 }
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
                                            color: currentTheme.textSecondary
                                            font.pixelSize: 10
                                            anchors.verticalCenter: parent.verticalCenter
                                        }

                                        Text {
                                            text: modelData.visible ? "●" : "○"
                                            color: modelData.visible ? "#34D399" : currentTheme.textSecondary
                                            font.pixelSize: 10
                                            anchors.verticalCenter: parent.verticalCenter
                                            MouseArea {
                                                anchors.fill: parent; anchors.margins: -4
                                                onClicked: canvas.toggleLayerVisible(modelData.id)
                                            }
                                        }

                                        Text {
                                            visible: layerTabRoot.isAct && !modelData.isGroup
                                            text: "▾"
                                            color: currentTheme.textSecondary
                                            font.pixelSize: 10
                                            anchors.verticalCenter: parent.verticalCenter
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent; z: -1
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

                            // Botón + pegado a la última pestaña exactamente como Obsidian
                            Item {
                                width: 30; height: obsidianTabsRow.height
                                Text {
                                    anchors.centerIn: parent
                                    text: "+"
                                    color: addSheetMa.containsMouse ? currentTheme.textPrimary : currentTheme.textSecondary
                                    font.pixelSize: 15
                                    font.bold: true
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

                    // Controles Flipbook (animación sobre hojas) + Árbol + Split + Tema + Zen + Ctrl+K
                    Row {
                        spacing: 4
                        Layout.alignment: Qt.AlignVCenter

                        Button {
                            text: "↶"; enabled: canvas.canUndo
                            implicitWidth: 24; implicitHeight: 25
                            onClicked: canvas.undo()
                            background: Rectangle { color: currentTheme.cardBg; radius: 4; opacity: parent.enabled ? 1 : 0.4 }
                            contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }
                        Button {
                            text: "↷"; enabled: canvas.canRedo
                            implicitWidth: 24; implicitHeight: 25
                            onClicked: canvas.redo()
                            background: Rectangle { color: currentTheme.cardBg; radius: 4; opacity: parent.enabled ? 1 : 0.4 }
                            contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }

                        Button {
                            text: canvas.flipbookMode ? "Flipbook: ON" : "Flipbook"
                            implicitHeight: 25
                            onClicked: canvas.toggleFlipbookMode()
                            background: Rectangle { color: canvas.flipbookMode ? currentTheme.accentSoft : currentTheme.cardBg; radius: 4; border.color: canvas.flipbookMode ? currentTheme.accent : currentTheme.border }
                            contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }

                        Button {
                            visible: canvas.flipbookMode
                            text: canvas.flipbookPlaying ? "Pausa" : "Play"
                            implicitHeight: 25
                            onClicked: canvas.toggleFlipbookPlay()
                            background: Rectangle { color: currentTheme.accent; radius: 4 }
                            contentItem: Text { text: parent.text; color: "#FFFFFF"; font.pixelSize: 10; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }
                        Button {
                            visible: canvas.flipbookMode
                            text: "Cebolla"
                            implicitHeight: 25
                            onClicked: canvas.toggleOnionSkin()
                            background: Rectangle { color: canvas.onionSkin ? currentTheme.accentSoft : currentTheme.cardBg; radius: 4; border.color: canvas.onionSkin ? currentTheme.accent : currentTheme.border }
                            contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }
                        Button {
                            visible: canvas.flipbookMode
                            text: canvas.flipbookFps + "fps"
                            implicitHeight: 25
                            onClicked: canvas.cycleFlipbookFps()
                            background: Rectangle { color: currentTheme.cardBg; radius: 4; border.color: currentTheme.border }
                            contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }

                        Button {
                            text: "Árbol"
                            implicitHeight: 25
                            onClicked: root.showLayerTreeDrawer = !root.showLayerTreeDrawer
                            background: Rectangle { color: root.showLayerTreeDrawer ? currentTheme.accentSoft : currentTheme.cardBg; radius: 4; border.color: root.showLayerTreeDrawer ? currentTheme.accent : currentTheme.border }
                            contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }

                        Button {
                            text: "⧉"
                            implicitWidth: 26; implicitHeight: 25
                            onClicked: canvas.toggleSplitDuplicate()
                            background: Rectangle { color: canvas.isSplitOpen ? currentTheme.accentSoft : currentTheme.cardBg; radius: 4; border.color: canvas.isSplitOpen ? currentTheme.accent : currentTheme.border }
                            contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 11; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }

                        Button {
                            text: currentTheme.name
                            implicitHeight: 25
                            onClicked: root.themeIndex = (root.themeIndex + 1) % root.themes.length
                            background: Rectangle { color: currentTheme.cardBg; radius: 4; border.color: currentTheme.border }
                            contentItem: Text { text: parent.text; color: currentTheme.textSecondary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }

                        Button {
                            text: "Zen"
                            implicitHeight: 25
                            onClicked: root.zenMode = true
                            background: Rectangle { color: currentTheme.cardBg; radius: 4; border.color: currentTheme.border }
                            contentItem: Text { text: parent.text; color: currentTheme.textSecondary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }

                        Button {
                            text: "Ctrl+K"
                            implicitHeight: 25
                            onClicked: root.openCommandPalette()
                            background: Rectangle { color: currentTheme.accent; radius: 4 }
                            contentItem: Text { text: parent.text; color: "#FFFFFF"; font.pixelSize: 10; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        }
                    }
                }
            }

            // ZONA INFERIOR: ESTUDIO COLAPSABLE (BLENDER) + LIENZO PRINCIPAL + SPLIT + ÁRBOL
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // DOCK DE ARTISTA ESTILO BLENDER EXPANDIDO
                Rectangle {
                    id: artistDockExpanded
                    visible: !root.zenMode && root.showToolsDock
                    Layout.preferredWidth: 258
                    Layout.fillHeight: true
                    color: currentTheme.panelBg

                    Rectangle { anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: currentTheme.border }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        Item {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 8
                                Text { text: "Estudio"; color: currentTheme.textPrimary; font.pixelSize: 12; font.bold: true; Layout.fillWidth: true }
                                Button {
                                    text: "◧"
                                    implicitWidth: 24; implicitHeight: 22
                                    onClicked: root.showToolsDock = false
                                    background: Rectangle { color: parent.hovered ? currentTheme.cardHover : "transparent"; radius: 4 }
                                    contentItem: Text { text: parent.text; color: currentTheme.textSecondary; font.pixelSize: 11; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                }
                            }
                            Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: currentTheme.border }
                        }

                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.margins: 8
                            clip: true

                            Column {
                                width: artistDockExpanded.width - 20
                                spacing: 8

                                // ACORDEÓN 1: PINTURA Y PIGMENTO
                                Rectangle {
                                    width: parent.width
                                    height: sec1Col.implicitHeight
                                    radius: 6
                                    color: currentTheme.cardBg
                                    border.color: currentTheme.border

                                    Column {
                                        id: sec1Col
                                        width: parent.width

                                        Rectangle {
                                            width: parent.width; height: 28; radius: 6
                                            color: currentTheme.panelBg
                                            RowLayout {
                                                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 6
                                                Text { text: (root.secColorOpen ? "▾ " : "▸ ") + "Pintura y Pigmento"; color: currentTheme.textPrimary; font.pixelSize: 11; font.bold: true; Layout.fillWidth: true }
                                                Button {
                                                    text: canvas.eyedropperMode ? "Gotero: ON" : "Gotero (I)"
                                                    implicitHeight: 20
                                                    onClicked: canvas.setEyedropperMode(!canvas.eyedropperMode)
                                                    background: Rectangle { color: canvas.eyedropperMode ? "#0284C7" : currentTheme.cardBg; radius: 4; border.color: currentTheme.border }
                                                    contentItem: Text { text: parent.text; color: canvas.eyedropperMode ? "#FFFFFF" : currentTheme.textPrimary; font.pixelSize: 9; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                                }
                                            }
                                            MouseArea { anchors.fill: parent; z: -1; onClicked: root.secColorOpen = !root.secColorOpen }
                                        }

                                        Column {
                                            visible: root.secColorOpen
                                            width: parent.width
                                            padding: 8
                                            spacing: 8

                                            Row {
                                                width: parent.width - 16
                                                spacing: 8

                                                // Anillo HSV + Cuadro SV
                                                Item {
                                                    width: 120; height: 120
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
                                                        width: 64; height: 64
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
                                                            width: 9; height: 9; radius: 5
                                                            color: "transparent"
                                                            border.color: root.currentVal < 0.5 ? "#FFFFFF" : "#000000"
                                                            border.width: 2
                                                            x: Math.max(0, Math.min(parent.width - 9, root.currentSat * parent.width - 4))
                                                            y: Math.max(0, Math.min(parent.height - 9, (1.0 - root.currentVal) * parent.height - 4))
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

                                                // Opacidad y Flujo anidados directamente al color
                                                Column {
                                                    width: parent.width - 128
                                                    spacing: 5
                                                    Rectangle {
                                                        width: parent.width; height: 26; radius: 5
                                                        color: canvas.brushColor
                                                        border.color: currentTheme.border
                                                        Text {
                                                            anchors.centerIn: parent
                                                            text: canvas.brushColor.toString().toUpperCase()
                                                            color: root.currentVal < 0.55 ? "#FFFFFF" : "#111827"
                                                            font.pixelSize: 10; font.bold: true
                                                        }
                                                    }
                                                    RowLayout {
                                                        width: parent.width
                                                        Text { text: "Opacidad"; color: currentTheme.textSecondary; font.pixelSize: 10 }
                                                        Item { Layout.fillWidth: true }
                                                        Text { text: Math.round(canvas.brushOpacity * 100) + "%"; color: currentTheme.textPrimary; font.pixelSize: 10; font.bold: true }
                                                    }
                                                    Slider { width: parent.width; implicitHeight: 16; from: 0.05; to: 1.0; value: canvas.brushOpacity; onMoved: canvas.setBrushOpacity(value) }
                                                    RowLayout {
                                                        width: parent.width
                                                        Text { text: "Flujo"; color: currentTheme.textSecondary; font.pixelSize: 10 }
                                                        Item { Layout.fillWidth: true }
                                                        Text { text: Math.round(canvas.brushFlow * 100) + "%"; color: currentTheme.textPrimary; font.pixelSize: 10; font.bold: true }
                                                    }
                                                    Slider { width: parent.width; implicitHeight: 16; from: 0.05; to: 1.0; value: canvas.brushFlow; onMoved: canvas.setBrushFlow(value) }
                                                }
                                            }

                                            // Historial de pigmentos usados
                                            Grid {
                                                columns: 6
                                                spacing: 4
                                                Repeater {
                                                    model: canvas.colorHistory
                                                    delegate: Rectangle {
                                                        width: 34; height: 18; radius: 4
                                                        color: modelData
                                                        border.color: (canvas.brushColor.toString().toLowerCase() === modelData.toLowerCase()) ? "#FFFFFF" : currentTheme.border
                                                        border.width: (canvas.brushColor.toString().toLowerCase() === modelData.toLowerCase()) ? 2 : 1
                                                        MouseArea { anchors.fill: parent; onClicked: canvas.setBrushColorHex(modelData) }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }

                                // ACORDEÓN 2: GODET DE MEZCLA REAL
                                Rectangle {
                                    width: parent.width
                                    height: sec2Col.implicitHeight
                                    radius: 6
                                    color: currentTheme.cardBg
                                    border.color: currentTheme.border

                                    Column {
                                        id: sec2Col
                                        width: parent.width

                                        Rectangle {
                                            width: parent.width; height: 28; radius: 6
                                            color: currentTheme.panelBg
                                            RowLayout {
                                                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                                                Text { text: (root.secGodetOpen ? "▾ " : "▸ ") + "Godet de Mezcla"; color: currentTheme.textPrimary; font.pixelSize: 11; font.bold: true; Layout.fillWidth: true }
                                                Text {
                                                    text: "Limpiar"
                                                    color: currentTheme.textSecondary
                                                    font.pixelSize: 10
                                                    font.underline: true
                                                    MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: mixingPad.resetPalettePool() }
                                                }
                                            }
                                            MouseArea { anchors.fill: parent; z: -1; onClicked: root.secGodetOpen = !root.secGodetOpen }
                                        }

                                        Column {
                                            visible: root.secGodetOpen
                                            width: parent.width
                                            padding: 8
                                            spacing: 6

                                            Rectangle {
                                                width: parent.width - 16
                                                height: 92
                                                radius: 6
                                                color: "#2E3038"
                                                border.color: currentTheme.border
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
                                                width: parent.width - 16
                                                spacing: 4
                                                Button {
                                                    Layout.fillWidth: true; implicitHeight: 22
                                                    text: mixingPad.pickMode ? "Tomando..." : "Tomar mezcla"
                                                    onClicked: mixingPad.pickMode = !mixingPad.pickMode
                                                    background: Rectangle { color: mixingPad.pickMode ? "#0284C7" : currentTheme.panelBg; radius: 4; border.color: currentTheme.border }
                                                    contentItem: Text { text: parent.text; color: mixingPad.pickMode ? "#FFFFFF" : currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                                }
                                                Button {
                                                    implicitHeight: 22; text: "+ Color"
                                                    onClicked: mixingPad.depositActiveColor()
                                                    background: Rectangle { color: currentTheme.panelBg; radius: 4; border.color: currentTheme.border }
                                                    contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                                }
                                            }
                                        }
                                    }
                                }

                                // ACORDEÓN 3: HERRAMIENTA (PINCEL v2 + .MYB / .GBR)
                                Rectangle {
                                    width: parent.width
                                    height: sec3Col.implicitHeight
                                    radius: 6
                                    color: currentTheme.cardBg
                                    border.color: currentTheme.border

                                    Column {
                                        id: sec3Col
                                        width: parent.width

                                        Rectangle {
                                            width: parent.width; height: 28; radius: 6
                                            color: currentTheme.panelBg
                                            RowLayout {
                                                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                                                Text { text: (root.secBrushOpen ? "▾ " : "▸ ") + "Herramienta (Pincel)"; color: currentTheme.textPrimary; font.pixelSize: 11; font.bold: true; Layout.fillWidth: true }
                                            }
                                            MouseArea { anchors.fill: parent; onClicked: root.secBrushOpen = !root.secBrushOpen }
                                        }

                                        Column {
                                            visible: root.secBrushOpen
                                            width: parent.width
                                            padding: 8
                                            spacing: 6

                                            Grid {
                                                width: parent.width - 16
                                                columns: 2
                                                spacing: 5
                                                Repeater {
                                                    model: canvas.presetsModel
                                                    delegate: Button {
                                                        width: (artistDockExpanded.width - 42) / 2
                                                        height: 27
                                                        text: modelData.name
                                                        onClicked: canvas.selectPreset(modelData.index)
                                                        background: Rectangle {
                                                            radius: 5
                                                            color: (!canvas.eraserMode && canvas.activePresetIndex === modelData.index) ? currentTheme.accent : currentTheme.panelBg
                                                            border.color: (!canvas.eraserMode && canvas.activePresetIndex === modelData.index) ? currentTheme.accent : currentTheme.border
                                                        }
                                                        contentItem: Text {
                                                            text: parent.text
                                                            color: (!canvas.eraserMode && canvas.activePresetIndex === modelData.index) ? "#FFFFFF" : currentTheme.textPrimary
                                                            font.pixelSize: 10
                                                            font.bold: (!canvas.eraserMode && canvas.activePresetIndex === modelData.index)
                                                            elide: Text.ElideRight
                                                            horizontalAlignment: Text.AlignHCenter
                                                            verticalAlignment: Text.AlignVCenter
                                                        }
                                                    }
                                                }
                                            }

                                            RowLayout {
                                                width: parent.width - 16
                                                spacing: 4
                                                Button {
                                                    Layout.fillWidth: true; implicitHeight: 24
                                                    text: "+ Importar .myb / .gbr"
                                                    onClicked: canvas.importBrushWithDialog()
                                                    background: Rectangle { color: currentTheme.panelBg; radius: 4; border.color: currentTheme.border }
                                                    contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                                }
                                                Button {
                                                    implicitHeight: 24; text: "Info"
                                                    onClicked: canvas.showActiveBrushReport()
                                                    background: Rectangle { color: currentTheme.panelBg; radius: 4; border.color: currentTheme.border }
                                                    contentItem: Text { text: parent.text; color: currentTheme.textSecondary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                                }
                                            }

                                            Button {
                                                width: parent.width - 16
                                                height: 25
                                                text: canvas.eraserMode ? "Borrador activo (E)" : "Borrador (E)"
                                                onClicked: canvas.setEraserMode(!canvas.eraserMode)
                                                background: Rectangle { radius: 5; color: canvas.eraserMode ? "#BE185D" : currentTheme.panelBg; border.color: canvas.eraserMode ? "#BE185D" : currentTheme.border }
                                                contentItem: Text { text: parent.text; color: canvas.eraserMode ? "#FFFFFF" : currentTheme.textPrimary; font.pixelSize: 10; font.bold: canvas.eraserMode; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                            }

                                            RowLayout {
                                                width: parent.width - 16
                                                Text { text: "Tamaño"; color: currentTheme.textSecondary; font.pixelSize: 10 }
                                                Item { Layout.fillWidth: true }
                                                Text { text: Math.round(canvas.brushSizePx) + " px"; color: currentTheme.textPrimary; font.pixelSize: 10; font.bold: true }
                                            }
                                            Slider { width: parent.width - 16; implicitHeight: 16; from: 1; to: 220; value: canvas.brushSizePx; onMoved: canvas.setBrushSize(value) }

                                            RowLayout {
                                                width: parent.width - 16
                                                Text { text: "Dureza"; color: currentTheme.textSecondary; font.pixelSize: 10 }
                                                Item { Layout.fillWidth: true }
                                                Text { text: Math.round(canvas.brushHardness * 100) + "%"; color: currentTheme.textPrimary; font.pixelSize: 10; font.bold: true }
                                            }
                                            Slider { width: parent.width - 16; implicitHeight: 16; from: 0.02; to: 1.0; value: canvas.brushHardness; onMoved: canvas.setBrushHardness(value) }
                                        }
                                    }
                                }

                                // ACORDEÓN 4: PAPEL / SUPERFICIE FÍSICA ANCLADA (Doc 05)
                                Rectangle {
                                    width: parent.width
                                    height: sec4Col.implicitHeight
                                    radius: 6
                                    color: currentTheme.cardBg
                                    border.color: currentTheme.border

                                    Column {
                                        id: sec4Col
                                        width: parent.width

                                        Rectangle {
                                            width: parent.width; height: 28; radius: 6
                                            color: currentTheme.panelBg
                                            RowLayout {
                                                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                                                Text { text: (root.secSurfaceOpen ? "▾ " : "▸ ") + "Papel / Superficie"; color: currentTheme.textPrimary; font.pixelSize: 11; font.bold: true; Layout.fillWidth: true }
                                            }
                                            MouseArea { anchors.fill: parent; onClicked: root.secSurfaceOpen = !root.secSurfaceOpen }
                                        }

                                        Column {
                                            visible: root.secSurfaceOpen
                                            width: parent.width
                                            padding: 8
                                            spacing: 6

                                            Grid {
                                                width: parent.width - 16
                                                columns: 2
                                                spacing: 5
                                                Repeater {
                                                    model: [
                                                        { label: "Liso", sType: 0 },
                                                        { label: "Bristol Fino", sType: 1 },
                                                        { label: "Acuarela", sType: 2 },
                                                        { label: "Lienzo Lino", sType: 3 },
                                                        { label: "Carboncillo", sType: 4 }
                                                    ]
                                                    delegate: Button {
                                                        width: (artistDockExpanded.width - 42) / 2
                                                        height: 25
                                                        text: modelData.label
                                                        onClicked: canvas.setPaperSurface(modelData.sType)
                                                        background: Rectangle {
                                                            radius: 4
                                                            color: canvas.paperSurfaceType === modelData.sType ? currentTheme.accent : currentTheme.panelBg
                                                            border.color: canvas.paperSurfaceType === modelData.sType ? currentTheme.accent : currentTheme.border
                                                        }
                                                        contentItem: Text {
                                                            text: parent.text
                                                            color: canvas.paperSurfaceType === modelData.sType ? "#FFFFFF" : currentTheme.textPrimary
                                                            font.pixelSize: 10
                                                            horizontalAlignment: Text.AlignHCenter
                                                            verticalAlignment: Text.AlignVCenter
                                                        }
                                                    }
                                                }
                                            }

                                            RowLayout {
                                                width: parent.width - 16
                                                Text { text: "Escala grano"; color: currentTheme.textSecondary; font.pixelSize: 10 }
                                                Item { Layout.fillWidth: true }
                                                Text { text: canvas.paperGrainScale.toFixed(1) + "×"; color: currentTheme.textPrimary; font.pixelSize: 10; font.bold: true }
                                            }
                                            Slider { width: parent.width - 16; implicitHeight: 16; from: 0.5; to: 3.0; stepSize: 0.1; value: canvas.paperGrainScale; onMoved: canvas.setPaperGrainScale(value) }

                                            RowLayout {
                                                width: parent.width - 16
                                                Text { text: "Relieve"; color: currentTheme.textSecondary; font.pixelSize: 10 }
                                                Item { Layout.fillWidth: true }
                                                Text { text: Math.round(canvas.paperGrainStrength * 100) + "%"; color: currentTheme.textPrimary; font.pixelSize: 10; font.bold: true }
                                            }
                                            Slider { width: parent.width - 16; implicitHeight: 16; from: 0.0; to: 1.0; value: canvas.paperGrainStrength; onMoved: canvas.setPaperGrainStrength(value) }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Borde colapsado vertical estilo Blender para Pintura y Pincel
                Rectangle {
                    visible: !root.zenMode && !root.showToolsDock
                    Layout.preferredWidth: 26
                    Layout.fillHeight: true
                    color: currentTheme.panelBg
                    Rectangle { anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: currentTheme.border }

                    Item {
                        anchors.centerIn: parent
                        width: 20
                        height: 150
                        Text {
                            anchors.centerIn: parent
                            text: "🎨  Pintura y Pincel"
                            color: currentTheme.textSecondary
                            font.pixelSize: 11
                            font.bold: true
                            rotation: -90
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.showToolsDock = true
                    }
                }

                // LIENZO PRINCIPAL TOTALMENTE DESPEJADO (CERO BARRAS INFERIORES)
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    CanvasViewportItem {
                        id: canvas
                        objectName: "canvasViewport"
                        anchors.fill: parent
                    }

                    // Guías geométricas de reglas (Doc 06)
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
                                ctx.strokeStyle = s.primary ? "rgba(56, 189, 248, 0.85)" : "rgba(56, 189, 248, 0.35)"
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
                            ctx.fillStyle = "rgba(124, 58, 237, 0.85)"
                            ctx.fill()
                            ctx.strokeStyle = "#FFFFFF"
                            ctx.lineWidth = 1.5
                            ctx.stroke()
                        }
                    }

                    // Título discreto sobre el espacio vacío arriba a la izquierda (sin competir con reglas)
                    Column {
                        visible: !root.zenMode
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.topMargin: 12
                        anchors.leftMargin: 16
                        spacing: 1
                        z: 5
                        Text {
                            text: canvas.documentName + (canvas.hasUnsavedChanges ? " *" : "")
                            color: currentTheme.textPrimary
                            opacity: 0.72
                            font.pixelSize: 12
                            font.bold: true
                        }
                        Text {
                            text: canvas.activeLayerName + (canvas.flipbookMode ? " · Flipbook" : "")
                            color: currentTheme.textSecondary
                            opacity: 0.65
                            font.pixelSize: 11
                        }
                    }

                    // Arriba a la derecha: Docker colapsable Reglas ▾ + Controles compactos de Cámara
                    Column {
                        visible: !root.zenMode
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.topMargin: 10
                        anchors.rightMargin: 12
                        spacing: 6
                        z: 10

                        Row {
                            anchors.right: parent.right
                            spacing: 6

                            Button {
                                text: (canvas.rulerType === 0 ? "Reglas" : (canvas.rulerType === 1 ? "Lineal" : (canvas.rulerType === 2 ? "Paralelas" : (canvas.rulerType === 3 ? "Elipse" : "Simetría")))) + (root.rulerDockerOpen ? " ▾" : " ▸")
                                implicitHeight: 26
                                onClicked: root.rulerDockerOpen = !root.rulerDockerOpen
                                background: Rectangle {
                                    color: (canvas.rulerType !== 0 || root.rulerDockerOpen) ? currentTheme.accentSoft : currentTheme.panelBg
                                    border.color: (canvas.rulerType !== 0 || root.rulerDockerOpen) ? currentTheme.accent : currentTheme.border
                                    radius: 6
                                }
                                contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 11; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                            }

                            Rectangle {
                                height: 26
                                width: camStripRow.implicitWidth + 12
                                radius: 6
                                color: currentTheme.panelBg
                                border.color: currentTheme.border

                                Row {
                                    id: camStripRow
                                    anchors.centerIn: parent
                                    spacing: 6

                                    Text {
                                        text: canvas.panMode ? "Mano:ON" : "Mano"
                                        color: canvas.panMode ? "#38BDF8" : currentTheme.textSecondary
                                        font.pixelSize: 10
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: canvas.setPanMode(!canvas.panMode) }
                                    }
                                    Text {
                                        text: "⇄"
                                        color: canvas.mirrorView ? currentTheme.accent : currentTheme.textPrimary
                                        font.pixelSize: 12
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: canvas.setMirrorView(!canvas.mirrorView) }
                                    }
                                    Text {
                                        text: "−"
                                        color: currentTheme.textSecondary
                                        font.pixelSize: 12
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -4; onClicked: canvas.setZoom(canvas.zoom * 0.85) }
                                    }
                                    Text {
                                        text: Math.round(canvas.zoom * 100) + "%"
                                        color: currentTheme.textPrimary
                                        font.pixelSize: 10
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Text {
                                        text: "+"
                                        color: currentTheme.textSecondary
                                        font.pixelSize: 12
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -4; onClicked: canvas.setZoom(canvas.zoom * 1.18) }
                                    }
                                    Text {
                                        text: "↺"
                                        color: currentTheme.textSecondary
                                        font.pixelSize: 11
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: canvas.rotationDeg = canvas.rotationDeg - 15 }
                                    }
                                    Text {
                                        text: "↻"
                                        color: currentTheme.textSecondary
                                        font.pixelSize: 11
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: canvas.rotationDeg = canvas.rotationDeg + 15 }
                                    }
                                    Text {
                                        text: "Centrar"
                                        color: currentTheme.textSecondary
                                        font.pixelSize: 10
                                        anchors.verticalCenter: parent.verticalCenter
                                        MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: canvas.resetCamera() }
                                    }
                                }
                            }
                        }

                        // Cuerpo desplegable flotante del docker de Reglas
                        Rectangle {
                            visible: root.rulerDockerOpen
                            anchors.right: parent.right
                            width: 224
                            height: rulerDockerCol.implicitHeight + 16
                            radius: 8
                            color: currentTheme.panelBg
                            border.color: currentTheme.border

                            Column {
                                id: rulerDockerCol
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 7

                                RowLayout {
                                    width: parent.width
                                    Text { text: "Reglas y Geometría"; color: currentTheme.textPrimary; font.pixelSize: 11; font.bold: true; Layout.fillWidth: true }
                                    Text {
                                        text: "✕"
                                        color: currentTheme.textSecondary
                                        font.pixelSize: 11
                                        MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: root.rulerDockerOpen = false }
                                    }
                                }

                                Grid {
                                    width: parent.width
                                    columns: 2
                                    spacing: 5
                                    Repeater {
                                        model: [
                                            { label: "Sin regla", rType: 0 },
                                            { label: "Lineal", rType: 1 },
                                            { label: "Paralelas", rType: 2 },
                                            { label: "Elipse", rType: 3 },
                                            { label: "Simetría", rType: 4 }
                                        ]
                                        delegate: Button {
                                            width: 101; height: 24
                                            text: modelData.label
                                            onClicked: canvas.setRulerType(modelData.rType)
                                            background: Rectangle {
                                                radius: 4
                                                color: canvas.rulerType === modelData.rType ? currentTheme.accent : currentTheme.cardBg
                                                border.color: canvas.rulerType === modelData.rType ? currentTheme.accent : currentTheme.border
                                            }
                                            contentItem: Text {
                                                text: parent.text
                                                color: canvas.rulerType === modelData.rType ? "#FFFFFF" : currentTheme.textPrimary
                                                font.pixelSize: 10
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                        }
                                    }
                                }

                                Column {
                                    visible: canvas.rulerType !== 0
                                    width: parent.width
                                    spacing: 4

                                    RowLayout {
                                        width: parent.width
                                        Text { text: "Ángulo"; color: currentTheme.textSecondary; font.pixelSize: 10 }
                                        Item { Layout.fillWidth: true }
                                        Text { text: Math.round(canvas.rulerAngleDeg) + "°"; color: currentTheme.textPrimary; font.pixelSize: 10; font.bold: true }
                                    }
                                    Slider { width: parent.width; implicitHeight: 16; from: -180; to: 180; stepSize: 5; value: canvas.rulerAngleDeg; onMoved: canvas.setRulerAngleDeg(value) }

                                    RowLayout {
                                        visible: canvas.rulerType === 4
                                        width: parent.width
                                        Text { text: "Ejes simetría"; color: currentTheme.textSecondary; font.pixelSize: 10; Layout.fillWidth: true }
                                        Button { text: "-"; implicitWidth: 22; implicitHeight: 20; onClicked: canvas.setRulerSymmetryAxes(canvas.rulerSymmetryAxes - 1) }
                                        Text { text: canvas.rulerSymmetryAxes; color: currentTheme.textPrimary; font.pixelSize: 11; font.bold: true }
                                        Button { text: "+"; implicitWidth: 22; implicitHeight: 20; onClicked: canvas.setRulerSymmetryAxes(canvas.rulerSymmetryAxes + 1) }
                                    }

                                    Button {
                                        width: parent.width; implicitHeight: 24
                                        text: "Centrar ancla aquí"
                                        onClicked: canvas.centerRulerInView()
                                        background: Rectangle { color: currentTheme.cardBg; radius: 4; border.color: currentTheme.border }
                                        contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                    }
                                }
                            }
                        }
                    }

                    // Botón flotante mínimo en Modo Concentración (Zen Tab)
                    Button {
                        visible: root.zenMode
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: 12
                        z: 20
                        text: "Salir Zen (Tab)"
                        opacity: 0.8
                        onClicked: root.zenMode = false
                        background: Rectangle { color: currentTheme.panelBg; radius: 6; border.color: currentTheme.border }
                        contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 11; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    }
                }

                // VISTA DIVIDIDA / DUPLICADA (comparte la misma RAM del CanvasDocument)
                Item {
                    id: splitViewportContainer
                    visible: !root.zenMode && canvas.isSplitOpen
                    Layout.preferredWidth: Math.round(root.width * 0.34)
                    Layout.fillHeight: true
                    clip: true

                    Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: currentTheme.border; z: 5 }

                    CanvasViewportItem {
                        id: canvasSplit
                        anchors.fill: parent
                    }

                    Rectangle {
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 10
                        height: 28
                        radius: 6
                        color: currentTheme.panelBg
                        border.color: currentTheme.border
                        z: 10

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 6
                            Text {
                                text: (canvas.isDuplicateSplit ? "Vista duplicada · " : "Referencia · ") + canvas.splitTitle
                                color: currentTheme.textPrimary
                                font.pixelSize: 11
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: "⇄"
                                color: canvasSplit.mirrorView ? currentTheme.accent : currentTheme.textSecondary
                                font.pixelSize: 12
                                MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: canvasSplit.setMirrorView(!canvasSplit.mirrorView) }
                            }
                            Text {
                                text: Math.round(canvasSplit.zoom * 100) + "%"
                                color: currentTheme.textSecondary
                                font.pixelSize: 10
                            }
                            Text {
                                text: "Centrar"
                                color: currentTheme.textSecondary
                                font.pixelSize: 10
                                MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: canvasSplit.resetCamera() }
                            }
                            Text {
                                text: "✕"
                                color: currentTheme.textSecondary
                                font.pixelSize: 11
                                MouseArea { anchors.fill: parent; anchors.margins: -4; onClicked: canvas.closeSplitView() }
                            }
                        }
                    }
                }

                // PANEL DERECHO OPCIONAL: ÁRBOL DE CAPAS (oculto hasta pulsar "Árbol")
                Rectangle {
                    id: layerTreeDrawer
                    visible: !root.zenMode && root.showLayerTreeDrawer
                    Layout.preferredWidth: 274
                    Layout.fillHeight: true
                    color: currentTheme.panelBg

                    Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 1; color: currentTheme.border }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 7

                        RowLayout {
                            Layout.fillWidth: true
                            Text { text: "ÁRBOL DE CAPAS"; color: currentTheme.textSecondary; font.pixelSize: 10; font.bold: true }
                            Item { Layout.fillWidth: true }
                            Button {
                                text: "+ Hoja"; implicitHeight: 23
                                onClicked: canvas.addLayer()
                                background: Rectangle { color: currentTheme.accent; radius: 4 }
                                contentItem: Text { text: parent.text; color: "#FFFFFF"; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                            }
                            Button {
                                text: "+ Grupo"; implicitHeight: 23
                                onClicked: canvas.addGroup()
                                background: Rectangle { color: currentTheme.cardBg; radius: 4 }
                                contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                            }
                            Button {
                                text: "Dup"; implicitHeight: 23
                                onClicked: canvas.duplicateActiveLayer()
                                background: Rectangle { color: currentTheme.cardBg; radius: 4 }
                                contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            TextField {
                                Layout.fillWidth: true; implicitHeight: 25
                                placeholderText: "Buscar hoja / capa..."
                                placeholderTextColor: currentTheme.textSecondary
                                color: currentTheme.textPrimary
                                font.pixelSize: 11
                                text: canvas.layerSearchQuery
                                onTextChanged: canvas.setLayerSearchQuery(text)
                                background: Rectangle { color: currentTheme.cardBg; radius: 4; border.color: currentTheme.border }
                            }
                            Button {
                                text: canvas.layerFilterMode === "all" ? "Todas" : (canvas.layerFilterMode === "visible" ? "Vis" : "Bloq")
                                implicitHeight: 25
                                onClicked: {
                                    if (canvas.layerFilterMode === "all") canvas.setLayerFilterMode("visible")
                                    else if (canvas.layerFilterMode === "visible") canvas.setLayerFilterMode("locked")
                                    else canvas.setLayerFilterMode("all")
                                }
                                background: Rectangle { color: currentTheme.cardBg; radius: 4 }
                                contentItem: Text { text: parent.text; color: currentTheme.textSecondary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                            }
                        }

                        ListView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 5
                            model: canvas.layersModel
                            delegate: Rectangle {
                                width: ListView.view.width
                                height: 60
                                radius: 6
                                color: modelData.active ? currentTheme.accentSoft : currentTheme.cardBg
                                border.color: modelData.active ? currentTheme.accent : currentTheme.border
                                property bool editingRowName: false

                                Column {
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    anchors.leftMargin: 6 + modelData.depth * 14
                                    spacing: 4

                                    RowLayout {
                                        width: parent.width
                                        spacing: 4
                                        Button {
                                            visible: modelData.isGroup
                                            text: modelData.expanded ? "▾" : "▸"
                                            implicitWidth: 18; implicitHeight: 20
                                            onClicked: canvas.toggleLayerExpanded(modelData.id)
                                            background: Rectangle { color: "transparent" }
                                            contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 11; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                        }
                                        Button {
                                            text: modelData.visible ? "👁" : "—"
                                            implicitWidth: 22; implicitHeight: 20
                                            onClicked: canvas.toggleLayerVisible(modelData.id)
                                            background: Rectangle { color: currentTheme.canvasBg; radius: 3 }
                                            contentItem: Text { text: parent.text; color: modelData.visible ? "#34D399" : currentTheme.textSecondary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                        }
                                        Image {
                                            visible: !modelData.isGroup
                                            width: 24; height: 16
                                            source: modelData.thumbUrl
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: false
                                        }
                                        Text {
                                            visible: !editingRowName
                                            Layout.fillWidth: true
                                            text: (modelData.clipping ? "↳ " : "") + modelData.name
                                            color: currentTheme.textPrimary
                                            font.pixelSize: 11
                                            font.bold: Boolean(modelData.active)
                                            elide: Text.ElideRight
                                        }
                                        TextField {
                                            id: rowRenameField
                                            visible: editingRowName
                                            Layout.fillWidth: true; implicitHeight: 20
                                            text: modelData.name
                                            font.pixelSize: 11; padding: 2
                                            color: currentTheme.textPrimary
                                            background: Rectangle { color: currentTheme.canvasBg; border.color: currentTheme.accent; radius: 3 }
                                            onAccepted: { canvas.renameLayer(modelData.id, text); editingRowName = false }
                                            onActiveFocusChanged: { if (!activeFocus && editingRowName) { canvas.renameLayer(modelData.id, text); editingRowName = false } }
                                        }
                                        Button {
                                            text: modelData.blendMode
                                            implicitHeight: 20
                                            onClicked: canvas.cycleLayerBlendMode(modelData.id)
                                            background: Rectangle { color: currentTheme.canvasBg; radius: 3 }
                                            contentItem: Text { text: parent.text; color: "#93C5FD"; font.pixelSize: 9; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                        }
                                        Button {
                                            visible: !modelData.isGroup
                                            text: "↳"
                                            implicitWidth: 20; implicitHeight: 20
                                            onClicked: canvas.toggleLayerClipping(modelData.id)
                                            background: Rectangle { color: modelData.clipping ? "#0284C7" : currentTheme.canvasBg; radius: 3 }
                                            contentItem: Text { text: parent.text; color: modelData.clipping ? "#FFFFFF" : currentTheme.textSecondary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                        }
                                        Button {
                                            text: modelData.locked ? "🔒" : "🔓"
                                            implicitWidth: 20; implicitHeight: 20
                                            onClicked: canvas.toggleLayerLocked(modelData.id)
                                            background: Rectangle { color: currentTheme.canvasBg; radius: 3 }
                                            contentItem: Text { text: parent.text; color: modelData.locked ? "#FBBF24" : currentTheme.textSecondary; font.pixelSize: 9; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                        }
                                    }

                                    RowLayout {
                                        width: parent.width
                                        spacing: 4
                                        Text { text: Math.round(modelData.opacity * 100) + "%"; color: currentTheme.textSecondary; font.pixelSize: 9; Layout.preferredWidth: 28 }
                                        Slider { Layout.fillWidth: true; implicitHeight: 16; from: 0.0; to: 1.0; value: modelData.opacity; onMoved: canvas.setLayerOpacity(modelData.id, value) }
                                        Button {
                                            text: "↑"; implicitWidth: 18; implicitHeight: 18
                                            onClicked: canvas.moveLayerUp(modelData.id)
                                            background: Rectangle { color: currentTheme.canvasBg; radius: 3 }
                                            contentItem: Text { text: parent.text; color: currentTheme.textSecondary; font.pixelSize: 9; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                        }
                                        Button {
                                            text: "↓"; implicitWidth: 18; implicitHeight: 18
                                            onClicked: canvas.moveLayerDown(modelData.id)
                                            background: Rectangle { color: currentTheme.canvasBg; radius: 3 }
                                            contentItem: Text { text: parent.text; color: currentTheme.textSecondary; font.pixelSize: 9; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                        }
                                        Button {
                                            text: "✕"; implicitWidth: 18; implicitHeight: 18
                                            onClicked: canvas.removeLayer(modelData.id)
                                            background: Rectangle { color: "#3B1D22"; radius: 3 }
                                            contentItem: Text { text: parent.text; color: "#FCA5A5"; font.pixelSize: 9; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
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
                            spacing: 4
                            Button {
                                Layout.fillWidth: true; implicitHeight: 25
                                text: "Importar PNG/JPG como hoja"
                                onClicked: canvas.importImageAsLayerWithDialog()
                                background: Rectangle { color: currentTheme.cardBg; radius: 4; border.color: currentTheme.border }
                                contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                            }
                            Button {
                                implicitHeight: 25; text: "Limpiar"
                                onClicked: canvas.clearActiveLayer()
                                background: Rectangle { color: "#3B1D22"; radius: 4 }
                                contentItem: Text { text: parent.text; color: "#FCA5A5"; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // POPOVER CONTEXTUAL DE PESTAÑA ACTIVA (Opacidad, Hold Frames, Papel...)
    // =========================================================================
    Popup {
        id: layerOptionsPopup
        width: 280
        padding: 12
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle { color: currentTheme.panelBg; border.color: currentTheme.border; border.width: 1; radius: 10 }

        contentItem: Column {
            spacing: 9
            visible: root.popoverLayerData !== null

            RowLayout {
                width: parent.width
                Text { text: "Ajustes de hoja / capa"; color: currentTheme.textPrimary; font.pixelSize: 12; font.bold: true; Layout.fillWidth: true }
                Text {
                    text: "✕"
                    color: currentTheme.textSecondary
                    font.pixelSize: 12
                    MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: layerOptionsPopup.close() }
                }
            }

            TextField {
                width: parent.width
                implicitHeight: 28
                text: root.popoverLayerData ? root.popoverLayerData.name : ""
                color: currentTheme.textPrimary
                font.pixelSize: 11
                onAccepted: if (root.popoverLayerData) canvas.renameLayer(root.popoverLayerData.id, text)
                background: Rectangle { color: currentTheme.cardBg; radius: 5; border.color: currentTheme.border }
            }

            Column {
                width: parent.width; spacing: 3
                RowLayout {
                    width: parent.width
                    Text { text: "Opacidad"; color: currentTheme.textSecondary; font.pixelSize: 11 }
                    Item { Layout.fillWidth: true }
                    Text { text: (root.popoverLayerData ? Math.round(root.popoverLayerData.opacity * 100) : 100) + "%"; color: currentTheme.textPrimary; font.pixelSize: 11; font.bold: true }
                }
                Slider {
                    width: parent.width; implicitHeight: 18
                    from: 0.0; to: 1.0
                    value: root.popoverLayerData ? root.popoverLayerData.opacity : 1.0
                    onMoved: if (root.popoverLayerData) canvas.setLayerOpacity(root.popoverLayerData.id, value)
                }
            }

            Column {
                width: parent.width; spacing: 3
                RowLayout {
                    width: parent.width
                    Text { text: "Duración al animar (Hold)"; color: currentTheme.textSecondary; font.pixelSize: 11 }
                    Item { Layout.fillWidth: true }
                    Text { text: (root.popoverLayerData ? root.popoverLayerData.holdFrames : 1) + " frames"; color: currentTheme.textPrimary; font.pixelSize: 11; font.bold: true }
                }
                Slider {
                    width: parent.width; implicitHeight: 18
                    from: 1; to: 8; stepSize: 1
                    value: root.popoverLayerData ? root.popoverLayerData.holdFrames : 1
                    onMoved: if (root.popoverLayerData) canvas.setLayerHoldFrames(root.popoverLayerData.id, Math.round(value))
                }
            }

            RowLayout {
                width: parent.width; spacing: 6
                Button {
                    Layout.fillWidth: true; implicitHeight: 26
                    text: "Modo: " + (root.popoverLayerData ? root.popoverLayerData.blendMode : "Normal")
                    onClicked: if (root.popoverLayerData) canvas.cycleLayerBlendMode(root.popoverLayerData.id)
                    background: Rectangle { color: currentTheme.cardBg; radius: 5; border.color: currentTheme.border }
                    contentItem: Text { text: parent.text; color: "#93C5FD"; font.pixelSize: 11; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                }
            }

            Grid {
                width: parent.width; columns: 2; spacing: 6
                Button {
                    width: 125; height: 28
                    text: "↳ Máscara recorte"
                    onClicked: if (root.popoverLayerData) canvas.toggleLayerClipping(root.popoverLayerData.id)
                    background: Rectangle {
                        color: (root.popoverLayerData && root.popoverLayerData.clipping) ? currentTheme.accentSoft : currentTheme.cardBg
                        border.color: (root.popoverLayerData && root.popoverLayerData.clipping) ? currentTheme.accent : currentTheme.border
                        radius: 5
                    }
                    contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                }
                Button {
                    width: 125; height: 28
                    text: (root.popoverLayerData && root.popoverLayerData.locked) ? "🔒 Bloqueada" : "🔓 Bloquear"
                    onClicked: if (root.popoverLayerData) canvas.toggleLayerLocked(root.popoverLayerData.id)
                    background: Rectangle { color: currentTheme.cardBg; border.color: currentTheme.border; radius: 5 }
                    contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                }
                Button {
                    width: 125; height: 28
                    text: "Duplicar hoja"
                    onClicked: { canvas.duplicateActiveLayer(); layerOptionsPopup.close() }
                    background: Rectangle { color: currentTheme.cardBg; border.color: currentTheme.border; radius: 5 }
                    contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                }
                Button {
                    width: 125; height: 28
                    text: "Eliminar"
                    onClicked: { if (root.popoverLayerData) canvas.removeLayer(root.popoverLayerData.id); layerOptionsPopup.close() }
                    background: Rectangle { color: "#3B1D22"; border.color: currentTheme.border; radius: 5 }
                    contentItem: Text { text: parent.text; color: "#FCA5A5"; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                }
            }

            Rectangle { width: parent.width; height: 1; color: currentTheme.border }

            RowLayout {
                width: parent.width
                Text { text: "Papel de fondo"; color: currentTheme.textPrimary; font.pixelSize: 11; Layout.fillWidth: true }
                Switch {
                    checked: canvas.paperVisible
                    onToggled: canvas.togglePaperVisible()
                }
            }
        }
    }

    // =========================================================================
    // POPUPS INTEGRADOS (cero ventanas secundarias)
    // =========================================================================
    Popup {
        id: newDocPopup
        anchors.centerIn: parent
        width: 340
        modal: true
        focus: true
        padding: 16
        property int selW: 2048
        property int selH: 1280
        property string selPaper: "#F6F4EE"
        property bool saveInVault: true

        background: Rectangle { color: currentTheme.panelBg; border.color: currentTheme.accent; border.width: 1; radius: 10 }

        contentItem: Column {
            spacing: 10
            Text { text: "Nuevo Proyecto / Cuaderno"; color: currentTheme.textPrimary; font.pixelSize: 14; font.bold: true }
            TextField {
                id: newDocNameField
                width: parent.width
                text: "Boceto_" + Math.floor(Math.random() * 900 + 100)
                placeholderText: "Nombre del proyecto"
                color: currentTheme.textPrimary
                background: Rectangle { color: currentTheme.cardBg; radius: 5; border.color: currentTheme.border }
            }
            Text { text: "Formatos rápidos"; color: currentTheme.textSecondary; font.pixelSize: 10 }
            Grid {
                columns: 2; spacing: 6
                Repeater {
                    model: [
                        { label: "HD Panorámico (2048×1280)", w: 2048, h: 1280 },
                        { label: "Cuadrado (2048×2048)", w: 2048, h: 2048 },
                        { label: "A4 Vertical (2480×3508)", w: 2480, h: 3508 },
                        { label: "4K UHD (3840×2160)", w: 3840, h: 2160 }
                    ]
                    delegate: Button {
                        width: 151; height: 28
                        text: modelData.label
                        onClicked: { newDocPopup.selW = modelData.w; newDocPopup.selH = modelData.h }
                        background: Rectangle { color: (newDocPopup.selW === modelData.w && newDocPopup.selH === modelData.h) ? currentTheme.accent : currentTheme.cardBg; radius: 4 }
                        contentItem: Text { text: parent.text; color: "#FFFFFF"; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
                    }
                }
            }
            Row {
                spacing: 6
                Text { text: "Papel:"; color: currentTheme.textSecondary; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                Repeater {
                    model: ["#F6F4EE", "#FFFFFF", "#D8D2C5", "#242730"]
                    delegate: Rectangle {
                        width: 24; height: 24; radius: 4; color: modelData
                        border.color: newDocPopup.selPaper === modelData ? currentTheme.accent : currentTheme.border
                        border.width: newDocPopup.selPaper === modelData ? 2 : 1
                        MouseArea { anchors.fill: parent; onClicked: newDocPopup.selPaper = modelData }
                    }
                }
            }
            CheckBox {
                checked: newDocPopup.saveInVault
                text: "Guardar inmediatamente en Bóveda (.canvas)"
                onToggled: newDocPopup.saveInVault = checked
                contentItem: Text { text: parent.text; color: currentTheme.textPrimary; font.pixelSize: 11; leftPadding: parent.indicator.width + 6; verticalAlignment: Text.AlignVCenter }
            }
            RowLayout {
                width: parent.width
                Button {
                    text: "Cancelar"
                    onClicked: newDocPopup.close()
                    background: Rectangle { color: currentTheme.cardBg; radius: 5 }
                    contentItem: Text { text: parent.text; color: currentTheme.textSecondary; font.pixelSize: 11; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                }
                Item { Layout.fillWidth: true }
                Button {
                    text: "Crear lienzo"
                    onClicked: {
                        if (newDocPopup.saveInVault) canvas.createVaultProject(newDocPopup.selW, newDocPopup.selH, newDocNameField.text, newDocPopup.selPaper)
                        else canvas.newDocumentTab(newDocPopup.selW, newDocPopup.selH, newDocNameField.text, newDocPopup.selPaper)
                        newDocPopup.close()
                    }
                    background: Rectangle { color: currentTheme.accent; radius: 5 }
                    contentItem: Text { text: parent.text; color: "#FFFFFF"; font.pixelSize: 11; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                }
            }
        }
    }

    Popup {
        id: commandPalettePopup
        anchors.centerIn: parent
        width: 440; height: 380
        modal: true; focus: true; padding: 12
        background: Rectangle { color: currentTheme.panelBg; border.color: currentTheme.accent; border.width: 1; radius: 10 }

        contentItem: ColumnLayout {
            spacing: 8
            TextField {
                id: cmdSearchField
                Layout.fillWidth: true; implicitHeight: 34
                placeholderText: "Buscar hoja, pincel, regla o acción..."
                color: currentTheme.textPrimary; font.pixelSize: 13
                onTextChanged: root.rebuildCommandList(text)
                background: Rectangle { color: currentTheme.cardBg; radius: 6; border.color: currentTheme.border }
                onAccepted: {
                    if (commandModel.count > 0) {
                        var first = commandModel.get(0)
                        root.executeCommand(first.actionId, first.targetId)
                    }
                }
            }
            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true; spacing: 3; model: commandModel
                delegate: Rectangle {
                    width: ListView.view.width; height: 32; radius: 5
                    color: cmdMa.containsMouse ? currentTheme.accentSoft : currentTheme.cardBg
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                        Text { text: model.kind; color: currentTheme.accent; font.pixelSize: 10; font.bold: true; Layout.preferredWidth: 72 }
                        Text { text: model.title; color: currentTheme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                    }
                    MouseArea { id: cmdMa; anchors.fill: parent; hoverEnabled: true; onClicked: root.executeCommand(model.actionId, model.targetId) }
                }
            }
        }
    }

    Popup {
        id: exchangeReportPopup
        anchors.centerIn: parent
        width: 420; modal: true; focus: true; padding: 16
        background: Rectangle { color: currentTheme.panelBg; border.color: currentTheme.border; border.width: 1; radius: 10 }

        contentItem: Column {
            spacing: 8
            Text { text: "Informe — " + (canvas.lastExchangeReport.format || ""); color: currentTheme.textPrimary; font.pixelSize: 13; font.bold: true }
            Text {
                visible: (canvas.lastExchangeReport.errorMessage || "").length > 0
                text: canvas.lastExchangeReport.errorMessage || ""
                color: "#FCA5A5"; font.pixelSize: 11; wrapMode: Text.WordWrap; width: parent.width
            }
            Repeater { model: canvas.lastExchangeReport.preserved || []; delegate: Text { text: "✓ " + modelData; color: "#34D399"; font.pixelSize: 11; wrapMode: Text.WordWrap; width: 380 } }
            Repeater { model: canvas.lastExchangeReport.approximated || []; delegate: Text { text: "~ " + modelData; color: "#FBBF24"; font.pixelSize: 11; wrapMode: Text.WordWrap; width: 380 } }
            Repeater { model: canvas.lastExchangeReport.unsupported || []; delegate: Text { text: "! " + modelData; color: "#F87171"; font.pixelSize: 11; wrapMode: Text.WordWrap; width: 380 } }
            Button {
                anchors.right: parent.right; text: "Entendido"
                onClicked: exchangeReportPopup.close()
                background: Rectangle { color: currentTheme.accent; radius: 5 }
                contentItem: Text { text: parent.text; color: "#FFFFFF"; font.pixelSize: 11; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
            }
        }
    }
}
