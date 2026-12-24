// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/SipAddress.h"

#include <QRegularExpression>

QString normalizedServerAddress(const QString &text)
{
    // Host name or IPv4 address, or an IPv6 address in brackets, then an optional port.
    static const QRegularExpression pattern(QStringLiteral(
        R"re(^(?:sip:)?((?:[a-z0-9_](?:[a-z0-9_.-]*[a-z0-9_])?|\[[0-9a-f:.]+\])(?::(\d{1,5}))?)(?:;lr)?$)re"),
        QRegularExpression::CaseInsensitiveOption);

    const QRegularExpressionMatch match = pattern.match(text.trimmed());
    if (!match.hasMatch() || match.captured(1).contains(QLatin1String("..")))
        return {};
    if (!match.captured(2).isEmpty()) {
        const int port = match.captured(2).toInt();
        if (port < 1 || port > 65535)
            return {};
    }
    return match.captured(1);
}

QString serverHost(const QString &address)
{
    if (address.startsWith(u'['))
        return address.mid(1, address.indexOf(u']') - 1);
    return address.section(u':', 0, 0);
}

QString transportParameter(SipAccount::Transport transport)
{
    switch (transport) {
    case SipAccount::Transport::Udp: return {};
    case SipAccount::Transport::Tcp: return QStringLiteral(";transport=tcp");
    case SipAccount::Transport::Tls: return QStringLiteral(";transport=tls");
    }
    return {};
}

QString withTransport(const QString &uri, SipAccount::Transport transport)
{
    if (!uri.startsWith(QLatin1String("sip:"), Qt::CaseInsensitive)
        || uri.contains(QLatin1String(";transport="), Qt::CaseInsensitive))
        return uri;
    // Parameters come before "?header=value".
    const qsizetype headers = uri.indexOf(u'?', qMax(qsizetype(0), uri.indexOf(u'@')));
    QString result = uri;
    result.insert(headers < 0 ? uri.size() : headers, transportParameter(transport));
    return result;
}
