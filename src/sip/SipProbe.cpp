// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sip/SipProbe.h"

#include "core/SipStatus.h"
#include "sip/PjsipService.h"

#include <QCoreApplication>
#include <QTimer>

#include <cstdio>

namespace {

constexpr int kStunCheckMs = 1500;   // time for the STUN server to answer before the call
constexpr int kCallCheckMs = 1000;   // connected for this long, then look at the audio
constexpr int kTimeoutMs = 60000;

void report(const char *what, const QString &result)
{
    std::fprintf(stderr, "probe %s: %s\n", what, qPrintable(result));
    std::fflush(stderr);
}

} // namespace

int runSipProbe(const QStringList &arguments)
{
    SipAccount account;
    QString number;
    bool answer = false;
    for (const QString &argument : arguments) {
        const QString key = argument.section(u'=', 0, 0);
        const QString value = argument.section(u'=', 1);
        if (key == QLatin1String("domain"))
            account.domain = value;
        else if (key == QLatin1String("user"))
            account.username = value;
        else if (key == QLatin1String("password"))
            account.password = value;
        else if (key == QLatin1String("transport"))
            account.transport = value == QLatin1String("tls") ? SipAccount::Transport::Tls
                              : value == QLatin1String("tcp") ? SipAccount::Transport::Tcp
                              : SipAccount::Transport::Udp;
        else if (key == QLatin1String("encryption"))
            account.mediaEncryption = value == QLatin1String("required") ? SipAccount::MediaEncryption::Required
                                    : value == QLatin1String("optional") ? SipAccount::MediaEncryption::Optional
                                    : SipAccount::MediaEncryption::Off;
        else if (key == QLatin1String("ca"))
            account.caFile = value;
        else if (key == QLatin1String("proxy"))
            account.proxy = value;
        else if (key == QLatin1String("stun"))
            account.stunServer = value;
        else if (key == QLatin1String("call"))
            number = value;
        else if (key == QLatin1String("answer"))
            answer = true;
    }

    PjsipService sip;
    if (!sip.isReady()) {
        report("error", QStringLiteral("PJSIP did not start"));
        return EXIT_FAILURE;
    }
    sip.useNullAudioDevice();

    using State = ISipService::RegistrationState;
    bool registered = false;
    const auto finish = [] { QCoreApplication::exit(EXIT_SUCCESS); };

    QObject::connect(&sip, &ISipService::registrationStateChanged, &sip, [&](State state, const QString &reason) {
        if (state == State::Failed) {
            report("registration", QStringLiteral("failed: ") + reason);
            QTimer::singleShot(0, &sip, finish);
        } else if (state == State::Registered && !registered) {
            registered = true;
            report("registration", QStringLiteral("ok"));
            if (!number.isEmpty()) {
                QTimer::singleShot(account.stunServer.isEmpty() ? 0 : kStunCheckMs, &sip, [&] {
                    if (sip.makeCall(QStringLiteral("sip:%1@%2").arg(number, account.domain)) < 0)
                        finish();
                });
            } else if (!answer) {
                QTimer::singleShot(0, &sip, finish);
            }
        }
    });
    QObject::connect(&sip, &ISipService::incomingCall, &sip, [&](int callId, const QString &uri) {
        report("incoming call", uri);
        sip.answer(callId);
    });
    QObject::connect(&sip, &ISipService::callFailed, &sip, [](const QString &reason) {
        report("call", QStringLiteral("not started: ") + reason);
    });
    QObject::connect(&sip, &ISipService::callRejected, &sip, [](int, int statusCode, const QString &reason) {
        report("call", QStringLiteral("rejected: ") + sipStatusText(statusCode, reason));
    });
    QObject::connect(&sip, &ISipService::callStateChanged, &sip, [&](int callId, CallSession::State state) {
        if (state == CallSession::Active) {
            QTimer::singleShot(kCallCheckMs, &sip, [&sip, callId] {
                const CallMediaInfo media = sip.callMedia(callId);
                report("call", QStringLiteral("connected, %1, %2")
                                   .arg(media.encrypted ? QStringLiteral("encrypted") : QStringLiteral("not encrypted"),
                                        media.codec));
                sip.hangup(callId);
            });
        } else if (state == CallSession::Ended) {
            report("call", QStringLiteral("ended"));
            QTimer::singleShot(0, &sip, finish);
        }
    });
    QTimer::singleShot(kTimeoutMs, &sip, [] {
        report("error", QStringLiteral("timed out"));
        QCoreApplication::exit(EXIT_FAILURE);
    });

    sip.registerAccount(account);
    return QCoreApplication::exec();
}
