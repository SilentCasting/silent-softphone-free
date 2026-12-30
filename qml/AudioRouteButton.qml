// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import SilentSoftphone.Core

// Where the call is heard on a phone. With only an earpiece and a speaker it is a simple
// switch; with a headset connected it opens a list.
CallActionButton {
    id: root

    readonly property var names: ({
        "earpiece": qsTr("Phone"),
        "speaker": qsTr("Speaker"),
        "headset": qsTr("Headset"),
        "bluetooth": qsTr("Bluetooth")
    })
    readonly property var icons: ({
        "earpiece": "call",
        "speaker": "volume_up",
        "headset": "headset",
        "bluetooth": "bluetooth"
    })
    readonly property bool isSwitch: Mobile.audioRoutes.length === 2
                                     && Mobile.audioRoutes.indexOf("earpiece") >= 0
                                     && Mobile.audioRoutes.indexOf("speaker") >= 0

    iconName: isSwitch ? "volume_up" : icons[Mobile.audioRoute] ?? "volume_up"
    label: isSwitch ? names.speaker : names[Mobile.audioRoute] ?? names.speaker
    checked: isSwitch && Mobile.audioRoute === "speaker"
    onClicked: {
        if (isSwitch)
            Mobile.selectAudioRoute(checked ? "earpiece" : "speaker")
        else
            menu.open()
    }

    Menu {
        id: menu
        y: -height - 8
        topPadding: 6
        bottomPadding: 6

        background: Rectangle {
            implicitWidth: 190
            radius: 10
            color: Theme.surface
            border.color: Theme.border
        }

        Repeater {
            model: Mobile.audioRoutes

            delegate: MenuItem {
                id: item

                required property string modelData

                onTriggered: Mobile.selectAudioRoute(modelData)

                contentItem: Row {
                    spacing: 12

                    Icon {
                        name: root.icons[item.modelData] ?? ""
                        size: 20
                        color: item.modelData === Mobile.audioRoute ? Theme.accent : Theme.textMuted
                    }

                    Label {
                        text: root.names[item.modelData] ?? ""
                        color: item.modelData === Mobile.audioRoute ? Theme.accent : Theme.text
                    }
                }
            }
        }
    }
}
