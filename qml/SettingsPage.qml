// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SilentSoftphone.Core

Flickable {
    id: root
    objectName: "settingsPage"

    // Account shown in the form; saving it also makes it the active one.
    property int editedAccount: -1
    readonly property bool tls: transportBox.currentIndex === 2
    // STUN and proxy fields; opened by itself when the account uses one of them.
    property bool advancedOpen: false

    function loadAccount(index) {
        editedAccount = index
        const account = Accounts.get(index)
        displayNameField.text = account.displayName ?? ""
        usernameField.text = account.username ?? ""
        domainField.text = account.domain ?? ""
        passwordField.text = account.password ?? ""
        transportBox.currentIndex = account.transport ?? 0
        encryptionBox.currentIndex = account.mediaEncryption ?? 0
        caFileField.text = account.caFile ?? ""
        proxyField.text = account.proxy ?? ""
        stunField.text = account.stunServer ?? ""
        advancedOpen = proxyField.text !== "" || stunField.text !== ""
        accountBox.currentIndex = index
    }

    clip: true
    contentWidth: width
    contentHeight: column.implicitHeight + 32
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    Component.onCompleted: loadAccount(Accounts.currentIndex)

    Connections {
        target: FilePicker
        function onCertificateChosen(path) {
            caFileField.text = path
        }
    }

    ColumnLayout {
        id: column
        x: 16
        y: 16
        width: root.width - 32
        spacing: 20

        SettingsSection {
            title: qsTr("SIP accounts")

            RowLayout {
                Layout.fillWidth: true
                spacing: 4

                AppComboBox {
                    id: accountBox
                    objectName: "accountBox"
                    Layout.fillWidth: true
                    model: Accounts
                    textRole: "label"
                    enabled: Accounts.count > 0
                    onActivated: (index) => root.loadAccount(index)
                }

                IconButton {
                    iconName: "add"
                    tooltip: qsTr("Add account")
                    onClicked: root.loadAccount(Accounts.add())
                }

                IconButton {
                    iconName: "delete"
                    iconColor: Theme.textMuted
                    tooltip: qsTr("Delete account")
                    enabled: root.editedAccount >= 0 && !Phone.inCall
                    onClicked: {
                        Accounts.remove(root.editedAccount)
                        root.loadAccount(Accounts.currentIndex)
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: Accounts.count > 0
                text: root.editedAccount === Accounts.currentIndex
                      ? qsTr("Active account")
                      : qsTr("Not active — save to switch to this account")
                color: root.editedAccount === Accounts.currentIndex ? Theme.success : Theme.textMuted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }

            Label {
                Layout.fillWidth: true
                visible: Accounts.count === 0
                text: qsTr("No accounts yet. Press + to add your SIP account.")
                color: Theme.textMuted
                wrapMode: Text.WordWrap
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: Accounts.count > 0
                spacing: 10

                LabeledField {
                    id: displayNameField
                    label: qsTr("Display name")
                    inputMethodHints: Qt.ImhNone
                }

                LabeledField {
                    id: usernameField
                    label: qsTr("Username / extension")
                }

                LabeledField {
                    id: domainField
                    label: qsTr("Domain / server")
                    placeholderText: "pbx.example.com"
                }

                LabeledField {
                    id: passwordField
                    label: qsTr("Password")
                    echoMode: TextInput.Password
                    inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                }

                Label {
                    text: qsTr("Transport")
                    color: Theme.textMuted
                    font.pixelSize: 12
                }

                AppComboBox {
                    id: transportBox
                    objectName: "transportBox"
                    Layout.fillWidth: true
                    model: ["UDP", "TCP", "TLS"]
                    onActivated: if (!root.tls) encryptionBox.currentIndex = 0
                }

                Label {
                    text: qsTr("Media encryption (SRTP)")
                    color: Theme.textMuted
                    font.pixelSize: 12
                }

                AppComboBox {
                    id: encryptionBox
                    objectName: "encryptionBox"
                    Layout.fillWidth: true
                    enabled: root.tls
                    opacity: enabled ? 1 : 0.5
                    // Order matches SipAccount::MediaEncryption.
                    model: [qsTr("Off"), qsTr("Optional"), qsTr("Required")]
                }

                Label {
                    Layout.fillWidth: true
                    text: !root.tls ? qsTr("Needs the TLS transport, because the keys are sent in SIP messages.")
                        : encryptionBox.currentIndex === 0 ? qsTr("Calls are not encrypted, only the signaling is.")
                        : encryptionBox.currentIndex === 1 ? qsTr("Calls are encrypted when the PBX supports it.")
                        : qsTr("Calls that can't be encrypted are refused.")
                    color: Theme.textMuted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }

                RowLayout {
                    visible: root.tls
                    Layout.fillWidth: true
                    spacing: 4

                    LabeledField {
                        id: caFileField
                        label: qsTr("CA certificate file, if the PBX uses its own")
                        placeholderText: qsTr("System certificates only")
                    }

                    IconButton {
                        Layout.alignment: Qt.AlignBottom
                        iconName: "folder"
                        tooltip: qsTr("Choose a file")
                        onClicked: FilePicker.chooseCertificate(caFileField.text)
                    }
                }

                AbstractButton {
                    id: advancedButton
                    objectName: "advancedButton"
                    Layout.fillWidth: true
                    hoverEnabled: true
                    onClicked: root.advancedOpen = !root.advancedOpen

                    contentItem: RowLayout {
                        spacing: 4

                        Label {
                            text: qsTr("Advanced")
                            color: advancedButton.hovered ? Theme.accent : Theme.text
                            font.weight: Font.DemiBold
                        }

                        Icon {
                            name: "expand_more"
                            size: 18
                            color: Theme.textMuted
                            rotation: root.advancedOpen ? 180 : 0
                        }

                        Item { Layout.fillWidth: true }
                    }
                }

                ColumnLayout {
                    visible: root.advancedOpen
                    Layout.fillWidth: true
                    spacing: 10

                    LabeledField {
                        id: proxyField
                        objectName: "proxyField"
                        label: qsTr("SIP proxy (outbound)")
                        placeholderText: qsTr("None, connect to the domain")
                        errorText: Accounts.isServerAddress(text) ? "" : qsTr("Enter a server as host or host:port.")
                    }

                    LabeledField {
                        id: stunField
                        objectName: "stunField"
                        label: qsTr("STUN server")
                        placeholderText: qsTr("None")
                        errorText: Accounts.isServerAddress(text) ? "" : qsTr("Enter a server as host or host:port.")
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("STUN helps when there is no audio with a PBX on the internet. It isn't needed on a local network or over a VPN.")
                        color: Theme.textMuted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                }

                // The header has room only for the start of a long reason.
                Label {
                    objectName: "registrationError"
                    Layout.fillWidth: true
                    visible: Phone.registrationStatus === "failed" && root.editedAccount === Accounts.currentIndex
                    text: Phone.registrationText
                    textFormat: Text.PlainText
                    color: Theme.danger
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                PrimaryButton {
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    enabled: !Phone.inCall && proxyField.errorText === "" && stunField.errorText === ""
                    text: root.editedAccount === Accounts.currentIndex ? qsTr("Save and register")
                                                                       : qsTr("Save and use this account")
                    onClicked: {
                        Accounts.update(root.editedAccount, {
                            displayName: displayNameField.text,
                            username: usernameField.text,
                            domain: domainField.text,
                            password: passwordField.text,
                            transport: transportBox.currentIndex,
                            mediaEncryption: encryptionBox.currentIndex,
                            caFile: caFileField.text,
                            proxy: proxyField.text,
                            stunServer: stunField.text
                        })
                        Accounts.activate(root.editedAccount)
                    }
                }
            }
        }

        SettingsSection {
            title: qsTr("Calls")

            Label {
                text: qsTr("DTMF method")
                color: Theme.textMuted
                font.pixelSize: 12
            }

            AppComboBox {
                Layout.fillWidth: true
                // Order matches DtmfMethod: Auto, RFC 2833, SIP INFO.
                model: [qsTr("Auto (RFC 2833, then SIP INFO)"), "RFC 2833", "SIP INFO"]
                currentIndex: CallSettings.dtmfMethod
                onActivated: (index) => CallSettings.dtmfMethod = index
            }

            AppCheckBox {
                objectName: "backgroundCallsBox"
                Layout.fillWidth: true
                visible: Mobile.available
                text: qsTr("Receive calls in the background")
                checked: Mobile.backgroundCalls
                onToggled: Mobile.backgroundCalls = checked
            }

            Label {
                Layout.fillWidth: true
                visible: Mobile.available
                text: Mobile.backgroundCalls
                      ? qsTr("The app stays connected and uses more battery. Closing it in the list of recent apps stops the calls.")
                      : qsTr("Calls ring only while the app is on the screen.")
                color: Theme.textMuted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }

            AppCheckBox {
                text: qsTr("Ring on incoming calls")
                checked: CallSettings.ringtone
                onToggled: CallSettings.ringtone = checked
            }

            AppCheckBox {
                text: qsTr("Play key tones")
                checked: CallSettings.keyTones
                onToggled: CallSettings.keyTones = checked
            }
        }

        SettingsSection {
            title: qsTr("Audio codecs")

            Label {
                Layout.fillWidth: true
                text: qsTr("Higher in the list is preferred. Changes apply to new calls.")
                color: Theme.textMuted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }

            Repeater {
                id: codecList
                model: Codecs

                delegate: RowLayout {
                    id: codecRow

                    required property int index
                    required property string name
                    required property string rate
                    required property bool codecEnabled

                    Layout.fillWidth: true
                    spacing: 4

                    AppCheckBox {
                        checked: codecRow.codecEnabled
                        onToggled: Codecs.setEnabled(codecRow.index, checked)
                    }

                    Label {
                        Layout.fillWidth: true
                        text: codecRow.name
                        color: codecRow.codecEnabled ? Theme.text : Theme.textMuted
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    Label {
                        text: codecRow.rate
                        color: Theme.textMuted
                        font.pixelSize: 12
                    }

                    IconButton {
                        size: 32
                        iconName: "arrow_upward"
                        iconColor: Theme.textMuted
                        enabled: codecRow.index > 0
                        tooltip: qsTr("Move up")
                        onClicked: Codecs.move(codecRow.index, codecRow.index - 1)
                    }

                    IconButton {
                        size: 32
                        iconName: "arrow_downward"
                        iconColor: Theme.textMuted
                        enabled: codecRow.index < codecList.count - 1
                        tooltip: qsTr("Move down")
                        onClicked: Codecs.move(codecRow.index, codecRow.index + 1)
                    }
                }
            }
        }

        SettingsSection {
            title: qsTr("Appearance")

            Label {
                text: qsTr("Theme")
                color: Theme.textMuted
                font.pixelSize: 12
            }

            AppComboBox {
                Layout.fillWidth: true
                // Order matches ThemeManager::Mode: System, Light, Dark.
                model: [qsTr("System"), qsTr("Light"), qsTr("Dark")]
                currentIndex: Theme.mode
                onActivated: (index) => Theme.mode = index
            }
        }

        SettingsSection {
            visible: Tray.available || AutoStart.supported
            title: qsTr("Window and startup")

            AppCheckBox {
                Layout.fillWidth: true
                visible: Tray.available
                text: qsTr("Closing the window keeps Silent Softphone Free running in the tray")
                checked: WindowSettings.closeToTray
                onToggled: WindowSettings.closeToTray = checked
            }

            AppCheckBox {
                Layout.fillWidth: true
                visible: Tray.available
                text: qsTr("Minimize to the tray")
                checked: WindowSettings.minimizeToTray
                onToggled: WindowSettings.minimizeToTray = checked
            }

            AppCheckBox {
                Layout.fillWidth: true
                visible: AutoStart.supported
                text: qsTr("Start with the system (minimized to the tray)")
                checked: AutoStart.enabled
                onToggled: AutoStart.enabled = checked
            }
        }

        SettingsSection {
            visible: Permissions.supported
            title: qsTr("Permissions")

            PermissionRow {
                title: qsTr("Microphone")
                detail: qsTr("Needed so the other side can hear you.")
                status: Permissions.microphone
                onRequested: Permissions.requestMicrophone()
            }

            PermissionRow {
                title: qsTr("Notifications")
                detail: qsTr("Alerts about incoming and missed calls.")
                status: Permissions.notifications
                onRequested: Permissions.requestNotifications()
            }

            PermissionRow {
                visible: Mobile.available
                title: qsTr("Unrestricted battery use")
                detail: qsTr("Android may otherwise stop the app in the background, and calls won't ring.")
                status: Permissions.battery
                onRequested: Permissions.openSettings("battery")
            }

            PermissionRow {
                visible: Mobile.available && Permissions.lockScreen !== "granted"
                title: qsTr("Full screen notifications")
                detail: qsTr("Shows an incoming call over the lock screen.")
                status: Permissions.lockScreen
                onRequested: Permissions.openSettings("lockScreen")
            }

            PermissionRow {
                visible: Qt.platform.os === "osx"
                title: qsTr("Local network")
                detail: qsTr("Needed when your PBX is on the local network. macOS asks on the first connection.")
                showStatus: false
                onRequested: Permissions.openSettings("localNetwork")
            }
        }

        SettingsSection {
            title: qsTr("Diagnostics")

            Label {
                Layout.fillWidth: true
                visible: Diagnostics.logFile !== ""
                text: Mobile.available
                      ? qsTr("The SIP log helps to find out why calls don't work. It contains phone numbers and server addresses, so send it only to people you trust.")
                      : qsTr("SIP log: %1").arg(Diagnostics.logFile)
                color: Theme.textMuted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Button {
                Layout.fillWidth: true
                visible: Diagnostics.logFile !== ""
                text: Mobile.available ? qsTr("Share the log") : qsTr("Open log folder")
                onClicked: Mobile.available ? Mobile.shareFile(Diagnostics.logFile) : Diagnostics.openLogFolder()
            }

            Label {
                Layout.fillWidth: true
                visible: Diagnostics.mockBackend
                text: qsTr("The SIP backend is a mock. Use it to try call flows without a PBX.")
                color: Theme.textMuted
                wrapMode: Text.WordWrap
            }

            Button {
                Layout.fillWidth: true
                visible: Diagnostics.mockBackend
                text: qsTr("Simulate incoming call")
                enabled: !Phone.inCall
                onClicked: Diagnostics.simulateIncomingCall()
            }
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("Silent Softphone Free %1").arg(Qt.application.version)
            color: Theme.textMuted
            font.pixelSize: 12
        }
    }
}
