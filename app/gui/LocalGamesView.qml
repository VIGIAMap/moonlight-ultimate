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

    ScrollBar.vertical: ScrollBar {
        anchors {
            right: parent.right
            rightMargin: 2
        }
    }

    Column {
        id: contentColumn
        width: Math.min(parent.width - 40, 920)
        x: 20
        y: 16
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

                Flow {
                    width: parent.width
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

                    Item { Layout.fillWidth: true }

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

                    Row {
                        spacing: 6
                        anchors.verticalCenter: parent.verticalCenter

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

        // Game list
        Label {
            width: parent.width
            visible: localGamesPage.filteredGames().length === 0 && !LocalGameLibrary.scanning
            text: qsTr("Nenhum jogo corresponde ao filtro atual.")
            color: luarTheme.fgMuted
            font.pixelSize: 13
            topPadding: 8
        }

        Repeater {
            model: localGamesPage.filteredGames()

            delegate: Rectangle {
                width: contentColumn.width
                implicitHeight: gameRow.implicitHeight + 20
                radius: 12
                color: luarTheme.bgElevated
                border.color: luarTheme.border
                border.width: 1

                RowLayout {
                    id: gameRow
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    anchors.topMargin: 10
                    anchors.bottomMargin: 10
                    spacing: 12

                    Rectangle {
                        radius: 8
                        color: luarTheme.surface
                        border.color: luarTheme.accent
                        border.width: 1
                        implicitWidth: 64
                        implicitHeight: 26

                        Label {
                            anchors.centerIn: parent
                            text: (modelData.source || "").toUpperCase()
                            color: luarTheme.accent
                            font.pixelSize: 10
                            font.bold: true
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
                            Layout.fillWidth: true
                            elide: Text.ElideMiddle
                            text: modelData.installDir || modelData.launchTarget || ""
                            color: luarTheme.fgSubtle
                            font.pixelSize: 10
                        }
                    }

                    Button {
                        text: qsTr("+ Sunshine")
                        visible: SunshineHostManager.running
                        enabled: !SunshineHostManager.syncBusy
                        onClicked: SunshineHostManager.addSunshineApp(modelData.name, modelData.launchTarget)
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
