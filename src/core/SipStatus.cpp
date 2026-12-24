// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/SipStatus.h"

#include <QCoreApplication>

namespace {

constexpr int kMaxReasonLength = 60;

QString translate(const char *text)
{
    return QCoreApplication::translate("SipStatus", text);
}

} // namespace

QString sipStatusText(int statusCode, const QString &reason)
{
    // The reason phrase comes from the network: keep it short, on one line, and without
    // anything QML could take for markup.
    QString phrase = reason.simplified();
    phrase.remove(u'<');
    phrase.truncate(kMaxReasonLength);
    return phrase.isEmpty() ? QString::number(statusCode)
                            : QStringLiteral("%1 %2").arg(QString::number(statusCode), phrase);
}

QString describeSipFailure(int statusCode, const QString &reason)
{
    const QString status = sipStatusText(statusCode, reason);
    switch (statusCode) {
    case 401:
    case 407:
        return translate("The PBX did not accept the account credentials; check the username and password (%1).").arg(status);
    case 403:
        return translate("The PBX does not allow this call (%1).").arg(status);
    case 404:
    case 604:
        return translate("The number was not found (%1).").arg(status);
    case 408:
        return translate("No response from the PBX or the other side (%1).").arg(status);
    case 410:
        return translate("The number is no longer in service (%1).").arg(status);
    case 480:
        return translate("The other side is not available right now (%1).").arg(status);
    case 484:
        return translate("The number is incomplete (%1).").arg(status);
    case 486:
    case 600:
        return translate("The line is busy (%1).").arg(status);
    case 488:
    case 606:
        return translate("The other side doesn't support the enabled audio codecs or the media encryption setting (%1).").arg(status);
    case 503:
        return translate("The PBX or the network is unavailable (%1).").arg(status);
    case 603:
        return translate("The call was declined (%1).").arg(status);
    }
    return translate("The call failed (%1).").arg(status);
}
