import QtQuick 2.4
import QtQuick.Window 2.0

Window {
    id: root
    width: 800
    height: 480
    visible: true
    flags: Qt.FramelessWindowHint
    color: "transparent"

    property color ink: "#edf4f3"
    property color mutedInk: "#8a9ba8"
    property color accent: "#1db954"
    property color mint: "#b5e3d4"
    property color glass: "#121b26"
    property color glassHover: "#1b2938"
    property string face: "Tahoma"
    property int activeTab: 0 // 0 = Biblioteca, 1 = Buscar, 2 = Reproduciendo, 3 = Cuenta
    property bool editingClientId: false

    function fmtSec(sec) {
        var s = Math.max(0, Math.floor(sec))
        var m = Math.floor(s / 60)
        var r = s % 60
        return m + ":" + (r < 10 ? "0" + r : r)
    }

    function runSearch(q) {
        if (q.length === 0)
            return
        root.activeTab = 0
        Spotify.search(q)
    }

    function typeChar(targetInput, ch) {
        var cur = targetInput.cursorPosition
        var t = targetInput.text
        targetInput.text = t.slice(0, cur) + ch + t.slice(cur)
        targetInput.cursorPosition = cur + ch.length
    }

    function backspaceInput(targetInput) {
        var cur = targetInput.cursorPosition
        if (cur <= 0)
            return
        var t = targetInput.text
        targetInput.text = t.slice(0, cur - 1) + t.slice(cur)
        targetInput.cursorPosition = cur - 1
    }

    Rectangle {
        anchors.fill: parent
        anchors.topMargin: 48
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#0b1017" }
            GradientStop { position: 1.0; color: "#131c27" }
        }

        // Left CarPlay-style vertical dock (68px)
        Rectangle {
            id: dock
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 68
            color: "#0e151f"

            Rectangle {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 1
                color: "#1e2a38"
            }

            Column {
                anchors.top: parent.top
                anchors.topMargin: 16
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 14

                // Home / Launcher
                Item {
                    width: 68
                    height: 48
                    Rectangle {
                        width: 44
                        height: 44
                        radius: 13
                        anchors.centerIn: parent
                        color: homeHit.pressed ? "#1c2c3b" : "transparent"
                        Canvas {
                            width: 22
                            height: 22
                            anchors.centerIn: parent
                            property int repaintTick: Spotify.repaintTick
                            onRepaintTickChanged: requestPaint()
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                ctx.fillStyle = "#8a9ba8"
                                ctx.fillRect(2, 2, 7, 7)
                                ctx.fillRect(13, 2, 7, 7)
                                ctx.fillRect(2, 13, 7, 7)
                                ctx.fillRect(13, 13, 7, 7)
                            }
                        }
                    }
                    MouseArea {
                        id: homeHit
                        anchors.fill: parent
                        onClicked: AppBridge.returnToLauncher()
                    }
                }

                // Navigation tabs: Library (0), Search (1), Now Playing (2), Account (3)
                Repeater {
                    model: [
                        { tab: 0, kind: "library" },
                        { tab: 1, kind: "search" },
                        { tab: 2, kind: "play" },
                        { tab: 3, kind: "account" }
                    ]
                    Item {
                        width: 68
                        height: 48
                        property bool active: root.activeTab === modelData.tab

                        Rectangle {
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            width: 3
                            height: 24
                            radius: 2
                            color: root.accent
                            visible: parent.active
                        }

                        Rectangle {
                            width: 44
                            height: 44
                            radius: 13
                            anchors.centerIn: parent
                            color: parent.active ? "#192d23" : (tabHit.pressed ? "#182432" : "transparent")

                            Canvas {
                                width: 22
                                height: 22
                                anchors.centerIn: parent
                                property bool isActive: parent.parent.active
                                property string kind: modelData.kind
                                property int repaintTick: Spotify.repaintTick
                                onIsActiveChanged: requestPaint()
                                onRepaintTickChanged: requestPaint()
                                onPaint: {
                                    var ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)
                                    var c = isActive ? "#1db954" : "#8a9ba8"
                                    ctx.strokeStyle = c
                                    ctx.fillStyle = c
                                    ctx.lineWidth = 2.0
                                    ctx.lineCap = "round"
                                    if (kind === "library") {
                                        ctx.fillRect(3, 4, 16, 2.5)
                                        ctx.fillRect(3, 10, 12, 2.5)
                                        ctx.fillRect(3, 16, 16, 2.5)
                                    } else if (kind === "search") {
                                        ctx.beginPath()
                                        ctx.arc(9.5, 9.5, 6, 0, Math.PI * 2)
                                        ctx.stroke()
                                        ctx.beginPath()
                                        ctx.moveTo(14.5, 14.5)
                                        ctx.lineTo(19, 19)
                                        ctx.stroke()
                                    } else if (kind === "play") {
                                        ctx.beginPath()
                                        ctx.moveTo(6, 4)
                                        ctx.lineTo(18, 11)
                                        ctx.lineTo(6, 18)
                                        ctx.closePath()
                                        ctx.fill()
                                    } else {
                                        ctx.beginPath()
                                        ctx.arc(11, 7.5, 3.6, 0, Math.PI * 2)
                                        ctx.stroke()
                                        ctx.beginPath()
                                        ctx.arc(11, 18.5, 6.5, Math.PI, 0)
                                        ctx.stroke()
                                    }
                                }
                            }

                            Rectangle {
                                visible: modelData.kind === "account" && (Spotify.authenticated || Spotify.connectActive)
                                width: 8
                                height: 8
                                radius: 4
                                color: "#1db954"
                                anchors.top: parent.top
                                anchors.right: parent.right
                                anchors.topMargin: 5
                                anchors.rightMargin: 5
                            }
                        }

                        MouseArea {
                            id: tabHit
                            anchors.fill: parent
                            onClicked: root.activeTab = modelData.tab
                        }
                    }
                }
            }

            // Bottom refresh button
            Item {
                width: 68
                height: 48
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 12
                Rectangle {
                    width: 44
                    height: 44
                    radius: 13
                    anchors.centerIn: parent
                    color: refreshHit.pressed ? "#182432" : "transparent"
                    Canvas {
                        width: 20
                        height: 20
                        anchors.centerIn: parent
                        property int repaintTick: Spotify.repaintTick
                        onRepaintTickChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.strokeStyle = "#8a9ba8"
                            ctx.lineWidth = 2.0
                            ctx.lineCap = "round"
                            ctx.beginPath()
                            ctx.arc(10, 10, 6.5, 0.4, Math.PI * 1.85)
                            ctx.stroke()
                            ctx.beginPath()
                            ctx.moveTo(14.5, 3.5)
                            ctx.lineTo(16.5, 7)
                            ctx.lineTo(12.5, 7.5)
                            ctx.stroke()
                        }
                    }
                }
                MouseArea {
                    id: refreshHit
                    anchors.fill: parent
                    onClicked: Spotify.refreshAll()
                }
            }
        }

        // Main content area (732x432)
        Item {
            id: contentArea
            anchors.left: dock.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom

            // TAB 0: Biblioteca / Playlists
            Item {
                anchors.fill: parent
                anchors.margins: 16
                anchors.bottomMargin: miniPlayer.visible ? 76 : 16
                visible: root.activeTab === 0

                // Header
                Row {
                    id: libHeader
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 36
                    spacing: 10

                    Rectangle {
                        width: 28
                        height: 28
                        radius: 14
                        color: root.accent
                        anchors.verticalCenter: parent.verticalCenter
                        Canvas {
                            width: 18
                            height: 18
                            anchors.centerIn: parent
                            property int repaintTick: Spotify.repaintTick
                            onRepaintTickChanged: requestPaint()
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                ctx.strokeStyle = "#0b1017"
                                ctx.lineWidth = 2.0
                                ctx.lineCap = "round"
                                ctx.beginPath()
                                ctx.arc(9, 15, 10, -2.25, -0.9)
                                ctx.stroke()
                                ctx.beginPath()
                                ctx.arc(9, 15, 6.8, -2.2, -0.95)
                                ctx.stroke()
                                ctx.beginPath()
                                ctx.arc(9, 15, 3.8, -2.15, -1.0)
                                ctx.stroke()
                            }
                        }
                    }

                    Text {
                        text: Spotify.viewingPlaylistTracks ? Spotify.currentPlaylistTitle : "Spotify"
                        color: root.ink
                        font.family: root.face
                        font.pixelSize: 20
                        font.bold: true
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        width: Math.min(360, implicitWidth)
                    }

                    Rectangle {
                        visible: Spotify.viewingPlaylistTracks
                        width: 112
                        height: 28
                        radius: 14
                        color: backHit.pressed ? root.glassHover : root.glass
                        border.width: 1
                        border.color: "#223244"
                        anchors.verticalCenter: parent.verticalCenter
                        Text {
                            anchors.centerIn: parent
                            text: "← Biblioteca"
                            color: root.ink
                            font.family: root.face
                            font.pixelSize: 12
                        }
                        MouseArea {
                            id: backHit
                            anchors.fill: parent
                            onClicked: Spotify.closePlaylist()
                        }
                    }

                    Item { width: 10; height: 1 }

                    Text {
                        text: Spotify.statusText
                        color: root.mutedInk
                        font.family: root.face
                        font.pixelSize: 12
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                    }
                }

                // Unauthenticated Connect-ready view
                Rectangle {
                    visible: !Spotify.authenticated && !Spotify.viewingPlaylistTracks
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: libHeader.bottom
                    anchors.topMargin: 16
                    height: 210
                    radius: 14
                    color: root.glass
                    border.width: 1
                    border.color: "#1e2c3d"

                    Column {
                        anchors.centerIn: parent
                        width: parent.width - 48
                        spacing: 12

                        Text {
                            text: Spotify.daemonRunning
                                      ? "Spotify Connect activo: \"MediaNav\""
                                      : "Spotify para MediaNav"
                            color: root.ink
                            font.family: root.face
                            font.pixelSize: 18
                            font.bold: true
                        }

                        Text {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: Spotify.daemonRunning
                                      ? "Abre Spotify en tu celular, toca Dispositivos y elige MediaNav para reproducir directo en el auto. Si quieres ver tus playlists y buscar desde esta pantalla, conecta tu cuenta por QR."
                                      : "Conecta tu cuenta por QR para navegar tus playlists, buscar canciones y controlar la reproducción."
                            color: root.mutedInk
                            font.family: root.face
                            font.pixelSize: 13
                        }

                        Rectangle {
                            width: 240
                            height: 40
                            radius: 10
                            color: goQrHit.pressed ? "#169c46" : root.accent
                            Text {
                                anchors.centerIn: parent
                                text: "Conectar cuenta por QR"
                                color: "#0b1017"
                                font.family: root.face
                                font.pixelSize: 14
                                font.bold: true
                            }
                            MouseArea {
                                id: goQrHit
                                anchors.fill: parent
                                onClicked: root.activeTab = 3
                            }
                        }
                    }
                }

                // Playlists List
                ListView {
                    visible: Spotify.authenticated && !Spotify.viewingPlaylistTracks
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: libHeader.bottom
                    anchors.topMargin: 12
                    anchors.bottom: parent.bottom
                    clip: true
                    spacing: 8
                    model: Spotify.playlists

                    delegate: Rectangle {
                        width: ListView.view.width
                        height: 64
                        radius: 12
                        color: plHit.pressed ? root.glassHover : root.glass
                        border.width: 1
                        border.color: "#1e2c3d"

                        Row {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 12

                            Rectangle {
                                width: 44
                                height: 44
                                radius: 8
                                color: "#192d23"
                                clip: true
                                Image {
                                    anchors.fill: parent
                                    source: modelData.imageUrl
                                    fillMode: Image.PreserveAspectCrop
                                    visible: modelData.imageUrl.length > 0
                                }
                                Text {
                                    anchors.centerIn: parent
                                    visible: modelData.imageUrl.length === 0
                                    text: "♪"
                                    color: root.accent
                                    font.pixelSize: 20
                                }
                            }

                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 72
                                spacing: 3
                                Text {
                                    width: parent.width
                                    text: modelData.name
                                    color: root.ink
                                    font.family: root.face
                                    font.pixelSize: 15
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Text {
                                    width: parent.width
                                    text: modelData.subtitle
                                    color: root.mutedInk
                                    font.family: root.face
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        MouseArea {
                            id: plHit
                            anchors.fill: parent
                            onClicked: Spotify.openPlaylist(modelData.id, modelData.name)
                        }
                    }
                }

                // Tracks List (playlist or search results)
                ListView {
                    visible: Spotify.viewingPlaylistTracks
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: libHeader.bottom
                    anchors.topMargin: 12
                    anchors.bottom: parent.bottom
                    clip: true
                    spacing: 8
                    model: Spotify.tracks

                    delegate: Rectangle {
                        width: ListView.view.width
                        height: 62
                        radius: 12
                        property bool isCurrent: Spotify.trackTitle === modelData.title && Spotify.trackArtist === modelData.artist
                        color: trHit.pressed ? root.glassHover : (isCurrent ? "#162b22" : root.glass)
                        border.width: 1
                        border.color: isCurrent ? root.accent : "#1e2c3d"

                        Row {
                            anchors.fill: parent
                            anchors.margins: 9
                            spacing: 12

                            Rectangle {
                                width: 44
                                height: 44
                                radius: 8
                                color: "#192d23"
                                clip: true
                                Image {
                                    anchors.fill: parent
                                    source: modelData.imageUrl
                                    fillMode: Image.PreserveAspectCrop
                                    visible: modelData.imageUrl.length > 0
                                }
                            }

                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 115
                                spacing: 3
                                Text {
                                    width: parent.width
                                    text: modelData.title
                                    color: isCurrent ? root.accent : root.ink
                                    font.family: root.face
                                    font.pixelSize: 14
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Text {
                                    width: parent.width
                                    text: modelData.artist
                                    color: root.mutedInk
                                    font.family: root.face
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: root.fmtSec(modelData.durationSec)
                                color: root.mutedInk
                                font.family: root.face
                                font.pixelSize: 12
                            }
                        }

                        MouseArea {
                            id: trHit
                            anchors.fill: parent
                            onClicked: {
                                Spotify.playTrack(index)
                                root.activeTab = 2
                            }
                        }
                    }
                }
            }

            // TAB 1: Buscar con teclado táctil
            Item {
                anchors.fill: parent
                anchors.margins: 16
                visible: root.activeTab === 1

                Row {
                    id: searchBarRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 44
                    spacing: 10

                    Rectangle {
                        width: parent.width - 112
                        height: 44
                        radius: 11
                        color: root.glass
                        border.width: 1
                        border.color: root.accent

                        TextInput {
                            id: searchInput
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            verticalAlignment: TextInput.AlignVCenter
                            color: root.ink
                            font.family: root.face
                            font.pixelSize: 15
                            clip: true
                            onAccepted: root.runSearch(text)
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: "Buscar canción o artista en Spotify…"
                                color: root.mutedInk
                                font.family: root.face
                                font.pixelSize: 14
                                visible: searchInput.text.length === 0
                            }
                        }
                    }

                    Rectangle {
                        width: 102
                        height: 44
                        radius: 11
                        color: goSearchHit.pressed ? "#169c46" : root.accent
                        Text {
                            anchors.centerIn: parent
                            text: "Buscar"
                            color: "#0b1017"
                            font.family: root.face
                            font.pixelSize: 14
                            font.bold: true
                        }
                        MouseArea {
                            id: goSearchHit
                            anchors.fill: parent
                            onClicked: root.runSearch(searchInput.text)
                        }
                    }
                }

                // Touch QWERTY keyboard
                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: searchBarRow.bottom
                    anchors.topMargin: 18
                    spacing: 8

                    Repeater {
                        model: [
                            ["q","w","e","r","t","y","u","i","o","p"],
                            ["a","s","d","f","g","h","j","k","l"],
                            ["z","x","c","v","b","n","m","⌫"]
                        ]
                        Row {
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: 6
                            Repeater {
                                model: modelData
                                Rectangle {
                                    width: modelData === "⌫" ? 72 : 60
                                    height: 52
                                    radius: 9
                                    color: keyHit.pressed ? root.glassHover : root.glass
                                    border.width: 1
                                    border.color: "#223244"
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.toUpperCase()
                                        color: root.ink
                                        font.family: root.face
                                        font.pixelSize: 16
                                    }
                                    MouseArea {
                                        id: keyHit
                                        anchors.fill: parent
                                        onClicked: {
                                            if (modelData === "⌫")
                                                root.backspaceInput(searchInput)
                                            else
                                                root.typeChar(searchInput, modelData)
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 8
                        Rectangle {
                            width: 110
                            height: 50
                            radius: 9
                            color: clrHit.pressed ? root.glassHover : root.glass
                            border.width: 1
                            border.color: "#223244"
                            Text {
                                anchors.centerIn: parent
                                text: "Limpiar"
                                color: root.mutedInk
                                font.family: root.face
                                font.pixelSize: 14
                            }
                            MouseArea {
                                id: clrHit
                                anchors.fill: parent
                                onClicked: searchInput.text = ""
                            }
                        }
                        Rectangle {
                            width: 310
                            height: 50
                            radius: 9
                            color: spcHit.pressed ? root.glassHover : root.glass
                            border.width: 1
                            border.color: "#223244"
                            Text {
                                anchors.centerIn: parent
                                text: "Espacio"
                                color: root.mutedInk
                                font.family: root.face
                                font.pixelSize: 14
                            }
                            MouseArea {
                                id: spcHit
                                anchors.fill: parent
                                onClicked: root.typeChar(searchInput, " ")
                            }
                        }
                        Rectangle {
                            width: 140
                            height: 50
                            radius: 9
                            color: entHit.pressed ? "#169c46" : root.accent
                            Text {
                                anchors.centerIn: parent
                                text: "Ir"
                                color: "#0b1017"
                                font.family: root.face
                                font.pixelSize: 15
                                font.bold: true
                            }
                            MouseArea {
                                id: entHit
                                anchors.fill: parent
                                onClicked: root.runSearch(searchInput.text)
                            }
                        }
                    }
                }
            }

            // TAB 2: Reproduciendo (Now Playing)
            Item {
                anchors.fill: parent
                anchors.margins: 22
                visible: root.activeTab === 2

                Row {
                    anchors.fill: parent
                    spacing: 24

                    // Album Art
                    Rectangle {
                        width: 240
                        height: 240
                        radius: 16
                        anchors.verticalCenter: parent.verticalCenter
                        color: root.glass
                        border.width: 1
                        border.color: "#223244"
                        clip: true

                        Image {
                            anchors.fill: parent
                            source: Spotify.coverUrl
                            fillMode: Image.PreserveAspectCrop
                            visible: Spotify.coverUrl.length > 0
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: Spotify.coverUrl.length === 0
                            text: "♫"
                            color: root.accent
                            font.pixelSize: 64
                        }
                    }

                    // Track Metadata & Controls
                    Column {
                        width: parent.width - 264
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 12

                        Rectangle {
                            width: devBadgeText.implicitWidth + 20
                            height: 26
                            radius: 13
                            color: "#192d23"
                            border.width: 1
                            border.color: root.accent
                            Text {
                                id: devBadgeText
                                anchors.centerIn: parent
                                text: Spotify.daemonRunning ? "Connect · MediaNav" : "Spotify Web"
                                color: root.accent
                                font.family: root.face
                                font.pixelSize: 11
                                font.bold: true
                            }
                        }

                        Text {
                            width: parent.width
                            text: Spotify.trackTitle.length > 0 ? Spotify.trackTitle : "Sin reproducción activa"
                            color: root.ink
                            font.family: root.face
                            font.pixelSize: 21
                            font.bold: true
                            elide: Text.ElideRight
                        }

                        Text {
                            width: parent.width
                            text: Spotify.trackArtist.length > 0 ? Spotify.trackArtist : "Elige una canción o usa Spotify Connect"
                            color: root.mutedInk
                            font.family: root.face
                            font.pixelSize: 15
                            elide: Text.ElideRight
                        }

                        // Progress Bar
                        Column {
                            width: parent.width
                            spacing: 6
                            Rectangle {
                                width: parent.width
                                height: 6
                                radius: 3
                                color: "#1d2a3a"
                                Rectangle {
                                    height: parent.height
                                    radius: 3
                                    color: root.accent
                                    width: Spotify.durationSec > 0
                                               ? Math.min(parent.width, parent.width * (Spotify.positionSec / Spotify.durationSec))
                                               : 0
                                }
                            }
                            Row {
                                width: parent.width
                                Text {
                                    text: root.fmtSec(Spotify.positionSec)
                                    color: root.mutedInk
                                    font.family: root.face
                                    font.pixelSize: 11
                                    width: parent.width / 2
                                }
                                Text {
                                    text: root.fmtSec(Spotify.durationSec)
                                    color: root.mutedInk
                                    font.family: root.face
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignRight
                                    width: parent.width / 2
                                }
                            }
                        }

                        // Transport Buttons
                        Row {
                            spacing: 16
                            Rectangle {
                                width: 48
                                height: 48
                                radius: 24
                                color: shufHit.pressed ? root.glassHover : root.glass
                                border.width: 1
                                border.color: Spotify.shuffleOn ? root.accent : "#223244"
                                Text {
                                    anchors.centerIn: parent
                                    text: "⇄"
                                    color: Spotify.shuffleOn ? root.accent : root.mutedInk
                                    font.pixelSize: 18
                                }
                                MouseArea {
                                    id: shufHit
                                    anchors.fill: parent
                                    onClicked: Spotify.toggleShuffle()
                                }
                            }

                            Rectangle {
                                width: 54
                                height: 54
                                radius: 27
                                color: prevHit.pressed ? root.glassHover : root.glass
                                border.width: 1
                                border.color: "#223244"
                                Text {
                                    anchors.centerIn: parent
                                    text: "⏮"
                                    color: root.ink
                                    font.pixelSize: 20
                                }
                                MouseArea {
                                    id: prevHit
                                    anchors.fill: parent
                                    onClicked: Spotify.previousTrack()
                                }
                            }

                            Rectangle {
                                width: 64
                                height: 64
                                radius: 32
                                color: ppHit.pressed ? "#169c46" : root.accent
                                Text {
                                    anchors.centerIn: parent
                                    text: Spotify.playing ? "❚❚" : "▶"
                                    color: "#0b1017"
                                    font.pixelSize: 22
                                    font.bold: true
                                }
                                MouseArea {
                                    id: ppHit
                                    anchors.fill: parent
                                    onClicked: Spotify.togglePlayPause()
                                }
                            }

                            Rectangle {
                                width: 54
                                height: 54
                                radius: 27
                                color: nextHit.pressed ? root.glassHover : root.glass
                                border.width: 1
                                border.color: "#223244"
                                Text {
                                    anchors.centerIn: parent
                                    text: "⏭"
                                    color: root.ink
                                    font.pixelSize: 20
                                }
                                MouseArea {
                                    id: nextHit
                                    anchors.fill: parent
                                    onClicked: Spotify.nextTrack()
                                }
                            }
                        }
                    }
                }
            }

            // TAB 3: Cuenta & Spotify Connect
            Item {
                anchors.fill: parent
                anchors.margins: 18
                visible: root.activeTab === 3

                Column {
                    anchors.fill: parent
                    spacing: 12

                    Text {
                        text: "Cuenta y Spotify Connect"
                        color: root.ink
                        font.family: root.face
                        font.pixelSize: 20
                        font.bold: true
                    }

                    // Status Card
                    Rectangle {
                        width: parent.width
                        height: 82
                        radius: 12
                        color: root.glass
                        border.width: 1
                        border.color: "#1e2c3d"

                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 28
                            spacing: 6
                            Text {
                                text: "Connect: " + (Spotify.daemonRunning ? "Activo como \"MediaNav\"" : "Inactivo")
                                color: Spotify.daemonRunning ? root.accent : root.mutedInk
                                font.family: root.face
                                font.pixelSize: 14
                                font.bold: true
                            }
                            Text {
                                text: Spotify.authenticated
                                          ? ("Sesión Web API: " + (Spotify.userName.length > 0 ? Spotify.userName : "Conectada"))
                                          : "Sesión Web API: Sin iniciar"
                                color: root.ink
                                font.family: root.face
                                font.pixelSize: 13
                            }
                        }
                    }

                    // QR View
                    Row {
                        visible: !Spotify.authenticated && Spotify.hasClientId
                        width: parent.width
                        spacing: 18

                        Rectangle {
                            width: 180
                            height: 180
                            radius: 12
                            color: "#ffffff"
                            visible: Spotify.qrActive
                            Image {
                                anchors.fill: parent
                                anchors.margins: 8
                                source: Spotify.qrActive ? ("image://spotify-qr/code?" + Spotify.qrRevision) : ""
                                smooth: false
                            }
                        }

                        Column {
                            width: parent.width - (Spotify.qrActive ? 198 : 0)
                            spacing: 10
                            anchors.verticalCenter: parent.verticalCenter

                            Rectangle {
                                width: 220
                                height: 42
                                radius: 10
                                color: qrBtnHit.pressed ? "#169c46" : root.accent
                                Text {
                                    anchors.centerIn: parent
                                    text: Spotify.qrActive ? "Regenerar QR" : "Generar QR de acceso"
                                    color: "#0b1017"
                                    font.family: root.face
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                                MouseArea {
                                    id: qrBtnHit
                                    anchors.fill: parent
                                    onClicked: Spotify.startQrLogin()
                                }
                            }

                            Text {
                                visible: Spotify.qrActive
                                width: parent.width
                                wrapMode: Text.WordWrap
                                text: "Escanea con tu celular en la misma red. Redirect URI:\n" + Spotify.redirectUri
                                color: root.mutedInk
                                font.family: root.face
                                font.pixelSize: 11
                            }
                        }
                    }

                    // Missing Client ID hint
                    Rectangle {
                        visible: !Spotify.authenticated && !Spotify.hasClientId
                        width: parent.width
                        height: 140
                        radius: 12
                        color: root.glass
                        border.width: 1
                        border.color: "#1e2c3d"

                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 28
                            spacing: 8
                            Text {
                                text: "Spotify Connect (MediaNav) ya funciona sin Client ID"
                                color: root.ink
                                font.family: root.face
                                font.pixelSize: 14
                                font.bold: true
                            }
                            Text {
                                width: parent.width
                                wrapMode: Text.WordWrap
                                text: "Para ver tus playlists y buscar desde la pantalla: crea una app en developer.spotify.com con Redirect URI fija https://projectbavn.github.io/com.projectbavn.spotify/callback.html y guarda {\"client_id\":\"TU_ID\"} en /Data/projectbavn/spotify/oauth.json"
                                color: root.mutedInk
                                font.family: root.face
                                font.pixelSize: 12
                            }
                        }
                    }

                    // Logout Button
                    Rectangle {
                        visible: Spotify.authenticated
                        width: 180
                        height: 40
                        radius: 10
                        color: outHit.pressed ? "#381c22" : "#26161b"
                        border.width: 1
                        border.color: "#ff4d5a"
                        Text {
                            anchors.centerIn: parent
                            text: "Cerrar sesión"
                            color: "#ff4d5a"
                            font.family: root.face
                            font.pixelSize: 14
                            font.bold: true
                        }
                        MouseArea {
                            id: outHit
                            anchors.fill: parent
                            onClicked: Spotify.logout()
                        }
                    }
                }
            }

            // Bottom Mini-Player Bar (Tabs 0 & 1)
            Rectangle {
                id: miniPlayer
                visible: root.activeTab < 2 && Spotify.trackTitle.length > 0
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 12
                height: 54
                radius: 12
                color: "#101a25"
                border.width: 1
                border.color: "#223244"

                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 10
                    spacing: 10

                    Rectangle {
                        width: 8
                        height: 8
                        radius: 4
                        anchors.verticalCenter: parent.verticalCenter
                        color: Spotify.playing ? root.accent : root.mutedInk
                    }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 130
                        Text {
                            width: parent.width
                            text: Spotify.trackTitle
                            color: root.ink
                            font.family: root.face
                            font.pixelSize: 13
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Text {
                            width: parent.width
                            text: Spotify.trackArtist
                            color: root.mutedInk
                            font.family: root.face
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                    }

                    Rectangle {
                        width: 40
                        height: 36
                        radius: 9
                        anchors.verticalCenter: parent.verticalCenter
                        color: miniPpHit.pressed ? "#169c46" : root.accent
                        Text {
                            anchors.centerIn: parent
                            text: Spotify.playing ? "❚❚" : "▶"
                            color: "#0b1017"
                            font.pixelSize: 13
                            font.bold: true
                        }
                        MouseArea {
                            id: miniPpHit
                            anchors.fill: parent
                            onClicked: Spotify.togglePlayPause()
                        }
                    }

                    Rectangle {
                        width: 40
                        height: 36
                        radius: 9
                        anchors.verticalCenter: parent.verticalCenter
                        color: miniNextHit.pressed ? root.glassHover : root.glass
                        border.width: 1
                        border.color: "#223244"
                        Text {
                            anchors.centerIn: parent
                            text: "⏭"
                            color: root.ink
                            font.pixelSize: 14
                        }
                        MouseArea {
                            id: miniNextHit
                            anchors.fill: parent
                            onClicked: Spotify.nextTrack()
                        }
                    }
                }

                MouseArea {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: parent.width - 104
                    onClicked: root.activeTab = 2
                }
            }
        }
    }
}
