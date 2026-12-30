// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>

// The system's "open file" dialog for QML.
class FilePicker : public QObject
{
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr);

    // Starts in the folder of `current` where the system allows it.
    Q_INVOKABLE void chooseCertificate(const QString &current);

signals:
    // Not emitted if the user cancels. On Android `path` is a copy inside the app's own
    // storage, because access to the original ends with the dialog.
    void certificateChosen(const QString &path);
};
