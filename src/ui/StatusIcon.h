// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QIcon>
#include <QImage>
#include <QString>

// App icon with a status dot ("registered" | "registering" | "failed" | "offline")
// and an optional missed-call badge.
namespace StatusIcon {

QIcon icon(const QString &status, int missedCalls);
QImage render(const QString &status, int missedCalls, int size);

} // namespace StatusIcon
