import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.2
import QtQuick.Window 2.2

import StreamingPreferences 1.0
import ComputerManager 1.0
import SdlGamepadKeyNavigation 1.0
import SystemProperties 1.0
import SunshineHostManager 1.0
import LocalGameOverlay 1.0

Flickable {
    id: settingsPage
    objectName: qsTr("Configurações")

    signal languageChanged()

    boundsBehavior: Flickable.OvershootBounds

    property string activeSubTab: "graphics"
    property string activeHelpId: "bitrate"
    property bool showAdvancedSettings: activeSubTab === "advanced"

    function helpInfo(id) {
        if (id === "windowMode") {
            return { title: qsTr("Modo de janela"), body: qsTr("Define se o jogo abre sem bordas, em ecrã inteiro exclusivo ou em janela. Alt+Enter alterna durante a sessão."), q: qsTr("Sem alteração"), l: qsTr("Menor em exclusivo"), n: qsTr("Nenhuma") }
        }
        if (id === "resolution") {
            return { title: qsTr("Resolução"), body: qsTr("Define a resolução pedida ao PC Host. Resoluções mais altas aumentam a nitidez mas exigem mais bitrate e codificação."), q: qsTr("Alta"), l: qsTr("Leve aumento"), n: qsTr("Mais banda") }
        }
        if (id === "codec") {
            return { title: qsTr("Codec de vídeo"), body: qsTr("Automático seleciona o melhor codec suportado pela GPU (AV1 ou HEVC para melhor nitidez com menos megabits)."), q: qsTr("Melhor em AV1/HEVC"), l: qsTr("Baixa"), n: qsTr("Economiza dados") }
        }
        if (id === "hdr") {
            return { title: qsTr("HDR (10-bit)"), body: qsTr("Ativa gama dinâmica elevada em ecrãs e TVs compatíveis com HDR10 (requer HEVC ou AV1)."), q: qsTr("Muito alta"), l: qsTr("Sem impacto"), n: qsTr("Ligeiro aumento") }
        }
        if (id === "fps") {
            return { title: qsTr("Limite de FPS"), body: qsTr("60 FPS é ideal para maioria das redes; 120 FPS reduz a latência de resposta em monitores de alta taxa de atualização."), q: qsTr("Fluidez"), l: qsTr("Reduz em 120"), n: qsTr("Moderado") }
        }
        if (id === "vsync") {
            return { title: qsTr("V-Sync"), body: qsTr("Elimina cortes horizontais na imagem (screen tearing). Desative apenas se priorizar latência competitiva mínima."), q: qsTr("Mais limpa"), l: qsTr("+1 frame"), n: qsTr("Nenhuma") }
        }
        if (id === "pacing") {
            return { title: qsTr("Frame Pacing"), body: qsTr("Distribui os fotogramas de forma uniforme para evitar pequenos engasgos durante o streaming."), q: qsTr("Mais suave"), l: qsTr("Mínimo"), n: qsTr("Nenhuma") }
        }
        return { title: qsTr("Bitrate de vídeo"), body: qsTr("Controla a nitidez da imagem transmitida. Use 10–15 Mbps em 4G/Wi-Fi fraco e 35–80 Mbps em Ethernet ou Wi-Fi 6."), q: qsTr("Muito alta"), l: qsTr("Estável"), n: (StreamingPreferences.bitrateKbps / 1000).toFixed(0) + " Mbps" }
    }

    function matchesQuickPreset(w, h, fps, kbps, hdr, vsync, pacing) {
        return StreamingPreferences.width === w &&
               StreamingPreferences.height === h &&
               StreamingPreferences.fps === fps &&
               StreamingPreferences.bitrateKbps === kbps &&
               StreamingPreferences.enableHdr === hdr &&
               StreamingPreferences.enableVsync === vsync &&
               StreamingPreferences.framePacing === pacing
    }

    function isCustomQualityProfile() {
        return !matchesQuickPreset(1920, 1080, 120, 20000, false, false, false) &&
               !matchesQuickPreset(1920, 1080, 60, 18000, false, true, true) &&
               !matchesQuickPreset(3840, 2160, 60, 50000, true, true, true) &&
               !matchesQuickPreset(1280, 720, 60, 10000, false, true, true)
    }

    function fmtMetric(val, ok, suffix, decimals) {
        return (ok && val >= 0) ? (val.toFixed(decimals) + suffix) : qsTr("Indisponível")
    }

    function fmtMetricInt(val, ok, suffix) {
        return (ok && val >= 0) ? (val + suffix) : qsTr("Indisponível")
    }

    function fmtLinkQuality(q, active) {
        if (!active) return qsTr("Indisponível")
        if (q === "excellent") return qsTr("Excelente")
        if (q === "good") return qsTr("Boa")
        if (q === "fair") return qsTr("Razoável")
        if (q === "poor") return qsTr("Fraca")
        return qsTr("Indisponível")
    }

    function linkQualityColor(q, active) {
        if (!active) return luarTheme.fgMuted
        if (q === "excellent" || q === "good") return luarTheme.ok
        if (q === "fair") return luarTheme.warn
        if (q === "poor") return luarTheme.danger
        return luarTheme.fgMuted
    }

    contentWidth: settingsPage.width
    contentHeight: clancySettingsPanel.implicitHeight + 64 + (showAdvancedSettings ? Math.max(settingsColumn1.height, settingsColumn2.height) + 32 : 0)

    ScrollBar.vertical: ScrollBar {
        anchors {
            left: parent.right
            leftMargin: -10
        }
    }

    function isChildOfFlickable(item) {
        while (item) {
            if (item.parent === contentItem) {
                return true
            }

            item = item.parent
        }
        return false
    }

    NumberAnimation on contentY {
        id: autoScrollAnimation
        duration: 100
    }

    Window.onActiveFocusItemChanged: {
        var item = Window.activeFocusItem
        if (item) {
            // Ignore non-child elements like the toolbar buttons
            if (!isChildOfFlickable(item)) {
                return
            }

            // Map the focus item's position into our content item's coordinate space
            var pos = item.mapToItem(contentItem, 0, 0)

            // Ensure some extra space is visible around the element we're scrolling to
            var scrollMargin = height > 100 ? 50 : 0

            if (pos.y - scrollMargin < contentY) {
                autoScrollAnimation.from = contentY
                autoScrollAnimation.to = Math.max(pos.y - scrollMargin, 0)
                autoScrollAnimation.start()
            }
            else if (pos.y + item.height + scrollMargin > contentY + height) {
                autoScrollAnimation.from = contentY
                autoScrollAnimation.to = Math.max(0, Math.min(pos.y + item.height + scrollMargin - height, contentHeight - height))
                autoScrollAnimation.start()
            }
        }
    }

    StackView.onActivated: {
        // This enables Tab and BackTab based navigation rather than arrow keys.
        // It is required to shift focus between controls on the settings page.
        SdlGamepadKeyNavigation.setUiNavMode(true)

        // Highlight the first item if a gamepad is connected
        if (SdlGamepadKeyNavigation.getConnectedGamepads() > 0) {
            resolutionComboBox.forceActiveFocus(Qt.TabFocus)
        }
    }

    StackView.onDeactivating: {
        SdlGamepadKeyNavigation.setUiNavMode(false)

        // Save the prefs so the Session can observe the changes
        StreamingPreferences.save()
    }

    Component.onDestruction: {
        // Also save preferences on destruction, since we won't get a
        // deactivating callback if the user just closes Moonlight
        StreamingPreferences.save()
    }

    // Vodka-style 2-column Settings view (with 5 presets, live inspector, split-circle themes)
    Column {
        id: clancySettingsPanel
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Math.max(28, Math.floor((parent.width - Math.min(parent.width - 72, 1140)) / 2))
        anchors.rightMargin: Math.max(28, Math.floor((parent.width - Math.min(parent.width - 72, 1140)) / 2))
        anchors.topMargin: 26
        spacing: 18

        // Header + amber-underlined sub-tabs
        Column {
            width: parent.width
            spacing: 12

            Label {
                text: qsTr("Configurações")
                color: luarTheme.fg
                font.pixelSize: 30
                font.bold: true
            }

            RowLayout {
                width: parent.width
                spacing: 22

                Row {
                    spacing: 22
                    Repeater {
                        model: [
                            { id: "graphics", label: qsTr("Gráficos") },
                            { id: "launcher", label: qsTr("Launcher") },
                            { id: "advanced", label: qsTr("Avançado") }
                        ]
                        delegate: Item {
                            width: tabTextLbl.implicitWidth
                            height: 30
                            Label {
                                id: tabTextLbl
                                text: modelData.label
                                color: settingsPage.activeSubTab === modelData.id ? luarTheme.fg : luarTheme.fgMuted
                                font.pixelSize: 13
                                font.bold: settingsPage.activeSubTab === modelData.id
                            }
                            Rectangle {
                                anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right
                                height: 2; radius: 1; color: luarTheme.accent
                                visible: settingsPage.activeSubTab === modelData.id
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: settingsPage.activeSubTab = modelData.id
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                Label {
                    text: qsTr("Guardado automaticamente")
                    color: luarTheme.fgSubtle
                    font.pixelSize: 11
                }
            }

            Rectangle { width: parent.width; height: 1; color: luarTheme.border }
        }

        // Sub-tab 1: GRÁFICOS (5 preset cards + 2-column rows & live inspector)
        Column {
            width: parent.width
            spacing: 18
            visible: settingsPage.activeSubTab === "graphics"

            Label {
                text: qsTr("Predefinição rápida de qualidade")
                color: luarTheme.fgMuted
                font.pixelSize: 12
                font.bold: true
            }

            RowLayout {
                width: parent.width
                spacing: 10

                Repeater {
                    model: [
                        { id: "low_latency",  label: qsTr("Baixa Latência"), sub: "1080p · 120 · 20M", w: 1920, h: 1080, fps: 120, kbps: 20000, hdr: false, vsync: false, pacing: false, custom: false },
                        { id: "balanced",     label: qsTr("Equilibrado"),    sub: "1080p · 60 · 18M",  w: 1920, h: 1080, fps: 60,  kbps: 18000, hdr: false, vsync: true,  pacing: true,  custom: false },
                        { id: "high_quality", label: qsTr("Alta Qualidade"), sub: "4K · 60 · 50M HDR", w: 3840, h: 2160, fps: 60,  kbps: 50000, hdr: true,  vsync: true,  pacing: true,  custom: false },
                        { id: "mobile",       label: qsTr("Telemóvel"),      sub: "720p · 60 · 10M",   w: 1280, h: 720,  fps: 60,  kbps: 10000, hdr: false, vsync: true,  pacing: true,  custom: false },
                        { id: "custom",       label: qsTr("Personalizado"),  sub: "",                  w: 0,    h: 0,    fps: 0,   kbps: 0,     hdr: false, vsync: false, pacing: false, custom: true }
                    ]

                    delegate: Rectangle {
                        property bool selected: modelData.custom
                                                ? settingsPage.isCustomQualityProfile()
                                                : settingsPage.matchesQuickPreset(modelData.w, modelData.h, modelData.fps, modelData.kbps, modelData.hdr, modelData.vsync, modelData.pacing)
                        Layout.fillWidth: true
                        height: 68
                        radius: 12
                        color: selected ? luarTheme.accent : (pcArea.containsMouse ? luarTheme.surfaceHover : luarTheme.surface)
                        border.color: selected ? luarTheme.accent : luarTheme.border
                        border.width: 1

                        Column {
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2
                            Label {
                                text: modelData.label
                                color: selected ? luarTheme.accentFg : luarTheme.fg
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideRight
                                width: parent.width
                            }
                            Label {
                                text: modelData.custom
                                      ? (StreamingPreferences.width + "×" + StreamingPreferences.height + " · " + StreamingPreferences.fps + " · " + (StreamingPreferences.bitrateKbps / 1000).toFixed(0) + "M")
                                      : modelData.sub
                                color: selected ? luarTheme.accentFg : luarTheme.fgMuted
                                opacity: selected ? 0.85 : 1.0
                                font.pixelSize: 10
                                elide: Text.ElideRight
                                width: parent.width
                            }
                        }

                        MouseArea {
                            id: pcArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (modelData.custom) {
                                    return
                                }
                                StreamingPreferences.width = modelData.w
                                StreamingPreferences.height = modelData.h
                                StreamingPreferences.fps = modelData.fps
                                StreamingPreferences.bitrateKbps = modelData.kbps
                                StreamingPreferences.enableHdr = modelData.hdr
                                StreamingPreferences.enableVsync = modelData.vsync
                                StreamingPreferences.framePacing = modelData.pacing
                                if (modelData.id === "high_quality") {
                                    StreamingPreferences.videoCodecConfig = StreamingPreferences.VCC_AUTO
                                }
                                StreamingPreferences.save()
                            }
                        }
                    }
                }
            }

            // 2-Column Body: Rows left + Live Meter & Inspector right
            RowLayout {
                width: parent.width
                spacing: 24

                Column {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: 2

                    // Window mode row
                    Rectangle {
                        width: parent.width; height: 60; radius: 12
                        color: wmHover.containsMouse || settingsPage.activeHelpId === "windowMode" ? luarTheme.surface : "transparent"
                        border.color: settingsPage.activeHelpId === "windowMode" ? luarTheme.borderStrong : "transparent"
                        border.width: 1
                        MouseArea { id: wmHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton; onEntered: settingsPage.activeHelpId = "windowMode" }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 12
                            Column {
                                Layout.fillWidth: true; spacing: 1
                                Label { text: qsTr("Modo de janela"); color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                                Label { text: qsTr("Alt+Enter alterna durante o jogo"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            }
                            Rectangle {
                                radius: 16; color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                                implicitWidth: wmRow.implicitWidth + 6; implicitHeight: 32
                                Row {
                                    id: wmRow; anchors.centerIn: parent; spacing: 2
                                    Repeater {
                                        model: [
                                            { label: qsTr("Sem bordas"), val: StreamingPreferences.WM_FULLSCREEN_DESKTOP },
                                            { label: qsTr("Ecrã inteiro"), val: StreamingPreferences.WM_FULLSCREEN },
                                            { label: qsTr("Janela"), val: StreamingPreferences.WM_WINDOWED }
                                        ]
                                        delegate: Rectangle {
                                            property bool selected: StreamingPreferences.windowMode === modelData.val
                                            implicitWidth: wmLbl.implicitWidth + 18; implicitHeight: 26; radius: 13
                                            color: selected ? luarTheme.accent : (wmArea.containsMouse ? luarTheme.surfaceHover : "transparent")
                                            Label { id: wmLbl; anchors.centerIn: parent; text: modelData.label; color: selected ? luarTheme.accentFg : luarTheme.fg; font.pixelSize: 11; font.bold: selected }
                                            MouseArea { id: wmArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { settingsPage.activeHelpId = "windowMode"; StreamingPreferences.windowMode = modelData.val; StreamingPreferences.save() } }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle { width: parent.width; height: 1; color: luarTheme.border }

                    // Resolution row
                    Rectangle {
                        width: parent.width; height: 60; radius: 12
                        color: resHover.containsMouse || settingsPage.activeHelpId === "resolution" ? luarTheme.surface : "transparent"
                        border.color: settingsPage.activeHelpId === "resolution" ? luarTheme.borderStrong : "transparent"
                        border.width: 1
                        MouseArea { id: resHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton; onEntered: settingsPage.activeHelpId = "resolution" }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 12
                            Column {
                                Layout.fillWidth: true; spacing: 1
                                Label { text: qsTr("Resolução"); color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                                Label { text: qsTr("Resolução enviada pelo PC Host"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            }
                            Rectangle {
                                radius: 16; color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                                implicitWidth: resRow.implicitWidth + 6; implicitHeight: 32
                                Row {
                                    id: resRow; anchors.centerIn: parent; spacing: 2
                                    Repeater {
                                        model: [
                                            { label: "720p", w: 1280, h: 720 },
                                            { label: "1080p", w: 1920, h: 1080 },
                                            { label: "1440p", w: 2560, h: 1440 },
                                            { label: "4K", w: 3840, h: 2160 }
                                        ]
                                        delegate: Rectangle {
                                            property bool selected: StreamingPreferences.width === modelData.w && StreamingPreferences.height === modelData.h
                                            implicitWidth: rLbl.implicitWidth + 18; implicitHeight: 26; radius: 13
                                            color: selected ? luarTheme.accent : (rArea.containsMouse ? luarTheme.surfaceHover : "transparent")
                                            Label { id: rLbl; anchors.centerIn: parent; text: modelData.label; color: selected ? luarTheme.accentFg : luarTheme.fg; font.pixelSize: 11; font.bold: selected }
                                            MouseArea { id: rArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { settingsPage.activeHelpId = "resolution"; StreamingPreferences.width = modelData.w; StreamingPreferences.height = modelData.h; StreamingPreferences.save() } }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle { width: parent.width; height: 1; color: luarTheme.border }

                    // Video codec row
                    Rectangle {
                        width: parent.width; height: 60; radius: 12
                        color: codHover.containsMouse || settingsPage.activeHelpId === "codec" ? luarTheme.surface : "transparent"
                        border.color: settingsPage.activeHelpId === "codec" ? luarTheme.borderStrong : "transparent"
                        border.width: 1
                        MouseArea { id: codHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton; onEntered: settingsPage.activeHelpId = "codec" }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 12
                            Column {
                                Layout.fillWidth: true; spacing: 1
                                Label { text: qsTr("Codec de vídeo"); color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                                Label { text: qsTr("Auto escolhe o melhor suportado pela GPU"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            }
                            Rectangle {
                                radius: 16; color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                                implicitWidth: codecRow.implicitWidth + 6; implicitHeight: 32
                                Row {
                                    id: codecRow; anchors.centerIn: parent; spacing: 2
                                    Repeater {
                                        model: [
                                            { label: qsTr("Auto"), val: StreamingPreferences.VCC_AUTO },
                                            { label: "H.264", val: StreamingPreferences.VCC_FORCE_H264 },
                                            { label: "HEVC", val: StreamingPreferences.VCC_FORCE_HEVC },
                                            { label: "AV1", val: StreamingPreferences.VCC_FORCE_AV1 }
                                        ]
                                        delegate: Rectangle {
                                            property bool selected: StreamingPreferences.videoCodecConfig === modelData.val
                                            implicitWidth: cLbl.implicitWidth + 16; implicitHeight: 26; radius: 13
                                            color: selected ? luarTheme.accent : (cArea.containsMouse ? luarTheme.surfaceHover : "transparent")
                                            Label { id: cLbl; anchors.centerIn: parent; text: modelData.label; color: selected ? luarTheme.accentFg : luarTheme.fg; font.pixelSize: 11; font.bold: selected }
                                            MouseArea { id: cArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { settingsPage.activeHelpId = "codec"; StreamingPreferences.videoCodecConfig = modelData.val; StreamingPreferences.save() } }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle { width: parent.width; height: 1; color: luarTheme.border }

                    // FPS stepper row (high contrast buttons including 120!)
                    Rectangle {
                        width: parent.width; height: 64; radius: 12
                        color: fpsHover.containsMouse || settingsPage.activeHelpId === "fps" ? luarTheme.surface : "transparent"
                        border.color: settingsPage.activeHelpId === "fps" ? luarTheme.borderStrong : "transparent"
                        border.width: 1
                        MouseArea { id: fpsHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton; onEntered: settingsPage.activeHelpId = "fps" }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 12
                            Column {
                                Layout.fillWidth: true; spacing: 1
                                Label { text: qsTr("Limite de FPS"); color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                                Label { text: qsTr("Ajuste rápido ou passo a passo (15–240 FPS)"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            }
                            Row {
                                spacing: 5
                                Repeater {
                                    model: [30, 60, 120]
                                    delegate: Rectangle {
                                        property bool selected: StreamingPreferences.fps === modelData
                                        width: 44; height: 30; radius: 15
                                        color: selected ? luarTheme.accent : (qFpsArea.containsMouse ? luarTheme.surfaceHover : luarTheme.bgElevated)
                                        border.color: selected ? luarTheme.accent : luarTheme.borderStrong
                                        border.width: 1
                                        Label { anchors.centerIn: parent; text: modelData; color: selected ? luarTheme.accentFg : luarTheme.fg; font.pixelSize: 11; font.bold: true }
                                        MouseArea { id: qFpsArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { settingsPage.activeHelpId = "fps"; StreamingPreferences.fps = modelData; StreamingPreferences.save() } }
                                    }
                                }
                                Rectangle {
                                    width: 30; height: 30; radius: 15
                                    color: minusFpsArea.containsMouse ? luarTheme.surfaceHover : luarTheme.bgElevated
                                    border.color: luarTheme.borderStrong; border.width: 1
                                    Label { anchors.centerIn: parent; text: "−"; color: luarTheme.fg; font.pixelSize: 14; font.bold: true }
                                    MouseArea { id: minusFpsArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { settingsPage.activeHelpId = "fps"; StreamingPreferences.fps = Math.max(15, StreamingPreferences.fps - 10); StreamingPreferences.save() } }
                                }
                                Rectangle {
                                    width: 74; height: 30; radius: 15
                                    color: luarTheme.bgElevated; border.color: luarTheme.accent; border.width: 1
                                    Label { anchors.centerIn: parent; text: StreamingPreferences.fps + " FPS"; color: luarTheme.fg; font.pixelSize: 11; font.bold: true }
                                }
                                Rectangle {
                                    width: 30; height: 30; radius: 15
                                    color: plusFpsArea.containsMouse ? luarTheme.surfaceHover : luarTheme.bgElevated
                                    border.color: luarTheme.borderStrong; border.width: 1
                                    Label { anchors.centerIn: parent; text: "+"; color: luarTheme.fg; font.pixelSize: 14; font.bold: true }
                                    MouseArea { id: plusFpsArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { settingsPage.activeHelpId = "fps"; StreamingPreferences.fps = Math.min(240, StreamingPreferences.fps + 10); StreamingPreferences.save() } }
                                }
                            }
                        }
                    }

                    Rectangle { width: parent.width; height: 1; color: luarTheme.border }

                    // Bitrate slider row
                    Rectangle {
                        width: parent.width; height: 60; radius: 12
                        color: brHover.containsMouse || settingsPage.activeHelpId === "bitrate" ? luarTheme.surface : "transparent"
                        border.color: settingsPage.activeHelpId === "bitrate" ? luarTheme.borderStrong : "transparent"
                        border.width: 1
                        MouseArea { id: brHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton; onEntered: settingsPage.activeHelpId = "bitrate" }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 12
                            Column {
                                Layout.fillWidth: true; spacing: 1
                                Label { text: qsTr("Bitrate de vídeo"); color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                                Label { text: qsTr("Mais Mbps = maior nitidez de imagem"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            }
                            Slider {
                                Layout.preferredWidth: 190
                                from: 5000; to: 150000; stepSize: 1000
                                value: StreamingPreferences.bitrateKbps
                                onMoved: {
                                    settingsPage.activeHelpId = "bitrate"
                                    StreamingPreferences.bitrateKbps = Math.round(value)
                                    StreamingPreferences.autoAdjustBitrate = false
                                    StreamingPreferences.save()
                                }
                            }
                            Label {
                                Layout.preferredWidth: 68; horizontalAlignment: Text.AlignRight
                                text: (StreamingPreferences.bitrateKbps / 1000).toFixed(0) + " Mbps"
                                color: luarTheme.accent; font.pixelSize: 13; font.bold: true
                            }
                        }
                    }

                    Rectangle { width: parent.width; height: 1; color: luarTheme.border }

                    // HDR toggle row
                    Rectangle {
                        width: parent.width; height: 56; radius: 12
                        color: hdrHover.containsMouse || settingsPage.activeHelpId === "hdr" ? luarTheme.surface : "transparent"
                        MouseArea { id: hdrHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton; onEntered: settingsPage.activeHelpId = "hdr" }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                            Column { Layout.fillWidth: true; spacing: 1
                                Label { text: qsTr("HDR (10-bit)"); color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                                Label { text: qsTr("Cores vivas em ecrãs HDR10"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            }
                            Switch { checked: StreamingPreferences.enableHdr; onToggled: { settingsPage.activeHelpId = "hdr"; StreamingPreferences.enableHdr = checked; StreamingPreferences.save() } }
                        }
                    }

                    Rectangle { width: parent.width; height: 1; color: luarTheme.border }

                    // V-Sync row
                    Rectangle {
                        width: parent.width; height: 56; radius: 12
                        color: vsHover.containsMouse || settingsPage.activeHelpId === "vsync" ? luarTheme.surface : "transparent"
                        MouseArea { id: vsHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton; onEntered: settingsPage.activeHelpId = "vsync" }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                            Column { Layout.fillWidth: true; spacing: 1
                                Label { text: qsTr("V-Sync"); color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                                Label { text: qsTr("Evita cortes horizontais na imagem"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            }
                            Switch { checked: StreamingPreferences.enableVsync; onToggled: { settingsPage.activeHelpId = "vsync"; StreamingPreferences.enableVsync = checked; StreamingPreferences.save() } }
                        }
                    }

                    Rectangle { width: parent.width; height: 1; color: luarTheme.border }

                    // Frame Pacing row
                    Rectangle {
                        width: parent.width; height: 56; radius: 12
                        color: fpHover.containsMouse || settingsPage.activeHelpId === "pacing" ? luarTheme.surface : "transparent"
                        MouseArea { id: fpHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton; onEntered: settingsPage.activeHelpId = "pacing" }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                            Column { Layout.fillWidth: true; spacing: 1
                                Label { text: qsTr("Frame Pacing"); color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                                Label { text: qsTr("Mantém o ritmo suave dos fotogramas"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            }
                            Switch { checked: StreamingPreferences.framePacing; onToggled: { settingsPage.activeHelpId = "pacing"; StreamingPreferences.framePacing = checked; StreamingPreferences.save() } }
                        }
                    }

                    Rectangle { width: parent.width; height: 1; color: luarTheme.border }

                    // Performance overlay toggle row
                    Rectangle {
                        width: parent.width; height: 56; radius: 12
                        color: "transparent"
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                            Column { Layout.fillWidth: true; spacing: 1
                                Label { text: qsTr("Overlay de FPS e latência"); color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                                Label { text: qsTr("Mostra métricas durante o streaming"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            }
                            Switch { checked: StreamingPreferences.showPerformanceOverlay; onToggled: { StreamingPreferences.showPerformanceOverlay = checked; StreamingPreferences.save() } }
                        }
                    }
                }

                // Right Column: Live Bitrate Gauge + Dynamic Inspector Card (mirrors Vodka screenshot 2!)
                Column {
                    Layout.preferredWidth: 296
                    Layout.alignment: Qt.AlignTop
                    spacing: 14

                    Rectangle {
                        width: parent.width
                        implicitHeight: gaugeCol.implicitHeight + 28
                        radius: 14
                        color: luarTheme.surface
                        border.color: luarTheme.borderStrong
                        border.width: 1

                        Column {
                            id: gaugeCol
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 8

                            RowLayout {
                                width: parent.width
                                Label { text: qsTr("BITRATE"); color: luarTheme.fgMuted; font.pixelSize: 10; font.bold: true; font.letterSpacing: 1.2 }
                                Item { Layout.fillWidth: true }
                                Label {
                                    text: (StreamingPreferences.bitrateKbps / 1000).toFixed(0) + " de 150 Mbps"
                                    color: luarTheme.accent; font.pixelSize: 12; font.bold: true
                                }
                            }

                            Rectangle {
                                width: parent.width; height: 6; radius: 3
                                color: luarTheme.bgElevated
                                Rectangle {
                                    width: Math.max(8, parent.width * Math.min(1.0, StreamingPreferences.bitrateKbps / 150000))
                                    height: parent.height; radius: 3
                                    color: luarTheme.accent
                                }
                            }
                        }
                    }

                    // Live Telemetry card (strictly real values from LocalGameOverlay; never fake zeroes)
                    Rectangle {
                        width: parent.width
                        implicitHeight: liveTelCol.implicitHeight + 28
                        radius: 14
                        color: luarTheme.surface
                        border.color: LocalGameOverlay.streamActive ? luarTheme.borderStrong : luarTheme.border
                        border.width: 1

                        Column {
                            id: liveTelCol
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 7

                            RowLayout {
                                width: parent.width
                                Label { text: qsTr("TELEMETRIA EM TEMPO REAL"); color: luarTheme.fgMuted; font.pixelSize: 10; font.bold: true; font.letterSpacing: 0.9 }
                                Item { Layout.fillWidth: true }
                                Label {
                                    text: settingsPage.fmtLinkQuality(LocalGameOverlay.streamLinkQuality, LocalGameOverlay.streamActive)
                                    color: settingsPage.linkQualityColor(LocalGameOverlay.streamLinkQuality, LocalGameOverlay.streamActive)
                                    font.pixelSize: 11; font.bold: true
                                }
                            }

                            Rectangle { width: parent.width; height: 1; color: luarTheme.border }

                            RowLayout { width: parent.width
                                Label { text: qsTr("FPS real"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Label { text: settingsPage.fmtMetric(LocalGameOverlay.streamFps, LocalGameOverlay.streamActive && LocalGameOverlay.streamStatsAvailable, " FPS", 1); color: luarTheme.fg; font.pixelSize: 11; font.bold: true }
                            }
                            RowLayout { width: parent.width
                                Label { text: qsTr("Bitrate"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Label { text: settingsPage.fmtMetric(LocalGameOverlay.streamBitrateMbps, LocalGameOverlay.streamActive && LocalGameOverlay.streamBandwidthAvailable, " Mbps", 1); color: luarTheme.accent; font.pixelSize: 11; font.bold: true }
                            }
                            RowLayout { width: parent.width
                                Label { text: qsTr("RTT"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Label { text: settingsPage.fmtMetricInt(LocalGameOverlay.streamRttMs, LocalGameOverlay.streamActive && LocalGameOverlay.streamStatsAvailable, " ms"); color: luarTheme.fg; font.pixelSize: 11; font.bold: true }
                            }
                            RowLayout { width: parent.width
                                Label { text: qsTr("Packet loss"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Label { text: settingsPage.fmtMetric(LocalGameOverlay.streamPacketLossPct, LocalGameOverlay.streamActive && LocalGameOverlay.streamStatsAvailable, "%", 2); color: luarTheme.fg; font.pixelSize: 11; font.bold: true }
                            }
                            RowLayout { width: parent.width
                                Label { text: qsTr("Descodificação"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Label { text: settingsPage.fmtMetric(LocalGameOverlay.streamDecodeMs, LocalGameOverlay.streamActive && LocalGameOverlay.streamStatsAvailable, " ms", 2); color: luarTheme.fg; font.pixelSize: 11; font.bold: true }
                            }

                            Button {
                                visible: LocalGameOverlay.streamActive && LocalGameOverlay.streamRecommendedBitrateMbps >= 2.0
                                width: parent.width
                                text: qsTr("Aplicar bitrate recomendado (%1 Mbps)")
                                      .arg(LocalGameOverlay.streamRecommendedBitrateMbps.toFixed(0))
                                onClicked: {
                                    var recKbps = Math.round(LocalGameOverlay.streamRecommendedBitrateMbps * 1000)
                                    if (recKbps < 2000) recKbps = 2000
                                    if (recKbps > 150000) recKbps = 150000
                                    StreamingPreferences.bitrateKbps = recKbps
                                    StreamingPreferences.save()
                                }
                            }
                        }
                    }

                    Rectangle {
                        property var info: settingsPage.helpInfo(settingsPage.activeHelpId)
                        width: parent.width
                        implicitHeight: inspCol.implicitHeight + 36
                        radius: 14
                        color: luarTheme.surface
                        border.color: luarTheme.border
                        border.width: 1

                        Column {
                            id: inspCol
                            anchors.fill: parent
                            anchors.margins: 18
                            spacing: 10

                            Label { text: parent.parent.info.title; color: luarTheme.fg; font.pixelSize: 16; font.bold: true; wrapMode: Text.WordWrap; width: parent.width }
                            Label { text: parent.parent.info.body; color: luarTheme.fgMuted; font.pixelSize: 12; wrapMode: Text.WordWrap; width: parent.width; lineHeight: 1.35 }

                            Rectangle { width: parent.width; height: 1; color: luarTheme.border }

                            RowLayout { width: parent.width
                                Label { text: qsTr("Qualidade"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Label { text: parent.parent.parent.info.q; color: luarTheme.fg; font.pixelSize: 11; font.bold: true }
                            }
                            RowLayout { width: parent.width
                                Label { text: qsTr("Latência"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Label { text: parent.parent.parent.info.l; color: luarTheme.fg; font.pixelSize: 11; font.bold: true }
                            }
                            RowLayout { width: parent.width
                                Label { text: qsTr("Rede"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Label { text: parent.parent.parent.info.n; color: luarTheme.accent; font.pixelSize: 11; font.bold: true }
                            }
                        }
                    }
                }
            }
        }

        // Sub-tab 2: LAUNCHER (Split-circle color theme swatches — mirrors Vodka screenshot 4!)
        Column {
            width: parent.width
            spacing: 16
            visible: settingsPage.activeSubTab === "launcher"

            Label { text: qsTr("Aparência"); color: luarTheme.fg; font.pixelSize: 16; font.bold: true }

            Rectangle {
                width: parent.width
                height: 68
                radius: 14
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    spacing: 14

                    Column {
                        Layout.fillWidth: true
                        spacing: 2
                        Label { text: qsTr("Tema de cores"); color: luarTheme.fg; font.pixelSize: 14; font.bold: true }
                        Label { text: qsTr("Clique num círculo bicolor para aplicar instantaneamente em todo o app"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                    }

                    Row {
                        spacing: 10
                        Repeater {
                            model: [
                                { id: "sunset",   label: "Sunset",   bg: "#120B0F", accent: "#F5A64B" },
                                { id: "crimson",  label: "Crimson",  bg: "#0B0B0D", accent: "#E52535" },
                                { id: "luar",     label: "Cyan",     bg: "#0B1118", accent: "#35D6E8" },
                                { id: "obsidian", label: "Obsidian", bg: "#0C0C0C", accent: "#E6EDF3" },
                                { id: "ember",    label: "Ember",    bg: "#1B0D2A", accent: "#FFB64D" },
                                { id: "paper",    label: "Paper",    bg: "#F4F1EC", accent: "#C26D1F" }
                            ]
                            delegate: Rectangle {
                                property bool selected: SunshineHostManager.themeId === modelData.id
                                width: 38; height: 38; radius: 19
                                clip: true
                                color: modelData.bg
                                border.width: selected ? 3 : 1
                                border.color: selected ? "#FFFFFF" : luarTheme.borderStrong

                                Rectangle {
                                    x: 19; y: 0; width: 19; height: 38
                                    color: modelData.accent
                                }

                                ToolTip.visible: swArea.containsMouse
                                ToolTip.text: modelData.label

                                MouseArea {
                                    id: swArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: SunshineHostManager.themeId = modelData.id
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 68
                radius: 14
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    spacing: 12
                    Column {
                        Layout.fillWidth: true; spacing: 2
                        Label { text: qsTr("Overlay Local (Jogos neste PC)"); color: luarTheme.fg; font.pixelSize: 14; font.bold: true }
                        Label { text: qsTr("Atalho global: %1 · Menu rápido: %2").arg(LocalGameOverlay.hotkeyLabel).arg(LocalGameOverlay.menuHotkeyLabel); color: luarTheme.fgMuted; font.pixelSize: 11 }
                    }
                    Switch {
                        checked: LocalGameOverlay.autoShowOnLaunch
                        onToggled: LocalGameOverlay.autoShowOnLaunch = checked
                    }
                }
            }

            Row {
                spacing: 10
                Button { text: qsTr("Backup do Perfil"); onClicked: SunshineHostManager.exportProfileBackup() }
                Button { text: qsTr("Restaurar Perfil"); onClicked: SunshineHostManager.importProfileBackup() }
                Button { text: qsTr("Verificar Atualizações"); onClicked: window.openUpdateCheck() }
            }
        }
    }

    Column {
        padding: 10
        id: settingsColumn1
        anchors.top: clancySettingsPanel.bottom
        anchors.topMargin: 16
        width: settingsPage.width / 2
        visible: settingsPage.showAdvancedSettings
        spacing: 15

        GroupBox {
            id: basicSettingsGroupBox
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 12
            title: "<font color=\"" + luarTheme.accent + "\">" + qsTr("Basic Settings") + "</font>"
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 5

                Label {
                    width: parent.width
                    id: resFPStitle
                    text: qsTr("Resolution and FPS")
                    font.pointSize: 12
                    wrapMode: Text.Wrap
                }

                Label {
                    width: parent.width
                    id: resFPSdesc
                    text: qsTr("Setting values too high for your PC or network connection may cause lag, stuttering, or errors.")
                    font.pointSize: 9
                    wrapMode: Text.Wrap
                }

                Row {
                    spacing: 5
                    width: parent.width

                    AutoResizingComboBox {
                        property int lastIndexValue

                        function addDetectedResolution(friendlyNamePrefix, rect) {
                            var indexToAdd = 0
                            for (var j = 0; j < resolutionComboBox.count; j++) {
                                var existing_width = parseInt(resolutionListModel.get(j).video_width);
                                var existing_height = parseInt(resolutionListModel.get(j).video_height);

                                if (rect.width === existing_width && rect.height === existing_height) {
                                    // Duplicate entry, skip
                                    indexToAdd = -1
                                    break
                                }
                                else if (rect.width * rect.height > existing_width * existing_height) {
                                    // Candidate entrypoint after this entry
                                    indexToAdd = j + 1
                                }
                            }

                            // Insert this display's resolution if it's not a duplicate
                            if (indexToAdd >= 0) {
                                resolutionListModel.insert(indexToAdd,
                                                           {
                                                               "text": friendlyNamePrefix+" ("+rect.width+"x"+rect.height+")",
                                                               "video_width": ""+rect.width,
                                                               "video_height": ""+rect.height,
                                                               "is_custom": false
                                                           })
                            }
                        }

                        // ignore setting the index at first, and actually set it when the component is loaded
                        Component.onCompleted: {
                            // Refresh display data before using it to build the list
                            SystemProperties.refreshDisplays()

                            // Add native and safe area resolutions for all attached displays
                            var done = false
                            for (var displayIndex = 0; !done; displayIndex++) {
                                var screenRect = SystemProperties.getNativeResolution(displayIndex);
                                var safeAreaRect = SystemProperties.getSafeAreaResolution(displayIndex);

                                if (screenRect.width === 0) {
                                    // Exceeded max count of displays
                                    done = true
                                    break
                                }

                                addDetectedResolution(qsTr("Native"), screenRect)
                                addDetectedResolution(qsTr("Native (Excluding Notch)"), safeAreaRect)
                            }

                            // Prune resolutions that are over the decoder's maximum
                            var max_pixels = SystemProperties.maximumResolution.width * SystemProperties.maximumResolution.height;
                            if (max_pixels > 0) {
                                for (var j = 0; j < resolutionComboBox.count; j++) {
                                    var existing_width = parseInt(resolutionListModel.get(j).video_width);
                                    var existing_height = parseInt(resolutionListModel.get(j).video_height);

                                    if (existing_width * existing_height > max_pixels) {
                                        resolutionListModel.remove(j)
                                        j--
                                    }
                                }
                            }

                            // load the saved width/height, and iterate through the ComboBox until a match is found
                            // and set it to that index.
                            var saved_width = StreamingPreferences.width
                            var saved_height = StreamingPreferences.height
                            var index_set = false
                            for (var i = 0; i < resolutionListModel.count; i++) {
                                var el_width = parseInt(resolutionListModel.get(i).video_width);
                                var el_height = parseInt(resolutionListModel.get(i).video_height);

                                if (saved_width === el_width && saved_height === el_height) {
                                    currentIndex = i
                                    index_set = true
                                    break
                                }
                            }

                            if (!index_set) {
                                // We did not find a match. This must be a custom resolution.
                                resolutionListModel.append({
                                                               "text": qsTr("Custom")+" ("+StreamingPreferences.width+"x"+StreamingPreferences.height+")",
                                                               "video_width": ""+StreamingPreferences.width,
                                                               "video_height": ""+StreamingPreferences.height,
                                                               "is_custom": true
                                                           })
                                currentIndex = resolutionListModel.count - 1
                            }
                            else {
                                resolutionListModel.append({
                                                               "text": qsTr("Custom"),
                                                               "video_width": "",
                                                               "video_height": "",
                                                               "is_custom": true
                                                           })
                            }

                            // Since we don't call activate() here, we need to trigger
                            // width calculation manually
                            recalculateWidth()

                            lastIndexValue = currentIndex
                        }

                        id: resolutionComboBox
                        maximumWidth: parent.width / 2
                        textRole: "text"
                        model: ListModel {
                            id: resolutionListModel
                            // Other elements may be added at runtime
                            // based on attached display resolution
                            ListElement {
                                text: qsTr("720p")
                                video_width: "1280"
                                video_height: "720"
                                is_custom: false
                            }
                            ListElement {
                                text: qsTr("1080p")
                                video_width: "1920"
                                video_height: "1080"
                                is_custom: false
                            }
                            ListElement {
                                text: qsTr("1440p")
                                video_width: "2560"
                                video_height: "1440"
                                is_custom: false
                            }
                            ListElement {
                                text: qsTr("4K")
                                video_width: "3840"
                                video_height: "2160"
                                is_custom: false
                            }
                        }

                        function updateBitrateForSelection() {
                            var selectedWidth = parseInt(resolutionListModel.get(currentIndex).video_width)
                            var selectedHeight = parseInt(resolutionListModel.get(currentIndex).video_height)

                            // Only modify the bitrate if the values actually changed
                            if (StreamingPreferences.width !== selectedWidth || StreamingPreferences.height !== selectedHeight) {
                                StreamingPreferences.width = selectedWidth
                                StreamingPreferences.height = selectedHeight

                                if (StreamingPreferences.autoAdjustBitrate) {
                                    StreamingPreferences.bitrateKbps = slider.defaultBitrateKbps
                                    slider.value = StreamingPreferences.bitrateKbps
                                }
                            }

                            lastIndexValue = currentIndex
                        }

                        // ::onActivated must be used, as it only listens for when the index is changed by a human
                        onActivated : {
                            if (resolutionListModel.get(currentIndex).is_custom) {
                                customResolutionDialog.open()
                            }
                            else {
                                updateBitrateForSelection()
                            }
                        }

                        NavigableDialog {
                            id: customResolutionDialog
                            standardButtons: Dialog.Ok | Dialog.Cancel
                            onOpened: {
                                // Force keyboard focus on the textbox so keyboard navigation works
                                widthField.forceActiveFocus()

                                // standardButton() was added in Qt 5.10, so we must check for it first
                                if (customResolutionDialog.standardButton) {
                                    customResolutionDialog.standardButton(Dialog.Ok).enabled = customResolutionDialog.isInputValid()
                                }
                            }

                            onClosed: {
                                widthField.clear()
                                heightField.clear()
                            }

                            onRejected: {
                                resolutionComboBox.currentIndex = resolutionComboBox.lastIndexValue
                            }

                            function isInputValid() {
                                // If we have text in either textbox that isn't valid,
                                // reject the input.
                                if ((!widthField.acceptableInput && widthField.text) ||
                                        (!heightField.acceptableInput && heightField.text)) {
                                    return false
                                }

                                // The textboxes need to have text or placeholder text
                                if ((!widthField.text && !widthField.placeholderText) ||
                                        (!heightField.text && !heightField.placeholderText)) {
                                    return false
                                }

                                return true
                            }

                            onAccepted: {
                                // Reject if there's invalid input
                                if (!isInputValid()) {
                                    reject()
                                    return
                                }

                                var width = widthField.text ? Number.fromLocaleString(Qt.locale(), widthField.text).toString() : widthField.placeholderText
                                var height = heightField.text ? Number.fromLocaleString(Qt.locale(), heightField.text).toString() : heightField.placeholderText

                                // Find and update the custom entry
                                for (var i = 0; i < resolutionListModel.count; i++) {
                                    if (resolutionListModel.get(i).is_custom) {
                                        resolutionListModel.setProperty(i, "video_width", width)
                                        resolutionListModel.setProperty(i, "video_height", height)
                                        resolutionListModel.setProperty(i, "text", qsTr("Custom")+" ("+width+"x"+height+")")

                                        // Now update the bitrate using the custom resolution
                                        resolutionComboBox.currentIndex = i
                                        resolutionComboBox.updateBitrateForSelection()

                                        // Update the combobox width too
                                        resolutionComboBox.recalculateWidth()
                                        break
                                    }
                                }
                            }

                            ColumnLayout {
                                Label {
                                    text: qsTr("Custom resolutions are not officially supported by GeForce Experience, so it will not set your host display resolution. You will need to set it manually while in game.") + "\n\n" +
                                          qsTr("Resolutions that are not supported by your client or host PC may cause streaming errors.") + "\n"
                                    wrapMode: Label.WordWrap
                                    Layout.maximumWidth: 300
                                }

                                Label {
                                    text: qsTr("Enter a custom resolution:")
                                    font.bold: true
                                }

                                RowLayout {
                                    TextField {
                                        id: widthField
                                        maximumLength: 5
                                        inputMethodHints: Qt.ImhDigitsOnly
                                        placeholderText: resolutionListModel.get(resolutionComboBox.currentIndex).video_width
                                        validator: IntValidator{bottom:256; top:8192}
                                        focus: true

                                        onTextChanged: {
                                            // standardButton() was added in Qt 5.10, so we must check for it first
                                            if (customResolutionDialog.standardButton) {
                                                customResolutionDialog.standardButton(Dialog.Ok).enabled = customResolutionDialog.isInputValid()
                                            }
                                        }

                                        Keys.onReturnPressed: {
                                            customResolutionDialog.accept()
                                        }

                                        Keys.onEnterPressed: {
                                            customResolutionDialog.accept()
                                        }
                                    }

                                    Label {
                                        text: "x"
                                        font.bold: true
                                    }

                                    TextField {
                                        id: heightField
                                        maximumLength: 5
                                        inputMethodHints: Qt.ImhDigitsOnly
                                        placeholderText: resolutionListModel.get(resolutionComboBox.currentIndex).video_height
                                        validator: IntValidator{bottom:256; top:8192}

                                        onTextChanged: {
                                            // standardButton() was added in Qt 5.10, so we must check for it first
                                            if (customResolutionDialog.standardButton) {
                                                customResolutionDialog.standardButton(Dialog.Ok).enabled = customResolutionDialog.isInputValid()
                                            }
                                        }

                                        Keys.onReturnPressed: {
                                            customResolutionDialog.accept()
                                        }

                                        Keys.onEnterPressed: {
                                            customResolutionDialog.accept()
                                        }
                                    }
                                }
                            }
                        }
                    }

                    AutoResizingComboBox {
                        property int lastIndexValue

                        function updateBitrateForSelection() {
                            // Only modify the bitrate if the values actually changed
                            var selectedFps = parseInt(model.get(fpsComboBox.currentIndex).video_fps)
                            if (StreamingPreferences.fps !== selectedFps) {
                                StreamingPreferences.fps = selectedFps

                                if (StreamingPreferences.autoAdjustBitrate) {
                                    StreamingPreferences.bitrateKbps = slider.defaultBitrateKbps
                                    slider.value = StreamingPreferences.bitrateKbps
                                }
                            }

                            lastIndexValue = currentIndex
                        }

                        NavigableDialog {
                            function isInputValid() {
                                // If we have text that isn't valid, reject the input.
                                if (!fpsField.acceptableInput && fpsField.text) {
                                    return false
                                }

                                // The textbox needs to have text or placeholder text
                                if (!fpsField.text && !fpsField.placeholderText) {
                                    return false
                                }

                                return true
                            }

                            id: customFpsDialog
                            standardButtons: Dialog.Ok | Dialog.Cancel
                            onOpened: {
                                // Force keyboard focus on the textbox so keyboard navigation works
                                fpsField.forceActiveFocus()

                                // standardButton() was added in Qt 5.10, so we must check for it first
                                if (customFpsDialog.standardButton) {
                                    customFpsDialog.standardButton(Dialog.Ok).enabled = customFpsDialog.isInputValid()
                                }
                            }

                            onClosed: {
                                fpsField.clear()
                            }

                            onRejected: {
                                fpsComboBox.currentIndex = fpsComboBox.lastIndexValue
                            }

                            onAccepted: {
                                // Reject if there's invalid input
                                if (!isInputValid()) {
                                    reject()
                                    return
                                }

                                var fps = fpsField.text ? Number.fromLocaleString(Qt.locale(), fpsField.text).toString() : fpsField.placeholderText

                                // Find and update the custom entry
                                for (var i = 0; i < fpsListModel.count; i++) {
                                    if (fpsListModel.get(i).is_custom) {
                                        fpsListModel.setProperty(i, "video_fps", fps)
                                        fpsListModel.setProperty(i, "text", qsTr("Custom (%1 FPS)").arg(fps))

                                        // Now update the bitrate using the custom resolution
                                        fpsComboBox.currentIndex = i
                                        fpsComboBox.updateBitrateForSelection()

                                        // Update the combobox width too
                                        fpsComboBox.recalculateWidth()
                                        break
                                    }
                                }
                            }

                            ColumnLayout {
                                Label {
                                    text: qsTr("Enter a custom frame rate:")
                                    font.bold: true
                                }

                                RowLayout {
                                    TextField {
                                        id: fpsField
                                        maximumLength: 4
                                        inputMethodHints: Qt.ImhDigitsOnly
                                        placeholderText: fpsListModel.get(fpsComboBox.currentIndex).video_fps
                                        validator: IntValidator{bottom:10; top:9999}
                                        focus: true

                                        onTextChanged: {
                                            // standardButton() was added in Qt 5.10, so we must check for it first
                                            if (customFpsDialog.standardButton) {
                                                customFpsDialog.standardButton(Dialog.Ok).enabled = customFpsDialog.isInputValid()
                                            }
                                        }

                                        Keys.onReturnPressed: {
                                            customFpsDialog.accept()
                                        }

                                        Keys.onEnterPressed: {
                                            customFpsDialog.accept()
                                        }
                                    }
                                }
                            }
                        }

                        function addRefreshRateOrdered(fpsListModel, refreshRate, description, custom) {
                            var indexToAdd = 0
                            for (var j = 0; j < fpsListModel.count; j++) {
                                var existing_fps = parseInt(fpsListModel.get(j).video_fps);

                                if (refreshRate === existing_fps || (custom && fpsListModel.get(j).is_custom)) {
                                    // Duplicate entry, skip
                                    indexToAdd = -1
                                    break
                                }
                                else if (refreshRate > existing_fps) {
                                    // Candidate entrypoint after this entry
                                    indexToAdd = j + 1
                                }
                            }

                            // Insert this frame rate if it's not a duplicate
                            if (indexToAdd >= 0) {
                                // Custom values always go at the end of the list
                                if (custom) {
                                    indexToAdd = fpsListModel.count
                                }

                                fpsListModel.insert(indexToAdd,
                                                    {
                                                        "text": description,
                                                        "video_fps": ""+refreshRate,
                                                        "is_custom": custom
                                                    })
                            }

                            return indexToAdd
                        }

                        function reinitialize() {
                            // Add native refresh rate for all attached displays
                            var done = false
                            for (var displayIndex = 0; !done; displayIndex++) {
                                var refreshRate = SystemProperties.getRefreshRate(displayIndex);
                                if (refreshRate === 0) {
                                    // Exceeded max count of displays
                                    done = true
                                    break
                                }

                                addRefreshRateOrdered(fpsListModel, refreshRate, qsTr("%1 FPS").arg(refreshRate), false)
                            }

                            var saved_fps = StreamingPreferences.fps
                            var found = false
                            for (var i = 0; i < model.count; i++) {
                                var el_fps = parseInt(model.get(i).video_fps);

                                // Look for a matching frame rate
                                if (saved_fps === el_fps) {
                                    currentIndex = i
                                    found = true
                                    break
                                }
                            }

                            // If we didn't find one, add a custom frame rate for the current value
                            if (!found) {
                                currentIndex = addRefreshRateOrdered(model, saved_fps, qsTr("Custom (%1 FPS)").arg(saved_fps), true)
                            }
                            else {
                                addRefreshRateOrdered(model, "", qsTr("Custom"), true)
                            }

                            recalculateWidth()

                            lastIndexValue = currentIndex
                        }

                        // ignore setting the index at first, and actually set it when the component is loaded
                        Component.onCompleted: {
                            reinitialize()
                            languageChanged.connect(reinitialize)
                        }

                        model: ListModel {
                            id: fpsListModel
                            // Other elements may be added at runtime
                            ListElement {
                                text: qsTr("30 FPS")
                                video_fps: "30"
                                is_custom: false
                            }
                            ListElement {
                                text: qsTr("60 FPS")
                                video_fps: "60"
                                is_custom: false
                            }
                        }

                        id: fpsComboBox
                        maximumWidth: parent.width / 2
                        textRole: "text"
                        // ::onActivated must be used, as it only listens for when the index is changed by a human
                        onActivated : {
                            if (model.get(currentIndex).is_custom) {
                                customFpsDialog.open()
                            }
                            else {
                                updateBitrateForSelection()
                            }
                        }
                    }
                }

                Label {
                    width: parent.width
                    id: bitrateTitle
                    text: qsTr("Video bitrate:")
                    font.pointSize: 12
                    wrapMode: Text.Wrap
                }

                Label {
                    width: parent.width
                    id: bitrateDesc
                    text: qsTr("Lower the bitrate on slower connections. Raise the bitrate to increase image quality.")
                    font.pointSize: 9
                    wrapMode: Text.Wrap
                }

                Row {
                    width: parent.width
                    spacing: 5

                    Slider {
                        id: slider

                        property int defaultBitrateKbps: Math.max(from, Math.min(StreamingPreferences.getDefaultBitrate(StreamingPreferences.width,
                                                                                                                         StreamingPreferences.height,
                                                                                                                         StreamingPreferences.fps,
                                                                                                                         StreamingPreferences.enableYUV444),
                                                                                 to))

                        value: StreamingPreferences.bitrateKbps

                        stepSize: 500
                        from : 500
                        to: StreamingPreferences.unlockBitrate ? 500000 : 150000

                        snapMode: "SnapOnRelease"
                        width: Math.min(bitrateDesc.implicitWidth, parent.width - (resetBitrateButton.visible ? resetBitrateButton.width + parent.spacing : 0))

                        onValueChanged: {
                            bitrateTitle.text = qsTr("Video bitrate: %1 Mbps").arg(value / 1000.0)
                            StreamingPreferences.bitrateKbps = value
                        }

                        onMoved: {
                            StreamingPreferences.autoAdjustBitrate = false
                        }

                        Component.onCompleted: {
                            // Refresh the text after translations change
                            languageChanged.connect(valueChanged)
                        }
                    }

                    Button {
                        id: resetBitrateButton
                        text: qsTr("Use Default (%1 Mbps)").arg(slider.defaultBitrateKbps / 1000.0)
                        visible: StreamingPreferences.bitrateKbps !== slider.defaultBitrateKbps
                        onClicked: {
                            StreamingPreferences.bitrateKbps = slider.defaultBitrateKbps
                            StreamingPreferences.autoAdjustBitrate = true
                            slider.value = slider.defaultBitrateKbps
                        }
                    }
                }

                Label {
                    width: parent.width
                    id: windowModeTitle
                    text: qsTr("Display mode")
                    font.pointSize: 12
                    wrapMode: Text.Wrap
                    visible: SystemProperties.hasDesktopEnvironment
                }

                AutoResizingComboBox {
                    // This is used on initialization and upon retranslation
                    function reinitialize() {
                        if (!visible) {
                            // Do nothing if the control won't even be visible
                            return
                        }

                        windowModeListModel.clear()
                        windowModeListModel.append({
                                                       text: qsTr("Fullscreen"),
                                                       val: StreamingPreferences.WM_FULLSCREEN
                                                   })

                        windowModeListModel.append({
                                                       text: qsTr("Borderless windowed"),
                                                       val: StreamingPreferences.WM_FULLSCREEN_DESKTOP
                                                   })

                        windowModeListModel.append({
                                                       text: qsTr("Windowed"),
                                                       val: StreamingPreferences.WM_WINDOWED
                                                   })

                        // Set the recommended option based on the OS
                        for (var i = 0; i < windowModeListModel.count; i++) {
                            var thisWm = windowModeListModel.get(i).val;
                            if (thisWm === StreamingPreferences.recommendedFullScreenMode) {
                                windowModeListModel.get(i).text += " " + qsTr("(Recommended)")
                                windowModeListModel.move(i, 0, 1)
                                break
                            }
                        }

                        currentIndex = 0

                        // Set the current value based on the saved preferences
                        var savedWm = StreamingPreferences.windowMode
                        for (i = 0; i < windowModeListModel.count; i++) {
                             thisWm = windowModeListModel.get(i).val;
                             if (savedWm === thisWm) {
                                 currentIndex = i
                                 break
                             }
                        }

                        activated(currentIndex)
                    }

                    Component.onCompleted: {
                        reinitialize()
                        languageChanged.connect(reinitialize)
                    }

                    id: windowModeComboBox
                    visible: SystemProperties.hasDesktopEnvironment
                    enabled: !SystemProperties.rendererAlwaysFullScreen
                    hoverEnabled: true
                    textRole: "text"
                    model: ListModel {
                        id: windowModeListModel
                    }
                    onActivated: {
                        StreamingPreferences.windowMode = windowModeListModel.get(currentIndex).val
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Fullscreen generally provides the best performance, but borderless windowed may work better with features like macOS Spaces, Alt+Tab, screenshot tools, on-screen overlays, etc.")
                }

                Row {
                    spacing: 5
                    width: parent.width

                    CheckBox {
                        id: vsyncCheck
                        hoverEnabled: true
                        text: qsTr("V-Sync")
                        font.pointSize:  12
                        checked: StreamingPreferences.enableVsync
                        onCheckedChanged: {
                            StreamingPreferences.enableVsync = checked
                        }

                        ToolTip.delay: 1000
                        ToolTip.timeout: 5000
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Disabling V-Sync allows sub-frame rendering latency, but it can display visible tearing")
                    }

                    CheckBox {
                        id: framePacingCheck
                        hoverEnabled: true
                        text: qsTr("Frame pacing")
                        font.pointSize:  12
                        enabled: StreamingPreferences.enableVsync
                        checked: StreamingPreferences.enableVsync && StreamingPreferences.framePacing
                        onCheckedChanged: {
                            StreamingPreferences.framePacing = checked
                        }
                        ToolTip.delay: 1000
                        ToolTip.timeout: 5000
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Frame pacing reduces micro-stutter by delaying frames that come in too early")
                    }
                }

                CheckBox {
                    id: enableHdr
                    width: parent.width
                    text: qsTr("Enable HDR")
                    font.pointSize: 12

                    enabled: SystemProperties.supportsHdr
                    checked: enabled && StreamingPreferences.enableHdr
                    onCheckedChanged: {
                        StreamingPreferences.enableHdr = checked
                    }

                    // Updating StreamingPreferences.videoCodecConfig is handled above

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: enabled ?
                                      qsTr("The stream will be HDR-capable, but some games may require an HDR monitor on your host PC to enable HDR mode.")
                                    :
                                      qsTr("HDR streaming is not supported on this PC.")
                }
            }
        }

        GroupBox {

            id: audioSettingsGroupBox
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 12
            title: "<font color=\"" + luarTheme.accent + "\">" + qsTr("Audio Settings") + "</font>"
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 5

                Label {
                    width: parent.width
                    id: resAudioTitle
                    text: qsTr("Audio configuration")
                    font.pointSize: 12
                    wrapMode: Text.Wrap
                }

                AutoResizingComboBox {
                    // ignore setting the index at first, and actually set it when the component is loaded
                    Component.onCompleted: {
                        var saved_audio = StreamingPreferences.audioConfig
                        currentIndex = 0
                        for (var i = 0; i < audioListModel.count; i++) {
                            var el_audio = audioListModel.get(i).val;
                            if (saved_audio === el_audio) {
                                currentIndex = i
                                break
                            }
                        }
                        activated(currentIndex)
                    }

                    id: audioComboBox
                    textRole: "text"
                    model: ListModel {
                        id: audioListModel
                        ListElement {
                            text: qsTr("Stereo")
                            val: StreamingPreferences.AC_STEREO
                        }
                        ListElement {
                            text: qsTr("5.1 surround sound")
                            val: StreamingPreferences.AC_51_SURROUND
                        }
                        ListElement {
                            text: qsTr("7.1 surround sound")
                            val: StreamingPreferences.AC_71_SURROUND
                        }
                    }
                    // ::onActivated must be used, as it only listens for when the index is changed by a human
                    onActivated : {
                        StreamingPreferences.audioConfig = audioListModel.get(currentIndex).val
                    }
                }


                CheckBox {
                    id: audioPcCheck
                    width: parent.width
                    text: qsTr("Mute host PC speakers while streaming")
                    font.pointSize: 12
                    checked: !StreamingPreferences.playAudioOnHost
                    onCheckedChanged: {
                        StreamingPreferences.playAudioOnHost = !checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("You must restart any game currently in progress for this setting to take effect")
                }

                CheckBox {
                    id: muteOnFocusLossCheck
                    width: parent.width
                    text: qsTr("Mute audio stream when Moonlight is not the active window")
                    font.pointSize: 12
                    visible: SystemProperties.hasDesktopEnvironment
                    checked: StreamingPreferences.muteOnFocusLoss
                    onCheckedChanged: {
                        StreamingPreferences.muteOnFocusLoss = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Mutes Moonlight's audio when you Alt+Tab out of the stream or click on a different window.")
                }
            }
        }

        GroupBox {
            id: hostSettingsGroupBox
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 12
            title: "<font color=\"" + luarTheme.accent + "\">" + qsTr("Host Settings") + "</font>"
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 5

                CheckBox {
                    id: optimizeGameSettingsCheck
                    width: parent.width
                    text: qsTr("Optimize game settings for streaming")
                    font.pointSize:  12
                    checked: StreamingPreferences.gameOptimizations
                    onCheckedChanged: {
                        StreamingPreferences.gameOptimizations = checked
                    }
                }

                CheckBox {
                    id: quitAppAfter
                    width: parent.width
                    text: qsTr("Quit app on host PC after ending stream")
                    font.pointSize: 12
                    checked: StreamingPreferences.quitAppAfter
                    onCheckedChanged: {
                        StreamingPreferences.quitAppAfter = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("This will close the app or game you are streaming when you end your stream. You will lose any unsaved progress!")
                }
            }
        }

        GroupBox {
            id: uiSettingsGroupBox
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 12
            title: "<font color=\"" + luarTheme.accent + "\">" + qsTr("UI Settings") + "</font>"
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 5

                Label {
                    width: parent.width
                    id: languageTitle
                    text: qsTr("Language")
                    font.pointSize: 12
                    wrapMode: Text.Wrap
                }

                AutoResizingComboBox {
                    // ignore setting the index at first, and actually set it when the component is loaded
                    Component.onCompleted: {
                        var saved_language = StreamingPreferences.language
                        currentIndex = 0
                        for (var i = 0; i < languageListModel.count; i++) {
                            var el_language = languageListModel.get(i).val;
                            if (saved_language === el_language) {
                                currentIndex = i
                                break
                            }
                        }

                        activated(currentIndex)
                    }

                    id: languageComboBox
                    textRole: "text"
                    model: ListModel {
                        id: languageListModel
                        ListElement {
                            text: qsTr("Automatic")
                            val: StreamingPreferences.LANG_AUTO
                        }
                        ListElement {
                            text: "Deutsch" // German
                            val: StreamingPreferences.LANG_DE
                        }
                        ListElement {
                            text: "English"
                            val: StreamingPreferences.LANG_EN
                        }
                        ListElement {
                            text: "Français" // French
                            val: StreamingPreferences.LANG_FR
                        }
                        ListElement {
                            text: "简体中文" // Simplified Chinese
                            val: StreamingPreferences.LANG_ZH_CN
                        }
                        ListElement {
                            text: "Norwegian Bokmål"
                            val: StreamingPreferences.LANG_NB_NO
                        }
                        ListElement {
                            text: "русский" // Russian
                            val: StreamingPreferences.LANG_RU
                        }
                        ListElement {
                            text: "Español" // Spanish
                            val: StreamingPreferences.LANG_ES
                        }
                        ListElement {
                            text: "日本語" // Japanese
                            val: StreamingPreferences.LANG_JA
                        }
                        ListElement {
                            text: "Tiếng Việt" // Vietnamese
                            val: StreamingPreferences.LANG_VI
                        }
                        ListElement {
                            text: "ภาษาไทย" // Thai
                            val: StreamingPreferences.LANG_TH
                        }
                        ListElement {
                            text: "한국어" // Korean
                            val: StreamingPreferences.LANG_KO
                        }
                        ListElement {
                            text: "Magyar" // Hungarian
                            val: StreamingPreferences.LANG_HU
                        }
                        ListElement {
                            text: "Nederlands" // Dutch
                            val: StreamingPreferences.LANG_NL
                        }
                        ListElement {
                            text: "Svenska" // Swedish
                            val: StreamingPreferences.LANG_SV
                        }
                        ListElement {
                            text: "Türkçe" // Turkish
                            val: StreamingPreferences.LANG_TR
                        }
                        /* ListElement {
                            text: "Українська" // Ukrainian
                            val: StreamingPreferences.LANG_UK
                        } */
                        ListElement {
                            text: "繁體中文" // Traditional Chinese
                            val: StreamingPreferences.LANG_ZH_TW
                        }
                        ListElement {
                            text: "Português" // Portuguese
                            val: StreamingPreferences.LANG_PT
                        }
                        ListElement {
                            text: "Português do Brasil" // Brazilian Portuguese
                            val: StreamingPreferences.LANG_PT_BR
                        }
                        ListElement {
                            text: "Ελληνικά" // Greek
                            val: StreamingPreferences.LANG_EL
                        }
                        ListElement {
                            text: "Italiano" // Italian
                            val: StreamingPreferences.LANG_IT
                        }
                        /* ListElement {
                            text: "हिन्दी, हिंदी" // Hindi
                            val: StreamingPreferences.LANG_HI
                        } */
                        ListElement {
                            text: "Język polski" // Polish
                            val: StreamingPreferences.LANG_PL
                        }
                        ListElement {
                            text: "Čeština" // Czech
                            val: StreamingPreferences.LANG_CS
                        }
                        /* ListElement {
                            text: "עִבְרִית" // Hebrew
                            val: StreamingPreferences.LANG_HE
                        } */
                        /* ListElement {
                            text: "کرمانجیی خواروو" // Central Kurdish
                            val: StreamingPreferences.LANG_CKB
                        } */
                        /* ListElement {
                            text: "Lietuvių kalba" // Lithuanian
                            val: StreamingPreferences.LANG_LT
                        } */
                        /* ListElement {
                            text: "Eesti" // Estonian
                            val: StreamingPreferences.LANG_ET
                        } */
                        ListElement {
                            text: "Български" // Bulgarian
                            val: StreamingPreferences.LANG_BG
                        }
                        /* ListElement {
                            text: "Esperanto"
                            val: StreamingPreferences.LANG_EO
                        } */
                        ListElement {
                            text: "தமிழ்" // Tamil
                            val: StreamingPreferences.LANG_TA
                        }
                    }
                    // ::onActivated must be used, as it only listens for when the index is changed by a human
                    onActivated : {
                        // Retranslating is expensive, so only do it if the language actually changed
                        var new_language = languageListModel.get(currentIndex).val
                        if (StreamingPreferences.language !== new_language) {
                            StreamingPreferences.language = languageListModel.get(currentIndex).val
                            if (!StreamingPreferences.retranslate()) {
                                ToolTip.show(qsTr("You must restart Moonlight for this change to take effect"), 5000)
                            }
                            else {
                                // Force the back operation to pop any AppView pages that exist.
                                // The AppView stops working after retranslate() for some reason.
                                window.clearOnBack = true

                                // Signal other controls to adjust their text
                                languageChanged()
                            }
                        }
                    }
                }

                Label {
                    width: parent.width
                    id: uiDisplayModeTitle
                    text: qsTr("GUI display mode")
                    font.pointSize: 12
                    wrapMode: Text.Wrap
                    visible: SystemProperties.hasDesktopEnvironment
                }

                AutoResizingComboBox {
                    // ignore setting the index at first, and actually set it when the component is loaded
                    Component.onCompleted: {
                        if (!visible) {
                            // Do nothing if the control won't even be visible
                            return
                        }

                        var saved_uidisplaymode = StreamingPreferences.uiDisplayMode
                        currentIndex = 0
                        for (var i = 0; i < uiDisplayModeListModel.count; i++) {
                            var el_uidisplaymode = uiDisplayModeListModel.get(i).val;
                            if (saved_uidisplaymode === el_uidisplaymode) {
                                currentIndex = i
                                break
                            }
                        }

                        activated(currentIndex)
                    }

                    id: uiDisplayModeComboBox
                    visible: SystemProperties.hasDesktopEnvironment
                    textRole: "text"
                    model: ListModel {
                        id: uiDisplayModeListModel
                        ListElement {
                            text: qsTr("Windowed")
                            val: StreamingPreferences.UI_WINDOWED
                        }
                        ListElement {
                            text: qsTr("Maximized")
                            val: StreamingPreferences.UI_MAXIMIZED
                        }   
                        ListElement {
                            text: qsTr("Fullscreen")
                            val: StreamingPreferences.UI_FULLSCREEN
                        }
                    }
                    // ::onActivated must be used, as it only listens for when the index is changed by a human
                    onActivated : {
                        StreamingPreferences.uiDisplayMode = uiDisplayModeListModel.get(currentIndex).val
                    }
                }

                CheckBox {
                    id: connectionWarningsCheck
                    width: parent.width
                    text: qsTr("Show connection quality warnings")
                    font.pointSize: 12
                    checked: StreamingPreferences.connectionWarnings
                    onCheckedChanged: {
                        StreamingPreferences.connectionWarnings = checked
                    }
                }

                CheckBox {
                    id: configurationWarningsCheck
                    width: parent.width
                    text: qsTr("Show configuration warnings")
                    font.pointSize: 12
                    checked: StreamingPreferences.configurationWarnings
                    onCheckedChanged: {
                        StreamingPreferences.configurationWarnings = checked
                    }
                }

                CheckBox {
                    visible: SystemProperties.hasDiscordIntegration
                    id: discordPresenceCheck
                    width: parent.width
                    text: qsTr("Discord Rich Presence integration")
                    font.pointSize: 12
                    checked: StreamingPreferences.richPresence
                    onCheckedChanged: {
                        StreamingPreferences.richPresence = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Updates your Discord status to display the name of the game you're streaming.")
                }

                CheckBox {
                    id: keepAwakeCheck
                    width: parent.width
                    text: qsTr("Keep the display awake while streaming")
                    font.pointSize: 12
                    checked: StreamingPreferences.keepAwake
                    onCheckedChanged: {
                        StreamingPreferences.keepAwake = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Prevents the screensaver from starting or the display from going to sleep while streaming.")
                }
            }
        }
    }

    Column {
        padding: 10
        rightPadding: 20
        anchors.left: settingsColumn1.right
        anchors.top: clancySettingsPanel.bottom
        anchors.topMargin: 16
        visible: settingsPage.showAdvancedSettings
        id: settingsColumn2
        width: settingsPage.width / 2
        spacing: 15

        GroupBox {
            id: inputSettingsGroupBox
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 12
            title: "<font color=\"" + luarTheme.accent + "\">" + qsTr("Input Settings") + "</font>"
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 5

                CheckBox {
                    id: absoluteMouseCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Optimize mouse for remote desktop instead of games")
                    font.pointSize:  12
                    checked: StreamingPreferences.absoluteMouseMode
                    onCheckedChanged: {
                        StreamingPreferences.absoluteMouseMode = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 10000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("This enables seamless mouse control without capturing the client's mouse cursor. It is ideal for remote desktop usage but will not work in most games.") + " " +
                                  qsTr("You can toggle this while streaming using Ctrl+Alt+Shift+M.") + "\n\n" +
                                  qsTr("NOTE: Due to a bug in GeForce Experience, this option may not work properly if your host PC has multiple monitors.")
                }

                Row {
                    spacing: 5
                    width: parent.width

                    CheckBox {
                        id: captureSysKeysCheck
                        hoverEnabled: true
                        text: qsTr("Capture system keyboard shortcuts")
                        font.pointSize: 12
                        enabled: SystemProperties.hasDesktopEnvironment
                        checked: StreamingPreferences.captureSysKeysMode !== StreamingPreferences.CSK_OFF || !SystemProperties.hasDesktopEnvironment

                        ToolTip.delay: 1000
                        ToolTip.timeout: 10000
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("This enables the capture of system-wide keyboard shortcuts like Alt+Tab that would normally be handled by the client OS while streaming.") + "\n\n" +
                                      qsTr("NOTE: Certain keyboard shortcuts like Ctrl+Alt+Del on Windows cannot be intercepted by any application, including Moonlight.")
                    }

                    AutoResizingComboBox {
                        // ignore setting the index at first, and actually set it when the component is loaded
                        Component.onCompleted: {
                            if (!visible) {
                                // Do nothing if the control won't even be visible
                                return
                            }

                            var saved_syskeysmode = StreamingPreferences.captureSysKeysMode
                            currentIndex = 0
                            for (var i = 0; i < captureSysKeysModeListModel.count; i++) {
                                var el_syskeysmode = captureSysKeysModeListModel.get(i).val;
                                if (saved_syskeysmode === el_syskeysmode) {
                                    currentIndex = i
                                    break
                                }
                            }

                            activated(currentIndex)
                        }

                        enabled: captureSysKeysCheck.checked && captureSysKeysCheck.enabled
                        textRole: "text"
                        model: ListModel {
                            id: captureSysKeysModeListModel
                            ListElement {
                                text: qsTr("in fullscreen")
                                val: StreamingPreferences.CSK_FULLSCREEN
                            }
                            ListElement {
                                text: qsTr("always")
                                val: StreamingPreferences.CSK_ALWAYS
                            }
                        }

                        function updatePref() {
                            if (!captureSysKeysCheck.enabled) {
                                return
                            }

                            if (!enabled) {
                                StreamingPreferences.captureSysKeysMode = StreamingPreferences.CSK_OFF
                            }
                            else {
                                StreamingPreferences.captureSysKeysMode = captureSysKeysModeListModel.get(currentIndex).val
                            }
                        }

                        // ::onActivated must be used, as it only listens for when the index is changed by a human
                        onActivated: {
                            updatePref()
                        }

                        // This handles transition of the checkbox state
                        onEnabledChanged: {
                            updatePref()
                        }
                    }
                }

                CheckBox {
                    id: absoluteTouchCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Use touchscreen as a virtual trackpad")
                    font.pointSize:  12
                    checked: !StreamingPreferences.absoluteTouchMode
                    onCheckedChanged: {
                        StreamingPreferences.absoluteTouchMode = !checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("When checked, the touchscreen acts like a trackpad. When unchecked, the touchscreen will directly control the mouse pointer.")
                }

                CheckBox {
                    id: swapMouseButtonsCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Swap left and right mouse buttons")
                    font.pointSize:  12
                    checked: StreamingPreferences.swapMouseButtons
                    onCheckedChanged: {
                        StreamingPreferences.swapMouseButtons = checked
                    }
                }

                CheckBox {
                    id: reverseScrollButtonsCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Reverse mouse scrolling direction")
                    font.pointSize: 12
                    checked: StreamingPreferences.reverseScrollDirection
                    onCheckedChanged: {
                        StreamingPreferences.reverseScrollDirection = checked
                    }
                }
            }
        }

        GroupBox {
            id: gamepadSettingsGroupBox
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 12
            title: "<font color=\"" + luarTheme.accent + "\">" + qsTr("Gamepad Settings") + "</font>"
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 5

                CheckBox {
                    id: swapFaceButtonsCheck
                    width: parent.width
                    text: qsTr("Swap A/B and X/Y gamepad buttons")
                    font.pointSize: 12
                    checked: StreamingPreferences.swapFaceButtons
                    onCheckedChanged: {
                        StreamingPreferences.swapFaceButtons = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("This switches gamepads into a Nintendo-style button layout")
                }

                CheckBox {
                    id: singleControllerCheck
                    width: parent.width
                    text: qsTr("Force gamepad #1 always connected")
                    font.pointSize:  12
                    checked: !StreamingPreferences.multiController
                    onCheckedChanged: {
                        StreamingPreferences.multiController = !checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Forces a single gamepad to always stay connected to the host, even if no gamepads are actually connected to this PC.") + " " +
                                  qsTr("Only enable this option when streaming a game that doesn't support gamepads being connected after startup.")
                }

                CheckBox {
                    id: gamepadMouseCheck
                    hoverEnabled: true
                    width: parent.width
                    text: qsTr("Enable mouse control with gamepads by holding the 'Start' button")
                    font.pointSize: 12
                    checked: StreamingPreferences.gamepadMouse
                    onCheckedChanged: {
                        StreamingPreferences.gamepadMouse = checked
                    }
                }

                CheckBox {
                    id: backgroundGamepadCheck
                    width: parent.width
                    text: qsTr("Process gamepad input when Moonlight is in the background")
                    font.pointSize: 12
                    visible: SystemProperties.hasDesktopEnvironment
                    checked: StreamingPreferences.backgroundGamepad
                    onCheckedChanged: {
                        StreamingPreferences.backgroundGamepad = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Allows Moonlight to capture gamepad inputs even if it's not the current window in focus")
                }
            }
        }

        GroupBox {
            id: advancedSettingsGroupBox
            width: (parent.width - (parent.leftPadding + parent.rightPadding))
            padding: 12
            title: "<font color=\"" + luarTheme.accent + "\">" + qsTr("Advanced Settings") + "</font>"
            font.pointSize: 12

            Column {
                anchors.fill: parent
                spacing: 5

                Label {
                    width: parent.width
                    id: resVDSTitle
                    text: qsTr("Video decoder")
                    font.pointSize: 12
                    wrapMode: Text.Wrap
                }

                AutoResizingComboBox {
                    // ignore setting the index at first, and actually set it when the component is loaded
                    Component.onCompleted: {
                        var saved_vds = StreamingPreferences.videoDecoderSelection
                        currentIndex = 0
                        for (var i = 0; i < decoderListModel.count; i++) {
                            var el_vds = decoderListModel.get(i).val;
                            if (saved_vds === el_vds) {
                                currentIndex = i
                                break
                            }
                        }
                        activated(currentIndex)
                    }

                    id: decoderComboBox
                    textRole: "text"
                    model: ListModel {
                        id: decoderListModel
                        ListElement {
                            text: qsTr("Automatic (Recommended)")
                            val: StreamingPreferences.VDS_AUTO
                        }
                        ListElement {
                            text: qsTr("Force software decoding")
                            val: StreamingPreferences.VDS_FORCE_SOFTWARE
                        }
                        ListElement {
                            text: qsTr("Force hardware decoding")
                            val: StreamingPreferences.VDS_FORCE_HARDWARE
                        }
                    }
                    // ::onActivated must be used, as it only listens for when the index is changed by a human
                    onActivated: {
                        if (enabled) {
                            StreamingPreferences.videoDecoderSelection = decoderListModel.get(currentIndex).val
                        }
                    }
                }

                Label {
                    width: parent.width
                    id: resVCCTitle
                    text: qsTr("Video codec")
                    font.pointSize: 12
                    wrapMode: Text.Wrap
                }

                AutoResizingComboBox {
                    // ignore setting the index at first, and actually set it when the component is loaded
                    Component.onCompleted: {
                        var saved_vcc = StreamingPreferences.videoCodecConfig

                        // Default to Automatic (relevant if HDR is enabled,
                        // where we will match none of the codecs in the list)
                        currentIndex = 0

                        for(var i = 0; i < codecListModel.count; i++) {
                            var el_vcc = codecListModel.get(i).val;
                            if (saved_vcc === el_vcc) {
                                currentIndex = i
                                break
                            }
                        }

                        activated(currentIndex)
                    }

                    id: codecComboBox
                    textRole: "text"
                    model: ListModel {
                        id: codecListModel
                        ListElement {
                            text: qsTr("Automatic (Recommended)")
                            val: StreamingPreferences.VCC_AUTO
                        }
                        ListElement {
                            text: qsTr("H.264")
                            val: StreamingPreferences.VCC_FORCE_H264
                        }
                        ListElement {
                            text: qsTr("HEVC (H.265)")
                            val: StreamingPreferences.VCC_FORCE_HEVC
                        }
                        ListElement {
                            text: qsTr("AV1")
                            val: StreamingPreferences.VCC_FORCE_AV1
                        }
                    }
                    // ::onActivated must be used, as it only listens for when the index is changed by a human
                    onActivated : {
                        if (enabled) {
                            StreamingPreferences.videoCodecConfig = codecListModel.get(currentIndex).val
                        }
                    }
                }

                Label {
                    width: parent.width
                    id: rendererTitle
                    text: qsTr("Renderer")
                    font.pointSize: 12
                    wrapMode: Text.Wrap
                    visible: SystemProperties.isDarwin
                }

                AutoResizingComboBox {
                    // ignore setting the index at first, and actually set it when the component is loaded
                    Component.onCompleted: {
                        var saved_rs = StreamingPreferences.rendererSelection

                        // Default to Automatic
                        currentIndex = 0

                        for(var i = 0; i < rendererListModel.count; i++) {
                            var el_rs = rendererListModel.get(i).val;
                            if (saved_rs === el_rs) {
                                currentIndex = i
                                break
                            }
                        }

                        activated(currentIndex)
                    }

                    id: rendererComboBox
                    visible: SystemProperties.isDarwin
                    textRole: "text"
                    model: ListModel {
                        id: rendererListModel
                        ListElement {
                            text: qsTr("Automatic (Recommended)")
                            val: StreamingPreferences.RS_AUTO
                        }
                        ListElement {
                            text: "Vulkan"
                            val: StreamingPreferences.RS_VULKAN
                        }
                        ListElement {
                            text: "Metal"
                            val: StreamingPreferences.RS_METAL
                        }
                        ListElement {
                            text: "AVSampleBufferDisplayLayer"
                            val: StreamingPreferences.RS_AVSBDL
                        }
                    }
                    // ::onActivated must be used, as it only listens for when the index is changed by a human
                    onActivated : {
                        StreamingPreferences.rendererSelection = rendererListModel.get(currentIndex).val
                    }
                }

                CheckBox {
                    id: enableYUV444
                    width: parent.width
                    text: qsTr("Enable YUV 4:4:4")
                    font.pointSize: 12

                    checked: StreamingPreferences.enableYUV444
                    onCheckedChanged: {
                        // This is called on init, so only reset to default bitrate when checked state changes.
                        if (StreamingPreferences.enableYUV444 != checked) {
                            StreamingPreferences.enableYUV444 = checked
                            if (StreamingPreferences.autoAdjustBitrate) {
                                StreamingPreferences.bitrateKbps = slider.defaultBitrateKbps
                                slider.value = StreamingPreferences.bitrateKbps
                            }
                        }
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: enabled ?
                                      qsTr("Good for streaming desktop and text-heavy games, but not recommended for fast-paced games.")
                                    :
                                      qsTr("YUV 4:4:4 is not supported on this PC.")
                }

                CheckBox {
                    id: unlockBitrate
                    width: parent.width
                    text: qsTr("Unlock bitrate limit (Experimental)")
                    font.pointSize: 12

                    checked: StreamingPreferences.unlockBitrate
                    onCheckedChanged: {
                        if (StreamingPreferences.unlockBitrate !== checked) {
                            StreamingPreferences.unlockBitrate = checked
                            if (StreamingPreferences.autoAdjustBitrate) {
                                StreamingPreferences.bitrateKbps = slider.defaultBitrateKbps
                            }
                            else {
                                StreamingPreferences.bitrateKbps = Math.min(StreamingPreferences.bitrateKbps, slider.to)
                            }
                            slider.value = StreamingPreferences.bitrateKbps
                        }
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("This unlocks extremely high video bitrates for use with Sunshine hosts. It should only be used when streaming over an Ethernet LAN connection.")
                }

                CheckBox {
                    id: enableMdns
                    width: parent.width
                    text: qsTr("Automatically find PCs on the local network (Recommended)")
                    font.pointSize: 12
                    checked: StreamingPreferences.enableMdns
                    onCheckedChanged: {
                        // This is called on init, so only do the work if we've
                        // actually changed the value.
                        if (StreamingPreferences.enableMdns != checked) {
                            StreamingPreferences.enableMdns = checked

                            // Restart polling so the mDNS change takes effect
                            if (window.pollingActive) {
                                ComputerManager.stopPollingAsync()
                                ComputerManager.startPolling()
                            }
                        }
                    }
                }

                CheckBox {
                    id: detectNetworkBlocking
                    width: parent.width
                    text: qsTr("Automatically detect blocked connections (Recommended)")
                    font.pointSize: 12
                    checked: StreamingPreferences.detectNetworkBlocking
                    onCheckedChanged: {
                        StreamingPreferences.detectNetworkBlocking = checked
                    }
                }

                CheckBox {
                    id: showPerformanceOverlay
                    width: parent.width
                    text: qsTr("Show performance stats while streaming")
                    font.pointSize: 12
                    checked: StreamingPreferences.showPerformanceOverlay
                    onCheckedChanged: {
                        StreamingPreferences.showPerformanceOverlay = checked
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 5000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Display real-time stream performance information while streaming.") + "\n\n" +
                                  qsTr("You can toggle it at any time while streaming using Ctrl+Alt+Shift+S or Select+L1+R1+X.") + "\n\n" +
                                  qsTr("The performance overlay is not supported on Steam Link or Raspberry Pi.")
                }
            }
        }
    }
}
