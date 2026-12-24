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
    using QObject::QObject;

    // Starts in the folder of `current`; returns an empty string if the user cancels.
    Q_INVOKABLE QString chooseCertificate(const QString &current) const;
};
