// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/FilePicker.h"

#include <QDir>
#include <QFileDialog>

QString FilePicker::chooseCertificate(const QString &current) const
{
    const QString path = QFileDialog::getOpenFileName(
        nullptr, tr("Choose a CA certificate"), current.isEmpty() ? QDir::homePath() : current,
        tr("Certificates (*.pem *.crt *.cer *.der);;All files (*)"));
    return QDir::toNativeSeparators(path);
}
