// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SilentSoftphone.Core

ColumnLayout {
    property alias label: caption.text
    property alias text: field.text
    property alias placeholderText: field.placeholderText
    property alias echoMode: field.echoMode
    property alias inputMethodHints: field.inputMethodHints
    // Shown under the field while not empty.
    property string errorText

    Layout.fillWidth: true
    spacing: 4

    Label {
        id: caption
        Layout.fillWidth: true // a long caption wraps instead of widening the form
        wrapMode: Text.WordWrap
        color: Theme.textMuted
        font.pixelSize: 12
    }

    TextField {
        id: field
        Layout.fillWidth: true
        // Server names and numbers: a phone's keyboard must not correct or capitalize them.
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
    }

    Label {
        Layout.fillWidth: true
        visible: parent.errorText !== ""
        text: parent.errorText
        color: Theme.danger
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }
}
