// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/FilePicker.h"

#include <QDir>
#include <QFileDialog>

FilePicker::FilePicker(QObject *parent)
    : QObject(parent)
{
}

void FilePicker::chooseCertificate(const QString &current)
{
    const QString path = QFileDialog::getOpenFileName(
        nullptr, tr("Choose a CA certificate"), current.isEmpty() ? QDir::homePath() : current,
        tr("Certificates (*.pem *.crt *.cer *.der);;All files (*)"));
    if (!path.isEmpty())
        emit certificateChosen(QDir::toNativeSeparators(path));
}
