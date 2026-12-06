import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia

Item {
    id: page
    required property var session
    required property var colors
    required property int gutter
    required property string playerName
    objectName: "lanScreen"

    property string route: ""
    property bool cameraAllowed: false
    property string scanError: ""
    property bool searchWaiting: true
    readonly property bool inRoom: session.phaseName === "Lobby" || (session.host && session.phaseName === "Waiting")
    readonly property bool idle: session.phaseName === "Idle"
    readonly property bool joining: idle && route === "join"
    readonly property string roomCode: session.roomCode.replace(/(.{4})(?=.)/g, "$1-")

    function goBack() {
        if (!idle) {
            session.leave()
            if (route === "host")
                route = ""
        } else if (route.length) {
            route = ""
        } else {
            return false
        }
        return true
    }

    onRouteChanged: {
        session.browseRooms(route === "join")
        searchWaiting = true
    }
    Component.onDestruction: {
        session.stopScanning()
        session.browseRooms(false)
    }

    Timer {
        interval: 3000
        running: page.joining && page.searchWaiting
        onTriggered: page.searchWaiting = false
    }

    Connections {
        target: page.session
        function onChanged() {
            if (!page.idle) {
                if (scanner.visible) scanner.close()
                if (directJoin.visible) directJoin.close()
            }
            if (!page.inRoom && qr.visible) qr.close()
        }
        function onCameraPermission(granted) {
            page.cameraAllowed = granted
            if (!granted) page.scanError = qsTr("Camera unavailable. Ask the host for their room code.")
        }
        function onInvitationScanned(value) {
            if (!scanner.visible) return
            scanner.close()
            if (!page.session.joinInvitation(value, page.playerName))
                page.scanError = qsTr("This invitation could not be opened.")
        }
    }

    component LanButton: ActionButton {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        leftPadding: 8
        rightPadding: 8
        paletteColors: page.colors
    }

    ColumnLayout {
        width: Math.min(540, page.width - 2 * page.gutter)
        x: (page.width - width) / 2
        y: 8
        height: page.height - 16
        spacing: 6

        Label {
            Layout.fillWidth: true
            text: page.inRoom ? qsTr("Your room")
                : !page.idle ? qsTr("Local match")
                : page.route === "host" ? qsTr("Create room")
                : page.joining ? qsTr("Join a game") : qsTr("Local network")
            font.pixelSize: page.height < 500 ? 23 : 32
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }

        Label {
            Layout.fillWidth: true
            visible: !page.route.length && page.idle
            text: qsTr("Play on two devices connected to the same network.")
            color: page.colors.muted
            wrapMode: Text.Wrap
        }

        LanButton {
            objectName: "lanCreateRoom"
                glyph: "people"
            visible: !page.route.length && page.idle
            primary: true
            text: qsTr("Create room")
            onClicked: page.route = "host"
        }
        LanButton {
            objectName: "lanJoinRoom"
                glyph: "network"
            visible: !page.route.length && page.idle
            text: qsTr("Join game")
            onClicked: page.route = "join"
        }
        ColumnLayout {
            visible: page.route === "host" && page.idle
            Layout.fillWidth: true
            Label { text: qsTr("Time control") }
            ClockPicker {
                id: clockChoice
                Layout.fillWidth: true
                colors: page.colors
                zeroLabel: qsTr("Untimed")
                Component.onCompleted: {
                    const prior = model.findIndex(option => option.base === page.session.preferredBase)
                    currentIndex = prior >= 0 ? prior : 1
                }
            }
            Label { text: qsTr("Play as") }
            ChoiceBox {
                id: sideChoice
                colors: page.colors
                Layout.fillWidth: true
                model: [qsTr("White"), qsTr("Black"), qsTr("Random")]
                Component.onCompleted: currentIndex = page.session.preferredColor
            }
            LanButton {
                objectName: "lanOpenRoom"
                glyph: "play"
                primary: true
                text: qsTr("Open room")
                onClicked: page.session.openRoom(clockChoice.baseSeconds, clockChoice.incrementSeconds,
                                                  sideChoice.currentIndex, page.playerName)
            }
        }

        Label {
            Layout.fillWidth: true
            visible: page.inRoom || page.session.phaseName === "Ready" || page.session.phaseName === "Waiting"
            color: page.colors.muted
            text: (page.session.base ? qsTr("%1+%2").arg(page.session.base / 60).arg(page.session.increment)
                    : qsTr("Untimed")) + " · " + (page.session.black ? qsTr("You play Black") : qsTr("You play White"))
                + (page.session.opponent ? " · " + page.session.opponent : "")
            elide: Text.ElideRight
        }

        Rectangle {
            visible: page.inRoom
            Layout.fillWidth: true
            implicitHeight: codeCard.implicitHeight + 20
            radius: 12
            color: page.colors.panel
            border.color: page.colors.rule

            ColumnLayout {
                id: codeCard
                anchors.fill: parent
                anchors.margins: 10
                spacing: 3
                Label {
                    Layout.fillWidth: true
                    color: page.colors.muted
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Share this room code")
                }
                TextField {
                    id: hostCode
                    objectName: "lanRoomCode"
                    Layout.fillWidth: true
                    readOnly: true
                    selectByMouse: true
                    horizontalAlignment: Text.AlignHCenter
                    color: page.colors.accent
                    font.pixelSize: page.width < 400 ? 23 : 30
                    font.letterSpacing: 1
                    text: page.roomCode
                    Accessible.name: qsTr("Room code")
                    background: Item {}
                }
                RowLayout {
                    Layout.fillWidth: true
                    LanButton {
                        text: qsTr("Copy code")
                        onClicked: { hostCode.selectAll(); hostCode.copy(); hostCode.deselect() }
                    }
                    LanButton {
                        objectName: "lanShowQr"
                        glyph: "qr"
                        text: qsTr("Show QR")
                        onClicked: {
                            qr.invitation = page.session.invitation()
                            qr.open()
                        }
                    }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: page.inRoom && !!page.session.pendingPlayer
            text: qsTr("%1 wants to join.").arg(page.session.pendingPlayer)
            elide: Text.ElideRight
        }
        RowLayout {
            Layout.fillWidth: true
            visible: page.inRoom && !!page.session.pendingPlayer
            LanButton { text: qsTr("Decline"); onClicked: page.session.approve(false) }
            LanButton { objectName: "lanApprove"; primary: true; text: qsTr("Approve player"); onClicked: page.session.approve(true) }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: page.joining
            TextField {
                id: inviteEntry
                objectName: "lanInviteEntry"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                placeholderText: qsTr("Room code")
                Accessible.name: placeholderText
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhPreferUppercase
                onAccepted: if (connectCode.enabled) connectCode.clicked()
            }
            LanButton {
                id: connectCode
                objectName: "lanConnectInvitation"
                glyph: "link"
                Layout.fillWidth: false
                text: qsTr("Join")
                primary: true
                enabled: !!inviteEntry.text.trim().length
                onClicked: {
                    page.scanError = ""
                    const value = inviteEntry.text.trim()
                    if (value.startsWith("chess37:")) {
                        if (!page.session.joinInvitation(value, page.playerName))
                            page.scanError = qsTr("This invitation could not be opened.")
                    } else {
                        page.session.joinRoomCode(value, page.playerName)
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: page.joining
            LanButton {
                objectName: "lanScanQr"
                glyph: "qr"
                text: qsTr("Scan QR")
                onClicked: scanner.open()
            }
            LanButton {
                text: qsTr("Enter address")
                onClicked: directJoin.open()
            }
        }
        Label {
            Layout.fillWidth: true
            visible: page.joining
            text: page.session.nearbyRooms.length ? qsTr("Nearby rooms")
                : page.searchWaiting ? qsTr("Looking for nearby rooms…") : qsTr("No nearby rooms found.")
            color: page.colors.muted
            elide: Text.ElideRight
        }

        Label {
            Layout.fillWidth: true
            visible: !!text
            text: page.scanError || page.session.message
            color: page.colors.muted
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            visible: page.joining
            model: page.session.nearbyRooms
            clip: true
            spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            delegate: LanButton {
                required property var modelData
                width: ListView.view.width - 10
                text: (modelData.name || qsTr("Nearby player"))
                    + (modelData.base ? " · " + (modelData.base / 60) + "+" + modelData.increment : "")
                onClicked: page.session.join(modelData.address, page.playerName, "", "", modelData.id)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: page.session.phaseName === "VerifyHost"
            TextField {
                id: verification
                objectName: "lanVerification"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                placeholderText: qsTr("Room or verification code")
                Accessible.name: placeholderText
            }
            LanButton {
                Layout.fillWidth: false
                enabled: !!verification.text
                primary: true
                text: qsTr("Verify")
                onClicked: page.session.verifyHost(verification.text)
            }
        }

        LanButton {
            objectName: "lanReady"
                glyph: "check"
            visible: page.session.phaseName === "Ready"
            text: qsTr("Ready")
            primary: true
            onClicked: page.session.ready()
        }
        Item { Layout.fillHeight: true; visible: !page.joining }
    }

    component LanDialog: Dialog {
        anchors.centerIn: Overlay.overlay
        width: Math.min(390, page.width - 28)
        modal: true
        background: Rectangle { radius: 14; color: page.colors.panel; border.color: page.colors.rule }
    }

    LanDialog {
        id: qr
        objectName: "lanQrDialog"
        title: qsTr("Invite a friend")
        property string invitation: ""
        property bool showAddress: false
        standardButtons: Dialog.Close
        onClosed: { invitation = ""; showAddress = false }
        ColumnLayout {
            width: parent.width
            Rectangle {
                visible: !qr.showAddress
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Math.max(100, Math.min(290, parent.width, page.height - 179))
                Layout.preferredHeight: Layout.preferredWidth
                color: "#ffffff"
                radius: 16
                border.color: "#d8e1d6"
                Image {
                    objectName: "lanQrImage"
                    anchors.fill: parent
                    anchors.margins: 5
                    source: qr.invitation ? page.session.invitationImage(qr.invitation) : ""
                    smooth: false
                    fillMode: Image.PreserveAspectFit
                    Accessible.name: qsTr("Chess37 room invitation QR code")
                }
            }
            Label {
                visible: !qr.showAddress
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("On the other device, choose Scan QR in Chess37.")
                wrapMode: Text.Wrap
                color: page.colors.muted
                renderType: Text.NativeRendering
            }
            Label {
                visible: qr.showAddress
                text: qsTr("Host address and verification code")
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            TextField {
                objectName: "lanHostAddress"
                visible: qr.showAddress
                Layout.fillWidth: true
                readOnly: true
                selectByMouse: true
                text: page.session.addresses[0] || ""
                Accessible.name: qsTr("Host address")
            }
            TextField {
                visible: qr.showAddress
                Layout.fillWidth: true
                readOnly: true
                selectByMouse: true
                text: page.session.fingerprint
                Accessible.name: qsTr("Host verification code")
            }
            LanButton {
                glyph: qr.showAddress ? "qr" : "link"
                text: qr.showAddress ? qsTr("Show QR") : qsTr("Connection details")
                onClicked: qr.showAddress = !qr.showAddress
            }
        }
    }

    LanDialog {
        id: directJoin
        title: qsTr("Join by address")
        ColumnLayout {
            width: parent.width
            TextField {
                id: address
                objectName: "lanAddress"
                Layout.fillWidth: true
                placeholderText: qsTr("Address and port")
                Accessible.name: placeholderText
            }
            LanButton {
                objectName: "lanConnect"
                enabled: !!address.text.trim()
                primary: true
                text: qsTr("Connect")
                onClicked: page.session.join(address.text, page.playerName)
            }
        }
    }

    LanDialog {
        id: scanner
        title: qsTr("Scan a Chess37 code")
        standardButtons: Dialog.Close
        onOpened: {
            page.scanError = ""
            page.session.scanInvitation(preview.videoSink)
        }
        onClosed: {
            page.session.stopScanning()
            page.cameraAllowed = false
        }
        ColumnLayout {
            width: parent.width
            Item {
                visible: page.cameraAllowed
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(250, page.height - 150)
                Camera {
                    id: camera
                    active: scanner.visible && page.cameraAllowed
                    onErrorOccurred: function(error, message) { page.scanError = message }
                }
                VideoOutput { id: preview; anchors.fill: parent }
                CaptureSession { camera: camera; videoOutput: preview }
            }
            Label {
                Layout.fillWidth: true
                text: page.scanError || qsTr("Point the camera at the host’s QR code.")
                wrapMode: Text.Wrap
            }
        }
    }
}
