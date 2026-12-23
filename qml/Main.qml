// SPDX-License-Identifier: GPL-3.0-only
import QtQuick 2.12
import Lomiri.Components 1.3
import Lomiri.Components.Popups 1.3
import Tailnet 1.0

MainView {
    id: root
    objectName: "mainView"
    applicationName: "tailnet.ubapps"
    width: units.gu(45)
    height: units.gu(80)
    anchorToKeyboard: true

    readonly property bool needsPasscode: backend.state === Backend.Locked || backend.state === Backend.Broken
                                          || (backend.state !== Backend.Checking && !backend.allowed)
    readonly property bool connected: backend.state === Backend.Connected
    readonly property bool loggedIn: connected || backend.state === Backend.Stopped

    Connections {
        target: backend
        function onLoginUrlReady(url) { Qt.openUrlExternally(url) }
    }

    // Don't wait for the next poll when returning from the browser.
    Connections {
        target: Qt.application
        function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) backend.refresh() }
    }

    Component {
        id: logOutDialog
        Dialog {
            id: dialog
            title: i18n.tr("Log out?")
            text: i18n.tr("This phone leaves your Tailscale network. You need your passcode and login to join again.")
            Button {
                text: i18n.tr("Log out")
                color: theme.palette.normal.negative
                onClicked: {
                    PopupUtils.close(dialog)
                    backend.logOut()
                }
            }
            Button {
                text: i18n.tr("Cancel")
                onClicked: PopupUtils.close(dialog)
            }
        }
    }

    Page {
        anchors.fill: parent
        header: PageHeader {
            id: pageHeader
            title: "Tailnet"
            trailingActionBar.actions: Action {
                iconName: "system-log-out"
                text: i18n.tr("Log out")
                visible: root.loggedIn && backend.allowed
                onTriggered: PopupUtils.open(logOutDialog)
            }
        }

        Flickable {
            anchors { top: pageHeader.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
            contentHeight: content.height + units.gu(4)
            clip: true

            Column {
                id: content
                anchors { top: parent.top; left: parent.left; right: parent.right; topMargin: units.gu(3) }
                spacing: units.gu(2)

                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    textSize: Label.XLarge
                    text: {
                        switch (backend.state) {
                        case Backend.Checking: return i18n.tr("Checking…")
                        case Backend.Locked: return i18n.tr("Tailscale is off")
                        case Backend.NeedsLogin: return i18n.tr("Not logged in")
                        case Backend.NeedsApproval: return i18n.tr("Waiting for approval")
                        case Backend.Stopped: return i18n.tr("Disconnected")
                        case Backend.Starting: return i18n.tr("Connecting…")
                        case Backend.Connected: return i18n.tr("Connected")
                        case Backend.Broken: return i18n.tr("Connection needs repair")
                        }
                        return ""
                    }
                }

                Label {
                    anchors { left: parent.left; right: parent.right; margins: units.gu(3) }
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    visible: text !== ""
                    text: {
                        switch (backend.state) {
                        case Backend.Locked: return i18n.tr("Enter your phone passcode to turn it on.")
                        case Backend.NeedsLogin: return i18n.tr("Your browser opens so you can log in. Come back here afterwards.")
                        case Backend.NeedsApproval: return i18n.tr("An admin must approve this phone in the Tailscale admin console.")
                        case Backend.Broken: return i18n.tr("This phone lost its Tailscale address, so apps can't reach your devices. Enter your phone passcode to restart Tailscale. You stay logged in.")
                        case Backend.Connected: return backend.address + "\n" + backend.network
                        }
                        return ""
                    }
                }

                Label {
                    anchors { left: parent.left; right: parent.right; margins: units.gu(3) }
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    visible: root.needsPasscode && backend.state !== Backend.Locked && backend.state !== Backend.Broken
                    text: i18n.tr("Enter your phone passcode once to control Tailscale from this app.")
                }

                TextField {
                    id: passcode
                    objectName: "passcode"
                    anchors { left: parent.left; right: parent.right; margins: units.gu(3) }
                    visible: root.needsPasscode
                    enabled: !backend.working
                    placeholderText: i18n.tr("Passcode")
                    echoMode: TextInput.Password
                    inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData | Qt.ImhNoAutoUppercase
                    onAccepted: mainButton.activate()
                }

                Button {
                    id: mainButton
                    objectName: "mainButton"
                    anchors { left: parent.left; right: parent.right; margins: units.gu(3) }
                    height: units.gu(6)
                    visible: root.needsPasscode || backend.state === Backend.NeedsLogin || root.loggedIn
                    enabled: !backend.working
                    color: root.connected && !root.needsPasscode ? theme.palette.normal.base : theme.palette.normal.positive
                    text: {
                        if (backend.state === Backend.Locked) return i18n.tr("Turn on")
                        if (backend.state === Backend.Broken) return i18n.tr("Repair")
                        if (root.needsPasscode) return i18n.tr("Allow")
                        switch (backend.state) {
                        case Backend.NeedsLogin: return i18n.tr("Log in")
                        case Backend.Connected: return i18n.tr("Disconnect")
                        }
                        return i18n.tr("Connect")
                    }
                    function activate() {
                        if (root.needsPasscode) {
                            backend.unlock(passcode.text)
                            passcode.text = ""
                            return
                        }
                        switch (backend.state) {
                        case Backend.Connected:
                            backend.disconnectVpn()
                            break
                        default:
                            backend.connectVpn()
                        }
                    }
                    onClicked: activate()
                }

                ActivityIndicator {
                    id: spinner
                    anchors.horizontalCenter: parent.horizontalCenter
                    running: backend.working || backend.state === Backend.Checking || backend.state === Backend.Starting
                    visible: running
                }

                Label {
                    objectName: "error"
                    anchors { left: parent.left; right: parent.right; margins: units.gu(3) }
                    visible: text !== ""
                    text: backend.error
                    color: theme.palette.normal.negative
                    wrapMode: Text.Wrap
                }

                ListItem {
                    visible: root.loggedIn && backend.allowed
                    height: routesLayout.height
                    ListItemLayout {
                        id: routesLayout
                        title.text: i18n.tr("Reach whole home networks")
                        subtitle.text: i18n.tr("Use networks shared by your other devices")
                        subtitle.maximumLineCount: 2
                        Switch {
                            objectName: "routesSwitch"
                            checked: backend.acceptRoutes
                            onClicked: backend.acceptRoutes = checked
                            SlotsLayout.position: SlotsLayout.Trailing
                        }
                    }
                }

                Label {
                    anchors { left: parent.left; right: parent.right; margins: units.gu(2) }
                    visible: root.connected
                    text: backend.devices.length > 0 ? i18n.tr("Devices") : i18n.tr("No other devices in your network yet. Install Tailscale on a computer at home.")
                    wrapMode: Text.Wrap
                    font.bold: true
                }

                Repeater {
                    model: root.connected ? backend.devices : []
                    ListItem {
                        height: deviceLayout.height
                        onClicked: {
                            Clipboard.push(modelData.address)
                            copied.device = modelData.address
                        }
                        ListItemLayout {
                            id: deviceLayout
                            title.text: modelData.name
                            subtitle.text: copied.device === modelData.address ? i18n.tr("Address copied") : modelData.address
                            summary.text: modelData.routes ? i18n.tr("Shares %1").arg(modelData.routes) : ""
                            Label {
                                text: modelData.online ? i18n.tr("Online") : i18n.tr("Offline")
                                color: modelData.online ? theme.palette.normal.positive : theme.palette.normal.backgroundTertiaryText
                                SlotsLayout.position: SlotsLayout.Trailing
                            }
                        }
                    }
                }
            }
        }

        Timer {
            id: copied
            property string device: ""
            interval: 2000
            onDeviceChanged: if (device) restart()
            onTriggered: device = ""
        }
    }
}
