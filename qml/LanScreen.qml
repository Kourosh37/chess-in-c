import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia

ScrollView {
    id: page
    required property var session
    required property var colors
    required property int gutter
    required property string playerName
    signal closeRequested()
    objectName: "lanScreen"
    clip: true
    contentWidth: availableWidth
    property string route: ""
    property bool details: false
    property bool scanOpen: false
    property bool cameraAllowed: false
    property string invitationText: ""
    property string scanError: ""
    onRouteChanged: if (session) session.browseRooms(route === "join")
    Component.onDestruction: if (session) {
        session.stopScanning()
        session.browseRooms(false)
    }

    Connections {
        target: page.session
        function onChanged() {
            if (page.scanOpen && page.session.phaseName !== "Idle") {
                page.session.stopScanning()
                page.cameraAllowed = false
                page.scanOpen = false
            }
        }
        function onCameraPermission(granted) {
            page.cameraAllowed = granted
            if (!granted) page.scanError = qsTr("Camera access is unavailable. Paste an invitation or enter an address.")
        }
        function onInvitationScanned(value) {
            if (!page.scanOpen) return
            inviteEntry.text = value
            page.session.stopScanning()
            page.scanOpen = false
            if (!page.session.joinInvitation(value, page.playerName))
                page.scanError = qsTr("This invitation could not be opened.")
        }
    }
    property bool manual: false
    property bool searchWaiting: true
    Timer {
        interval: 3000
        running: page.route === "join" && page.searchWaiting
        onTriggered: page.searchWaiting = false
    }
    readonly property bool inRoom: session.phaseName === "Lobby"
        || (session.host && session.phaseName === "Waiting")
    readonly property bool guestPaired: !session.host
        && (session.phaseName === "Ready" || session.phaseName === "Waiting")

    component LanButton: ActionButton {
        Layout.fillWidth: true
        implicitHeight: 48
        paletteColors: page.colors
    }

    ColumnLayout {
        width: Math.min(540, Math.max(0, page.availableWidth - 2 * page.gutter))
        x: (page.availableWidth - width) / 2
        spacing: 12

        Item { Layout.preferredHeight: 12 }
        Label {
            Layout.fillWidth: true
            text: page.inRoom ? qsTr("Your room")
                : page.guestPaired ? qsTr("Local match")
                : page.route === "host" ? qsTr("Create room")
                : page.route === "join" ? qsTr("Join a game") : qsTr("Local network")
            font.pixelSize: page.width < 500 ? 27 : 36
            font.weight: Font.DemiBold
            color: page.colors.text
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            visible: !page.route.length && !page.inRoom
            text: qsTr("Play on two devices connected to the same network.")
            color: page.colors.muted
            wrapMode: Text.Wrap
        }

        LanButton {
            objectName: "lanCreateRoom"
            visible: !page.route.length && !page.inRoom
            primary: true
            text: qsTr("Create room")
            onClicked: page.route = "host"
        }
        LanButton {
            objectName: "lanJoinRoom"
            visible: !page.route.length && !page.inRoom
            text: qsTr("Join game")
            onClicked: page.route = "join"
        }
        ColumnLayout {
            visible: page.route === "host" && !page.inRoom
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
            ComboBox {
                id: sideChoice
                Layout.fillWidth: true
                Layout.preferredHeight: 48
                model: [qsTr("White"), qsTr("Black"), qsTr("Random")]
                Component.onCompleted: currentIndex = page.session.preferredColor
            }
            LanButton {
                objectName: "lanOpenRoom"
                primary: true
                text: qsTr("Open room")
                onClicked: page.session.openRoom(clockChoice.baseSeconds, clockChoice.incrementSeconds,
                                                  sideChoice.currentIndex, page.playerName)
            }
        }

        Rectangle {
            visible: page.inRoom || page.guestPaired
            Layout.fillWidth: true
            implicitHeight: roomInfo.implicitHeight + 24
            radius: 14
            color: page.colors.panel
            border.color: page.colors.rule
            ColumnLayout {
                id: roomInfo
                x: 12
                y: 12
                width: parent.width - 24
                spacing: 5
                Label {
                    Layout.fillWidth: true
                    color: page.colors.text
                    text: page.session.base
                        ? qsTr("%1 minutes each · %2 seconds per move").arg(page.session.base / 60).arg(page.session.increment)
                        : qsTr("Untimed game")
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                }
                Label {
                    Layout.fillWidth: true
                    color: page.colors.muted
                    text: page.session.black ? qsTr("You play Black") : qsTr("You play White")
                }
                Label {
                    Layout.fillWidth: true
                    visible: !!page.session.opponent
                    text: qsTr("Opponent · %1").arg(page.session.opponent)
                    elide: Text.ElideRight
                    color: page.colors.muted
                }
            }
        }

        ColumnLayout {
            visible: page.inRoom
            Layout.fillWidth: true
            LanButton {
                text: page.details ? qsTr("Hide connection details") : qsTr("Invite player")
                onClicked: {
                    page.details = !page.details
                    if (page.details) page.invitationText = page.session.invitation()
                }
            }
            Label {
                Layout.fillWidth: true
                visible: page.details
                text: qsTr("Copy this invitation or share the address and verification code.")
                color: page.colors.muted
                wrapMode: Text.Wrap
            }
            Canvas {
                id: qrCode
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 216
                Layout.preferredHeight: 216
                visible: page.details && rows.length > 0
                readonly property var rows: page.session.invitationMatrix(page.invitationText)
                Accessible.name: qsTr("Room invitation QR code")
                onRowsChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.fillStyle = "#ffffff"
                    ctx.fillRect(0, 0, width, height)
                    if (!rows.length) return
                    const tile = Math.max(1, Math.floor(width / rows.length))
                    const margin = Math.floor((width - tile * rows.length) / 2)
                    ctx.fillStyle = "#111919"
                    for (let y = 0; y < rows.length; ++y)
                        for (let x = 0; x < rows[y].length; ++x)
                            if (rows[y][x] === "1") ctx.fillRect(margin + x * tile, margin + y * tile, tile, tile)
                }
            }
            TextField {
                id: invitation
                Layout.fillWidth: true
                visible: page.details
                readOnly: true
                selectByMouse: true
                Accessible.name: qsTr("Room invitation")
                text: page.details ? page.invitationText : ""
            }
            LanButton {
                visible: page.details && !!invitation.text
                text: qsTr("Copy invitation")
                onClicked: {
                    page.invitationText = page.session.invitation()
                    invitation.selectAll()
                    invitation.copy()
                    invitation.deselect()
                }
            }
            Label { visible: page.details; text: qsTr("Address") }
            TextField {
                objectName: "lanHostAddress"
                Layout.fillWidth: true
                visible: page.details
                readOnly: true
                selectByMouse: true
                text: page.session.addresses.length ? page.session.addresses[0] : ""
                Accessible.name: qsTr("Host address")
            }
            Label { visible: page.details; text: qsTr("Verification code") }
            TextField {
                Layout.fillWidth: true
                visible: page.details
                readOnly: true
                selectByMouse: true
                text: page.session.fingerprint
                Accessible.name: qsTr("Host verification code")
            }
            Label {
                Layout.fillWidth: true
                visible: !!page.session.pendingPlayer
                text: qsTr("%1 wants to join.").arg(page.session.pendingPlayer)
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !!page.session.pendingPlayer
                LanButton { text: qsTr("Decline"); onClicked: page.session.approve(false) }
                LanButton { objectName: "lanApprove"; primary: true; text: qsTr("Approve player"); onClicked: page.session.approve(true) }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: page.route === "join" && page.session.phaseName === "Idle"
            Label {
                Layout.fillWidth: true
                text: page.session.nearbyRooms.length ? qsTr("Nearby rooms")
                    : page.searchWaiting ? qsTr("Looking for nearby rooms…") : qsTr("No nearby rooms found.")
                color: page.colors.muted
                wrapMode: Text.Wrap
            }
            Repeater {
                model: page.session.nearbyRooms
                LanButton {
                    required property var modelData
                    text: (modelData.name || qsTr("Nearby player"))
                        + (modelData.base ? " · " + (modelData.base / 60) + "+" + modelData.increment : "")
                    onClicked: page.session.join(modelData.address, page.playerName, "", "", modelData.id)
                }
            }
            LanButton {
                text: page.scanOpen ? qsTr("Close camera") : qsTr("Scan QR")
                onClicked: {
                    if (page.scanOpen) page.session.stopScanning()
                    page.cameraAllowed = false
                    page.scanError = ""
                    page.scanOpen = !page.scanOpen
                }
            }
            Loader {
                active: page.scanOpen
                visible: active
                Layout.fillWidth: true
                Layout.preferredHeight: active && page.cameraAllowed ? 200 : 0
                sourceComponent: Item {
                    Camera {
                        id: camera
                        active: page.scanOpen && page.cameraAllowed
                        onErrorOccurred: function(error, message) { page.scanError = message }
                    }
                    VideoOutput { id: preview; anchors.fill: parent }
                    CaptureSession { camera: camera; videoOutput: preview }
                    Component.onCompleted: page.session.scanInvitation(preview.videoSink)
                }
            }
            Label {
                Layout.fillWidth: true
                visible: !!page.scanError
                text: page.scanError
                wrapMode: Text.Wrap
            }
            TextField {
                id: inviteEntry
                Layout.fillWidth: true
                Layout.preferredHeight: 48
                placeholderText: qsTr("Paste an invitation")
                Accessible.name: qsTr("Room invitation")
            }
            LanButton {
                objectName: "lanConnectInvitation"
                text: qsTr("Join from invitation")
                primary: true
                enabled: inviteEntry.text.length > 0
                onClicked: {
                    if (!page.session.joinInvitation(inviteEntry.text.trim(), page.playerName))
                        page.scanError = qsTr("This invitation could not be opened.")
                }
            }
            LanButton {
                text: page.manual ? qsTr("Hide address entry") : qsTr("Enter address")
                onClicked: page.manual = !page.manual
            }
            TextField {
                id: address
                objectName: "lanAddress"
                Layout.fillWidth: true
                Layout.preferredHeight: 48
                visible: page.manual
                placeholderText: qsTr("Address and port")
                Accessible.name: placeholderText
            }
            LanButton {
                objectName: "lanConnect"
                visible: page.manual
                enabled: !!address.text.trim()
                text: qsTr("Connect")
                onClicked: page.session.join(address.text, page.playerName)
            }
        }
        TextField {
            id: verification
            objectName: "lanVerification"
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            visible: page.session.phaseName === "VerifyHost"
            placeholderText: qsTr("Verification code shown by the host")
            Accessible.name: placeholderText
        }
        LanButton {
            visible: verification.visible
            enabled: verification.text.length > 0
            primary: true
            text: qsTr("Verify host")
            onClicked: page.session.verifyHost(verification.text)
        }
        LanButton {
            objectName: "lanReady"
            visible: page.session.phaseName === "Ready"
            text: qsTr("Ready")
            primary: true
            onClicked: page.session.ready()
        }
        Label {
            Layout.fillWidth: true
            visible: !!text
            text: page.session.message
            color: page.colors.muted
            wrapMode: Text.Wrap
        }
        LanButton {
            text: page.session.phaseName === "Idle" ? qsTr("Back") : qsTr("Cancel")
            onClicked: {
                if (page.session.phaseName !== "Idle") page.session.leave()
                else if (page.route.length) page.route = ""
                else page.closeRequested()
            }
        }
        Item { Layout.preferredHeight: 12 }
    }
}
