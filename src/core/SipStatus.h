// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

// "486 Busy Here": the final SIP status of a failed call, safe to show in the UI.
QString sipStatusText(int statusCode, const QString &reason);

// The same status explained to the user: "The line is busy (486 Busy Here)."
QString describeSipFailure(int statusCode, const QString &reason);
