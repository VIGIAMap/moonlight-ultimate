import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.2
import QtQuick.Controls.Material 2.2

import LocalGameLibrary 1.0
import LocalGameOverlay 1.0
import SunshineHostManager 1.0

Flickable {
    id: localGamesPage
    objectName: qsTr("Jogos Locais (Este PC)")

    property string searchFilter: ""
    property string storeFilter: "all"
    property bool gridMode: true

    boundsBehavior: Flickable.OvershootBounds
    clip: true
    contentWidth: width
    contentHeight: contentColumn.implicitHeight + 48

    Component.onCompleted: {
        SunshineHostManager.refreshStatus()
        if (LocalGameLibrary.gameCount === 0 && !LocalGameLibrary.scanning) {
            LocalGameLibrary.scanGames()
        }
    }

    function filteredGames() {
        var all = LocalGameLibrary.games
        var q = searchFilter.trim().toLowerCase()
        var out = []
        for (var i = 0; i < all.length; ++i) {
            var g = all[i]
            if (storeFilter !== "all" && g.source !== storeFilter) {
                continue
            }
            if (q.length > 0 && (g.name || "").toLowerCase().indexOf(q) < 0) {
                continue
            }
            out.push(g)
        }
        return out
    }

    function storeBgColor(src) {
        if (src === "Steam") return "#1B2838"
        if (src === "Epic") return "#1C1C22"
        if (src === "GOG") return "#2D1847"
        return "#12202E"
    }

    function storeAccentColor(src) {
        if (src === "Steam") return "#66C0F4"
        if (src === "Epic") return "#35D6E8"
        if (src === "GOG") return "#C084FC"
        return luarTheme.accent
    }

    ScrollBar.vertical: ScrollBar {
        anchors {
            right: parent.right
            rightMargin: 2
        }
    }

    Column {
        id: contentColumn
        width: Math.min(parent.width - 56, 1080)
        x: Math.max(28, Math.floor((parent.width - width) / 2))
        y: 20
        spacing: 14

        // Card 1: Scanner & Sunshine Sync
        Rectangle {
            width: parent.width
            implicitHeight: topLayout.implicitHeight + 28
            radius: 14
            color: luarTheme.surface
            border.color: luarTheme.border
            border.width: 1

            Column {
                id: topLayout
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10

                RowLayout {
                    width: parent.width
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            text: qsTr("Biblioteca Local — Steam, Epic & GOG")
                            color: luarTheme.fg
                            font.pixelSize: 17
                            font.bold: true
                        }
                        Label {
                            text: LocalGameLibrary.statusText
                            color: luarTheme.fgMuted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }
                    }

                    Button {
                        text: LocalGameLibrary.scanning ? qsTr("A procurar…") : qsTr("Reescanear")
                        enabled: !LocalGameLibrary.scanning
                        highlighted: true
                        Material.accent: luarTheme.accent
                        contentItem: Label {
                            text: parent.text
                            color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: LocalGameLibrary.scanGames()
                    }

                    Button {
                        text: SunshineHostManager.syncBusy ? qsTr("A sincronizar…") : qsTr("Sincronizar com Sunshine")
                        enabled: !SunshineHostManager.syncBusy && SunshineHostManager.running && LocalGameLibrary.gameCount > 0
                        onClicked: SunshineHostManager.syncGamesToSunshine(LocalGameLibrary.games)
                    }
                }

                Label {
                    width: parent.width
                    visible: SunshineHostManager.syncFeedback.length > 0
                    text: SunshineHostManager.syncFeedback
                    color: SunshineHostManager.syncFeedback.indexOf("Sincronizado") >= 0 ||
                           SunshineHostManager.syncFeedback.indexOf("Tudo sincronizado") >= 0
                           ? luarTheme.ok : luarTheme.warn
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }

                RowLayout {
                    width: parent.width
                    spacing: 8

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8

                        Repeater {
                            model: [
                                { id: "all", label: qsTr("Todos (%1)").arg(LocalGameLibrary.gameCount) },
                                { id: "Steam", label: "Steam" },
                                { id: "Epic", label: "Epic" },
                                { id: "GOG", label: "GOG" }
                            ]

                            delegate: Button {
                                text: modelData.label
                                highlighted: localGamesPage.storeFilter === modelData.id
                                Material.accent: luarTheme.accent
                                contentItem: Label {
                                    text: parent.text
                                    color: parent.highlighted ? luarTheme.accentFg : luarTheme.fg
                                    font.bold: parent.highlighted
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: localGamesPage.storeFilter = modelData.id
                            }
                        }
                    }

                    Button {
                        text: localGamesPage.gridMode ? qsTr("Vista: Grelha") : qsTr("Vista: Lista")
                        onClicked: localGamesPage.gridMode = !localGamesPage.gridMode
                    }
                }
            }
        }

        // Card 2: Zero-Injection Local Overlay controls
        Rectangle {
            width: parent.width
            implicitHeight: overlayLayout.implicitHeight + 24
            radius: 14
            color: luarTheme.bgElevated
            border.color: LocalGameOverlay.visible ? luarTheme.accent : luarTheme.border
            border.width: 1

            Column {
                id: overlayLayout
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                RowLayout {
                    width: parent.width
                    spacing: 10

                    Label {
                        text: qsTr("Overlay Local (CPU · RAM · Hz)")
                        color: luarTheme.accent
                        font.pixelSize: 14
                        font.bold: true
                    }

                    Rectangle {
                        radius: 8
                        color: luarTheme.surface
                        border.color: luarTheme.borderStrong
                        border.width: 1
                        implicitWidth: hkLabel.implicitWidth + 16
                        implicitHeight: 24

                        Label {
                            id: hkLabel
                            anchors.centerIn: parent
                            text: LocalGameOverlay.hotkeyLabel
                            color: luarTheme.fg
                            font.pixelSize: 10
                            font.bold: true
                        }
                    }

                    Rectangle {
                        radius: 8
                        color: luarTheme.surface
                        border.color: luarTheme.accent
                        border.width: 1
                        implicitWidth: menuHkLabel.implicitWidth + 16
                        implicitHeight: 24

                        Label {
                            id: menuHkLabel
                            anchors.centerIn: parent
                            text: LocalGameOverlay.menuHotkeyLabel
                            color: luarTheme.accent
                            font.pixelSize: 10
                            font.bold: true
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Button {
                        text: qsTr("Menu Rápido")
                        onClicked: LocalGameOverlay.toggleQuickMenu()
                    }

                    Button {
                        text: LocalGameOverlay.visible ? qsTr("Ocultar Overlay") : qsTr("Mostrar Overlay")
                        onClicked: LocalGameOverlay.toggle()
                    }
                }

                Flow {
                    width: parent.width
                    spacing: 14

                    CheckBox {
                        checked: LocalGameOverlay.autoShowOnLaunch
                        text: qsTr("Ativar automaticamente ao iniciar jogo")
                        onCheckedChanged: LocalGameOverlay.autoShowOnLaunch = checked
                    }

                    CheckBox {
                        checked: LocalGameOverlay.compactMode
                        text: qsTr("Modo compacto (1 linha)")
                        onCheckedChanged: LocalGameOverlay.compactMode = checked
                    }

                    Row {
                        spacing: 6

                        Label {
                            text: qsTr("Opacidade:")
                            color: luarTheme.fgMuted
                            font.pixelSize: 12
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Repeater {
                            model: [
                                { val: 0.60, label: "60%" },
                                { val: 0.80, label: "80%" },
                                { val: 1.00, label: "100%" }
                            ]

                            delegate: Button {
                                text: modelData.label
                                highlighted: Math.abs(LocalGameOverlay.opacity - modelData.val) < 0.08
                                Material.accent: luarTheme.accent
                                contentItem: Label {
                                    text: parent.text
                                    color: parent.highlighted ? luarTheme.accentFg : luarTheme.fg
                                    font.pixelSize: 11
                                    font.bold: parent.highlighted
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: LocalGameOverlay.opacity = modelData.val
                            }
                        }
                    }

                    Row {
                        spacing: 6

                        Label {
                            text: qsTr("Posição:")
                            color: luarTheme.fgMuted
                            font.pixelSize: 12
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Repeater {
                            model: [
                                { id: "top-left", label: qsTr("Topo-Esq") },
                                { id: "top-right", label: qsTr("Topo-Dir") },
                                { id: "bottom-left", label: qsTr("Base-Esq") },
                                { id: "bottom-right", label: qsTr("Base-Dir") }
                            ]

                            delegate: Button {
                                text: modelData.label
                                highlighted: LocalGameOverlay.corner === modelData.id
                                Material.accent: luarTheme.accent
                                contentItem: Label {
                                    text: parent.text
                                    color: parent.highlighted ? luarTheme.accentFg : luarTheme.fg
                                    font.pixelSize: 11
                                    font.bold: parent.highlighted
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: LocalGameOverlay.corner = modelData.id
                            }
                        }
                    }
                }
            }
        }

        // Card 3: Installed Store Launchers (branded visual cards)
        Column {
            width: parent.width
            visible: LocalGameLibrary.launchers.length > 0
            spacing: 8

            Label {
                text: qsTr("Lojas Instaladas")
                color: luarTheme.fg
                font.pixelSize: 14
                font.bold: true
            }

            Flow {
                width: parent.width
                spacing: 12

                Repeater {
                    model: LocalGameLibrary.launchers

                    delegate: Rectangle {
                        width: 224
                        height: 120
                        radius: 12
                        color: modelData.bgHex || "#1B2838"
                        border.color: modelData.accentHex || luarTheme.accent
                        border.width: 1

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                Rectangle {
                                    radius: 6
                                    color: modelData.accentHex || luarTheme.accent
                                    implicitWidth: stBadge.implicitWidth + 12
                                    implicitHeight: 20

                                    Label {
                                        id: stBadge
                                        anchors.centerIn: parent
                                        text: (modelData.source || "").toUpperCase()
                                        color: "#0B1118"
                                        font.pixelSize: 9
                                        font.bold: true
                                    }
                                }
                                Item { Layout.fillWidth: true }
                            }

                            Label {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: modelData.name || ""
                                color: "#FFFFFF"
                                font.pixelSize: 14
                                font.bold: true
                            }
                            Label {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: modelData.subtitle || ""
                                color: "#CBD5E1"
                                font.pixelSize: 10
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Button {
                                    Layout.fillWidth: true
                                    implicitHeight: 30
                                    text: qsTr("Abrir")
                                    highlighted: true
                                    Material.accent: modelData.accentHex || luarTheme.accent
                                    contentItem: Label {
                                        text: parent.text
                                        color: "#0B1118"
                                        font.pixelSize: 11
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: {
                                        LocalGameOverlay.notifyGameLaunched(modelData.name)
                                        LocalGameLibrary.launchGame(modelData.launchTarget, modelData.name)
                                    }
                                }

                                Button {
                                    implicitHeight: 30
                                    text: qsTr("+ Sunshine")
                                    visible: SunshineHostManager.running
                                    enabled: !SunshineHostManager.syncBusy
                                    contentItem: Label {
                                        text: parent.text
                                        color: "#EAF2F8"
                                        font.pixelSize: 10
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: SunshineHostManager.addSunshineApp(modelData.name, modelData.launchTarget, "", modelData.source)
                                }
                            }
                        }
                    }
                }
            }
        }

        // Section title for games
        Label {
            text: qsTr("Os teus Jogos (%1)").arg(localGamesPage.filteredGames().length)
            color: luarTheme.fg
            font.pixelSize: 14
            font.bold: true
            topPadding: 4
        }

        // Empty state
        Label {
            width: parent.width
            visible: localGamesPage.filteredGames().length === 0 && !LocalGameLibrary.scanning
            text: qsTr("Nenhum jogo corresponde ao filtro atual.")
            color: luarTheme.fgMuted
            font.pixelSize: 13
        }

        // Poster Cover Grid Mode
        Flow {
            width: parent.width
            visible: localGamesPage.gridMode && localGamesPage.filteredGames().length > 0
            spacing: 14

            Repeater {
                model: localGamesPage.filteredGames()

                delegate: Rectangle {
                    id: posterCard
                    width: 184
                    height: 312
                    radius: 12
                    color: luarTheme.bgElevated
                    border.color: luarTheme.border
                    border.width: 1
                    clip: true

                    property int imgStage: 0
                    property var coverCandidates: {
                        var arr = []
                        if (modelData.coverUrl && modelData.coverUrl.length > 0) arr.push(modelData.coverUrl)
                        if (modelData.fallbackCoverUrl && modelData.fallbackCoverUrl.length > 0) arr.push(modelData.fallbackCoverUrl)
                        if (modelData.headerCoverUrl && modelData.headerCoverUrl.length > 0) arr.push(modelData.headerCoverUrl)
                        return arr
                    }

                    // Cover image area
                    Rectangle {
                        id: coverBox
                        width: parent.width
                        height: 214
                        color: localGamesPage.storeBgColor(modelData.source)
                        clip: true

                        // Stylized offline fallback poster
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 20
                            spacing: 8
                            visible: coverImg.status !== Image.Ready

                            Label {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: (modelData.source || "LUAR").toUpperCase()
                                color: localGamesPage.storeAccentColor(modelData.source)
                                font.pixelSize: 11
                                font.bold: true
                            }
                            Label {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                maximumLineCount: 3
                                elide: Text.ElideRight
                                text: modelData.name || ""
                                color: "#EAF2F8"
                                font.pixelSize: 15
                                font.bold: true
                            }
                        }

                        Image {
                            id: coverImg
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            smooth: true
                            source: posterCard.imgStage < posterCard.coverCandidates.length
                                    ? posterCard.coverCandidates[posterCard.imgStage]
                                    : ""
                            onStatusChanged: {
                                if (status === Image.Error && posterCard.imgStage + 1 < posterCard.coverCandidates.length) {
                                    posterCard.imgStage += 1
                                }
                            }
                        }

                        // Store badge pill
                        Rectangle {
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.margins: 8
                            radius: 6
                            color: "#CC0B1118"
                            border.color: localGamesPage.storeAccentColor(modelData.source)
                            border.width: 1
                            implicitWidth: badgeText.implicitWidth + 12
                            implicitHeight: 20

                            Label {
                                id: badgeText
                                anchors.centerIn: parent
                                text: (modelData.source || "").toUpperCase()
                                color: localGamesPage.storeAccentColor(modelData.source)
                                font.pixelSize: 9
                                font.bold: true
                            }
                        }
                    }

                    ColumnLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: coverBox.bottom
                        anchors.bottom: parent.bottom
                        anchors.margins: 10
                        spacing: 6

                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            maximumLineCount: 2
                            wrapMode: Text.WordWrap
                            text: modelData.name || ""
                            color: luarTheme.fg
                            font.pixelSize: 13
                            font.bold: true
                        }

                        Item { Layout.fillHeight: true }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Button {
                                Layout.fillWidth: true
                                implicitHeight: 32
                                text: qsTr("Jogar")
                                highlighted: true
                                Material.accent: luarTheme.accent
                                contentItem: Label {
                                    text: parent.text
                                    color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                                    font.pixelSize: 11
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: {
                                    LocalGameOverlay.notifyGameLaunched(modelData.name)
                                    LocalGameLibrary.launchGame(modelData.launchTarget, modelData.name)
                                }
                            }

                            Button {
                                implicitHeight: 32
                                Layout.preferredWidth: 44
                                leftPadding: 4
                                rightPadding: 4
                                text: qsTr("Capa")
                                font.pixelSize: 10
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Escolher imagem PNG/JPG personalizada (Desktop e APK)")
                                onClicked: {
                                    var chosen = SunshineHostManager.pickCoverImageFile()
                                    if (chosen.length > 0) {
                                        SunshineHostManager.setCustomAppCover(modelData.name || "", chosen)
                                        LocalGameLibrary.scanGames()
                                    }
                                }
                            }

                            Button {
                                implicitHeight: 32
                                Layout.preferredWidth: 32
                                leftPadding: 4
                                rightPadding: 4
                                text: "+"
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Adicionar ao Sunshine (com capa PNG)")
                                visible: SunshineHostManager.running
                                enabled: !SunshineHostManager.syncBusy
                                onClicked: SunshineHostManager.addSunshineApp(modelData.name, modelData.launchTarget, modelData.coverPath || "", modelData.source || "")
                            }
                        }
                    }
                }
            }
        }

        // Compact List Mode
        Column {
            width: parent.width
            visible: !localGamesPage.gridMode && localGamesPage.filteredGames().length > 0
            spacing: 10

            Repeater {
                model: localGamesPage.filteredGames()

                delegate: Rectangle {
                    id: listRowCard
                    width: contentColumn.width
                    implicitHeight: gameRow.implicitHeight + 16
                    radius: 12
                    color: luarTheme.bgElevated
                    border.color: luarTheme.border
                    border.width: 1

                    property int imgStage: 0
                    property var coverCandidates: {
                        var arr = []
                        if (modelData.coverUrl && modelData.coverUrl.length > 0) arr.push(modelData.coverUrl)
                        if (modelData.fallbackCoverUrl && modelData.fallbackCoverUrl.length > 0) arr.push(modelData.fallbackCoverUrl)
                        if (modelData.headerCoverUrl && modelData.headerCoverUrl.length > 0) arr.push(modelData.headerCoverUrl)
                        return arr
                    }

                    RowLayout {
                        id: gameRow
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 14
                        anchors.topMargin: 8
                        anchors.bottomMargin: 8
                        spacing: 12

                        // Thumbnail
                        Rectangle {
                            Layout.preferredWidth: 52
                            Layout.preferredHeight: 70
                            radius: 7
                            color: localGamesPage.storeBgColor(modelData.source)
                            border.color: localGamesPage.storeAccentColor(modelData.source)
                            border.width: 1
                            clip: true

                            Label {
                                anchors.centerIn: parent
                                visible: thumbImg.status !== Image.Ready
                                text: (modelData.source || "").substring(0, 2).toUpperCase()
                                color: localGamesPage.storeAccentColor(modelData.source)
                                font.pixelSize: 12
                                font.bold: true
                            }

                            Image {
                                id: thumbImg
                                anchors.fill: parent
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                smooth: true
                                source: listRowCard.imgStage < listRowCard.coverCandidates.length
                                        ? listRowCard.coverCandidates[listRowCard.imgStage]
                                        : ""
                                onStatusChanged: {
                                    if (status === Image.Error && listRowCard.imgStage + 1 < listRowCard.coverCandidates.length) {
                                        listRowCard.imgStage += 1
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: modelData.name || ""
                                color: luarTheme.fg
                                font.pixelSize: 14
                                font.bold: true
                            }
                            Label {
                                text: (modelData.source || "").toUpperCase()
                                color: localGamesPage.storeAccentColor(modelData.source)
                                font.pixelSize: 10
                                font.bold: true
                            }
                            Label {
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                                text: modelData.installDir || modelData.launchTarget || ""
                                color: luarTheme.fgSubtle
                                font.pixelSize: 10
                            }
                        }

                        Button {
                            text: qsTr("Capa")
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Escolher imagem PNG/JPG personalizada (Desktop e APK)")
                            onClicked: {
                                var chosen = SunshineHostManager.pickCoverImageFile()
                                if (chosen.length > 0) {
                                    SunshineHostManager.setCustomAppCover(modelData.name || "", chosen)
                                    LocalGameLibrary.scanGames()
                                }
                            }
                        }

                        Button {
                            text: qsTr("+ Sunshine")
                            visible: SunshineHostManager.running
                            enabled: !SunshineHostManager.syncBusy
                            onClicked: SunshineHostManager.addSunshineApp(modelData.name, modelData.launchTarget, modelData.coverPath || "", modelData.source || "")
                        }

                        Button {
                            text: qsTr("Jogar")
                            highlighted: true
                            Material.accent: luarTheme.accent
                            contentItem: Label {
                                text: parent.text
                                color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: {
                                LocalGameOverlay.notifyGameLaunched(modelData.name)
                                LocalGameLibrary.launchGame(modelData.launchTarget, modelData.name)
                            }
                        }
                    }
                }
            }
        }
    }
}
