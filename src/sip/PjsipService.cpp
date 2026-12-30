// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// pjsua2 first: on Windows it must pull in winsock2.h before anything includes windows.h.
#include <pjsua2.hpp>
#include <pjmedia-audiodev/errno.h>

#include "sip/PjsipService.h"

#include "core/SipAddress.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QStringList>
#include <QTimer>

#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

#include <memory>
#include <optional>
#include <utility>

Q_LOGGING_CATEGORY(lcSip, "silentsoftphone.sip")

namespace {

constexpr int kPollIntervalMs = 10;
constexpr int kKeyToneOnMs = 120;
constexpr int kKeyToneOffMs = 20;
constexpr short kKeyToneVolume = 8000; // PJMEDIA default is noticeably loud for UI feedback
constexpr int kKeyToneIdleCheckMs = 250;
constexpr short kRingbackVolume = 6000;
constexpr unsigned kTlsHandshakeTimeoutMs = 10000;
// Longer than a SIP transaction (32 s), so an old account can finish its un-REGISTER.
constexpr int kOldTransportLifetimeMs = 40000;

QString fromStd(const std::string &value)
{
    return QString::fromStdString(value);
}

std::string toStd(const QString &value)
{
    return value.toStdString();
}

QString translate(const char *text)
{
    return QCoreApplication::translate("PjsipService", text);
}

// Forwards PJSIP's log to Qt logging (category "silentsoftphone.sip").
class QtLogWriter final : public pj::LogWriter
{
public:
    void write(const pj::LogEntry &entry) override
    {
        QString message = fromStd(entry.msg).trimmed();
        // SRTP keys show up in SDP ("a=crypto:1 ... inline:<key>") and in PJSIP's own messages
        // ("TX: ... key=<key>"). They must not end up in the log file.
        static const QRegularExpression srtpKey(QStringLiteral(R"re(\b(inline:|key=)[^\s|]+)re"));
        message.replace(srtpKey, QStringLiteral("\\1***"));
        if (entry.level <= 1)
            qCWarning(lcSip).noquote() << message;
        else
            qCDebug(lcSip).noquote() << message;
    }
};

// "\"Olena\" <sip:1002@pbx>;tag=x" -> { "Olena", "sip:1002@pbx" }
std::pair<QString, QString> parseNameAddr(const QString &value)
{
    static const QRegularExpression nameAddr(QStringLiteral(R"re(^\s*(?:"([^"]*)"|([^<]*?))\s*<([^>]+)>)re"));
    const QRegularExpressionMatch match = nameAddr.match(value);
    if (!match.hasMatch())
        return { QString(), value.trimmed() };
    const QString name = match.captured(1).isEmpty() ? match.captured(2).trimmed() : match.captured(1);
    return { name, match.captured(3) };
}

// PJSIP opens the sound device before sending an INVITE, so a microphone or speaker
// problem stops an outgoing call before it reaches the PBX.
QString describeCallError(const pj::Error &error)
{
    const bool audioDevice = error.status >= PJMEDIA_AUDIODEV_ERRNO_START
                          && error.status <= PJMEDIA_AUDIODEV_ERRNO_END;
    const QString reason = fromStd(error.reason);
    if (audioDevice || reason.contains(QLatin1String("sound"), Qt::CaseInsensitive)
        || reason.contains(QLatin1String("audio"), Qt::CaseInsensitive))
        return translate("The microphone or speaker could not be opened (%1).").arg(reason);
    return reason;
}

// The certificates in a PEM or DER file, as PEM; empty if there are none. OpenSSL reads them,
// not QSslCertificate: Qt can't do that on Android without an OpenSSL library of its own.
std::string readCertificates(const QByteArray &file)
{
    const std::unique_ptr<BIO, decltype(&BIO_free)> in(BIO_new_mem_buf(file.constData(), int(file.size())), BIO_free);
    const std::unique_ptr<BIO, decltype(&BIO_free)> out(BIO_new(BIO_s_mem()), BIO_free);
    const auto write = [&out](X509 *certificate) {
        PEM_write_bio_X509(out.get(), certificate);
        X509_free(certificate);
    };
    while (X509 *certificate = PEM_read_bio_X509(in.get(), nullptr, nullptr, nullptr))
        write(certificate);
    if (BIO_pending(out.get()) == 0) {
        (void)BIO_reset(in.get());
        if (X509 *certificate = d2i_X509_bio(in.get(), nullptr))
            write(certificate);
    }
    ERR_clear_error(); // the loop ends with "no more certificates", which PJSIP must not see

    char *data = nullptr;
    const long size = BIO_get_mem_data(out.get(), &data);
    return size > 0 ? std::string(data, size_t(size)) : std::string();
}

// PEM bundle of the CAs that the system trusts.
std::string systemCertificates()
{
    std::string bundle;
#ifdef Q_OS_ANDROID
    // The first directory is the list that Android 14 and later keep up to date.
    for (const char *path : { "/apex/com.android.conscrypt/cacerts", "/system/etc/security/cacerts" }) {
        const QDir directory(QString::fromLatin1(path));
        for (const QString &name : directory.entryList({ QStringLiteral("*.0") }, QDir::Files)) {
            QFile file(directory.filePath(name));
            if (file.open(QIODevice::ReadOnly))
                bundle += readCertificates(file.readAll());
        }
        if (!bundle.empty())
            break;
    }
#else
    for (const QSslCertificate &certificate : QSslConfiguration::systemCaCertificates())
        bundle += certificate.toPem().toStdString();
#endif
    return bundle;
}

// PEM bundle for checking server certificates: the system's CAs (OpenSSL doesn't read the
// Windows and macOS certificate stores itself) plus the account's own CA file, if any.
// `error` is set if that file can't be used.
std::string trustedCertificates(const QString &caFile, QString *error)
{
    if (caFile.isEmpty())
        return systemCertificates();
    QFile file(caFile);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = translate("the CA certificate file could not be opened: %1").arg(QDir::toNativeSeparators(caFile));
        return {};
    }
    const std::string own = readCertificates(file.readAll());
    if (own.empty()) {
        *error = translate("the CA certificate file contains no certificate: %1").arg(QDir::toNativeSeparators(caFile));
        return {};
    }
    return systemCertificates() + own;
}

// Why PJSIP refused a server certificate; status is a set of pj_ssl_cert_verify_flag_t.
QString describeCertificateError(unsigned status, const QString &host)
{
    if (status & PJ_SSL_CERT_EREVOKED)
        return translate("the certificate of %1 was revoked").arg(host);
    if (status & PJ_SSL_CERT_EVALIDITY_PERIOD)
        return translate("the certificate of %1 has expired or is not valid yet").arg(host);
    if (status & (PJ_SSL_CERT_EUNTRUSTED | PJ_SSL_CERT_EISSUER_NOT_FOUND | PJ_SSL_CERT_EISSUER_MISMATCH))
        return translate("the certificate of %1 is not trusted; if the PBX uses its own certificate, "
                         "choose its CA file in the account settings").arg(host);
    if (status & PJ_SSL_CERT_EIDENTITY_NOT_MATCH)
        return translate("the server's certificate was issued for another name, not for %1").arg(host);
    return translate("the certificate of %1 was rejected (code %2)").arg(host).arg(status, 0, 16);
}

pjmedia_srtp_use srtpUse(SipAccount::MediaEncryption encryption)
{
    switch (encryption) {
    case SipAccount::MediaEncryption::Off:      return PJMEDIA_SRTP_DISABLED;
    case SipAccount::MediaEncryption::Optional: return PJMEDIA_SRTP_OPTIONAL;
    case SipAccount::MediaEncryption::Required: return PJMEDIA_SRTP_MANDATORY;
    }
    return PJMEDIA_SRTP_DISABLED;
}

// Options for an audio-only offer. By default PJSIP also offers a real-time text stream, which
// the app doesn't support and which makes the INVITE larger for no reason.
pj::CallOpParam audioOffer()
{
    pj::CallOpParam param(true);
    param.opt.textCount = 0;
    return param;
}

// Compiled-in ways to agree on SRTP keys: SDES, DTLS-SRTP.
QStringList srtpKeyExchanges()
{
    pjmedia_srtp_keying_method methods[PJMEDIA_SRTP_KEYINGS_COUNT];
    unsigned count = PJMEDIA_SRTP_KEYINGS_COUNT;
    QStringList names;
    if (pjmedia_srtp_enum_keying(&count, methods) != PJ_SUCCESS)
        return names;
    for (unsigned i = 0; i < count; ++i) {
        names += methods[i] == PJMEDIA_SRTP_KEYING_SDES ? QStringLiteral("SDES")
                                                        : QStringLiteral("DTLS-SRTP");
    }
    return names;
}

} // namespace

class PjsipService::PjEndpoint final : public pj::Endpoint
{
public:
    explicit PjEndpoint(PjsipService &service)
        : m_service(service)
    {
    }

    void onTransportState(const pj::OnTransportStateParam &param) override
    {
        if (param.state == PJSIP_TP_STATE_DISCONNECTED && param.lastError == PJSIP_TLS_ECERTVERIF)
            m_service.onCertificateRejected(param.tlsInfo.verifyStatus);
    }

    void onNatCheckStunServersComplete(const pj::OnNatCheckStunServersCompleteParam &param) override
    {
        const QString server = fromStd(param.name);
        const QString error = param.status == PJ_SUCCESS ? QString() : fromStd(utilStrError(param.status));
        // Queued: the account must not be changed from inside this callback.
        QMetaObject::invokeMethod(&m_service, [&service = m_service, server, error] {
            service.onStunServerChecked(server, error);
        }, Qt::QueuedConnection);
    }

private:
    PjsipService &m_service;
};

class PjsipService::PjCall final : public pj::Call
{
public:
    PjCall(PjsipService &service, pj::Account &account, int callId = PJSUA_INVALID_ID)
        : pj::Call(account, callId)
        , m_service(service)
    {
    }

    void onCallState(pj::OnCallStateParam &) override
    {
        const pj::CallInfo info = getInfo();
        switch (info.state) {
        case PJSIP_INV_STATE_CALLING:
            m_service.postCallState(info.id, CallSession::Dialing);
            break;
        case PJSIP_INV_STATE_EARLY:
            if (info.role == PJSIP_ROLE_UAC)
                m_service.postCallState(info.id, CallSession::Ringing);
            break;
        case PJSIP_INV_STATE_CONFIRMED:
            m_answered = true;
            m_service.postCallState(info.id, CallSession::Active);
            break;
        case PJSIP_INV_STATE_DISCONNECTED:
            qCInfo(lcSip) << "call" << info.id << "ended:" << info.lastStatusCode << fromStd(info.lastReason);
            // A final error response (or a local timeout / transport error, which PJSIP
            // reports as 408 / 503) to our INVITE: tell the user why the call didn't happen.
            if (info.role == PJSIP_ROLE_UAC && !m_answered && info.lastStatusCode >= 300)
                m_service.postCallRejected(info.id, int(info.lastStatusCode), fromStd(info.lastReason));
            m_service.postCallState(info.id, CallSession::Ended);
            m_service.releaseCall(this);
            break;
        default:
            break;
        }
    }

    void onCallMediaState(pj::OnCallMediaStateParam &) override
    {
        const pj::CallInfo info = getInfo();
        bool localHold = false;
        for (unsigned i = 0; i < info.media.size(); ++i) {
            const pj::CallMediaInfo &media = info.media[i];
            if (media.type != PJMEDIA_TYPE_AUDIO)
                continue;
            if (media.status == PJSUA_CALL_MEDIA_ACTIVE || media.status == PJSUA_CALL_MEDIA_REMOTE_HOLD)
                connectAudio(int(i));
            else if (media.status == PJSUA_CALL_MEDIA_LOCAL_HOLD)
                localHold = true;
        }
        if (info.state == PJSIP_INV_STATE_CONFIRMED)
            m_service.postCallState(info.id, localHold ? CallSession::Held : CallSession::Active);
    }

    bool hasAudio() const { return m_audioIndex >= 0; }

    CallMediaInfo media()
    {
        CallMediaInfo info;
        info.codec = m_codec;
        if (m_audioIndex < 0)
            return info;
        try {
            const pj::AudioMedia audio = getAudioMedia(m_audioIndex);
            // pjsua2 names levels from the port's side: "rx" is bridge -> call (what we
            // send), "tx" is call -> bridge (what the remote side sends us). 0..100.
            info.sendLevel = audio.getRxLevel() / 100.0;
            info.receiveLevel = audio.getTxLevel() / 100.0;
        } catch (const pj::Error &) {
        }
        info.encrypted = isEncrypted();
        return info;
    }

    void setMuted(bool muted)
    {
        m_muted = muted;
        if (m_audioIndex < 0)
            return;
        try {
            pj::AudioMedia media = getAudioMedia(m_audioIndex);
            pj::AudioMedia &capture = pj::Endpoint::instance().audDevManager().getCaptureDevMedia();
            if (muted)
                capture.stopTransmit(media);
            else
                capture.startTransmit(media);
        } catch (const pj::Error &error) {
            qCWarning(lcSip) << "mute failed:" << fromStd(error.info());
        }
    }

private:
    // The real state of the audio stream, not the account setting: with DTLS-SRTP it turns
    // true only after the handshake.
    bool isEncrypted()
    {
        pjmedia_transport_info transport;
        const pjmedia_srtp_info *srtp = nullptr;
        if (pjsua_call_get_med_transport_info(getId(), unsigned(m_audioIndex), &transport) == PJ_SUCCESS) {
            srtp = static_cast<const pjmedia_srtp_info *>(
                pjmedia_transport_info_get_spc_info(&transport, PJMEDIA_TRANSPORT_TYPE_SRTP));
        }
        const bool encrypted = srtp && srtp->active;
        if (m_encrypted != encrypted) {
            m_encrypted = encrypted;
            if (encrypted)
                qCInfo(lcSip).noquote() << "audio is encrypted with SRTP,"
                                        << QString::fromLatin1(srtp->tx_policy.name.ptr, srtp->tx_policy.name.slen);
            else
                qCInfo(lcSip) << "audio is not encrypted";
        }
        return encrypted;
    }

    void connectAudio(int index)
    {
        try {
            pj::AudioMedia media = getAudioMedia(index);
            pj::AudDevManager &devices = pj::Endpoint::instance().audDevManager();
            media.startTransmit(devices.getPlaybackDevMedia());
            if (!m_muted)
                devices.getCaptureDevMedia().startTransmit(media);
            m_audioIndex = index;
            m_service.onCallAudioConnected();

            const pj::StreamInfo stream = getStreamInfo(unsigned(index));
            m_codec = QStringLiteral("%1 %2 kHz").arg(fromStd(stream.codecName)).arg(stream.codecClockRate / 1000.0);
            qCInfo(lcSip) << "audio connected, codec" << m_codec;
        } catch (const pj::Error &error) {
            qCWarning(lcSip) << "audio connection failed:" << fromStd(error.info());
        }
    }

    PjsipService &m_service;
    bool m_answered = false; // got a 2xx, so the call really took place
    bool m_muted = false;
    int m_audioIndex = -1;
    QString m_codec;
    std::optional<bool> m_encrypted; // last state written to the log
};

class PjsipService::PjAccount final : public pj::Account
{
public:
    explicit PjAccount(PjsipService &service)
        : m_service(service)
    {
    }

    void onRegState(pj::OnRegStateParam &param) override
    {
        const pj::AccountInfo info = getInfo();
        if (info.regIsActive)
            m_service.onRegistered();
        else if (param.code / 100 == 2)
            m_service.setRegistrationState(RegistrationState::Unregistered);
        else
            m_service.onRegistrationFailed(int(param.code), fromStd(param.reason));
    }

    void onIncomingCall(pj::OnIncomingCallParam &param) override
    {
        m_service.handleIncomingCall(*this, param.callId);
    }

private:
    PjsipService &m_service;
};

struct PjsipService::Private
{
    explicit Private(PjsipService &service)
        : endpoint(service)
    {
    }

    PjEndpoint endpoint;
    std::unique_ptr<PjAccount> account;
    SipAccount settings;             // the user's settings behind `account`...
    pj::AccountConfig accountConfig; // ...and what they became for PJSIP
    QHash<int, PjCall *> calls;
    // Connected to the speaker only while playing, so the sound device can close when idle.
    std::unique_ptr<pj::ToneGenerator> keyTones;
    bool keyTonesConnected = false;
    QTimer keyToneIdleCheck;
    // Ringtone / ringback; connected to the speaker only while one plays.
    std::unique_ptr<pj::ToneGenerator> callTones;
    bool callTonesConnected = false;
    CallTone currentTone = CallTone::None;
    QTimer poller;
    bool ready = false;
    int udpTransport = -1;
    int tcpTransport = -1;
    int tlsTransport = -1;       // created for the first TLS account
    std::string tlsCertificates; // the CAs tlsTransport trusts
    QString certificateError;    // why the last TLS connection was refused
};

PjsipService::PjsipService(QObject *parent)
    : ISipService(parent)
    , d(std::make_unique<Private>(*this))
{
    try {
        d->endpoint.libCreate();

        pj::EpConfig config;
        config.uaConfig.userAgent = toStd(QStringLiteral("SilentSoftphoneFree/%1").arg(QCoreApplication::applicationVersion()));
        config.uaConfig.threadCnt = 0; // callbacks come from poll() on the GUI thread
        config.logConfig.level = 5;
        config.logConfig.consoleLevel = 4;
        config.logConfig.decor &= ~unsigned(PJ_LOG_HAS_NEWLINE);
        config.logConfig.writer = new QtLogWriter; // owned by the endpoint
        d->endpoint.libInit(config);

        pj::TransportConfig transport;
        transport.port = 0; // any free port, so we don't clash with other softphones
        d->udpTransport = d->endpoint.transportCreate(PJSIP_TRANSPORT_UDP, transport);
        try {
            d->tcpTransport = d->endpoint.transportCreate(PJSIP_TRANSPORT_TCP, transport);
        } catch (const pj::Error &error) {
            qCWarning(lcSip) << "TCP transport unavailable:" << fromStd(error.info());
        }

        d->endpoint.libStart();
        d->ready = true;
        logAudioDevices();
    } catch (const pj::Error &error) {
        qCCritical(lcSip) << "PJSIP initialisation failed:" << fromStd(error.info());
    }

    connect(&d->poller, &QTimer::timeout, this, [this] { d->endpoint.libHandleEvents(0); });
    if (d->ready)
        d->poller.start(kPollIntervalMs);

    d->keyToneIdleCheck.setInterval(kKeyToneIdleCheckMs);
    connect(&d->keyToneIdleCheck, &QTimer::timeout, this, &PjsipService::releaseKeyTonesWhenIdle);
}

PjsipService::~PjsipService()
{
    d->poller.stop();
    if (d->ready) {
        try {
            d->endpoint.hangupAllCalls();
        } catch (const pj::Error &) {
        }
    }
    d->keyToneIdleCheck.stop();
    d->keyTones.reset(); // media ports must go before libDestroy()
    d->callTones.reset();
    qDeleteAll(d->calls);
    d->calls.clear();
    d->account.reset();
    try {
        d->endpoint.libDestroy();
    } catch (const pj::Error &) {
    }
}

bool PjsipService::isReady() const
{
    return d->ready;
}

QString PjsipService::diagnostics() const
{
    if (!d->ready)
        return QStringLiteral("PJSIP not initialised");
    const auto state = [](int id) { return id >= 0 ? QStringLiteral("yes") : QStringLiteral("no"); };
    return QStringLiteral("PJSIP %1, transports: UDP %2, TCP %3, TLS %4; SRTP: %5")
        .arg(fromStd(d->endpoint.libVersion().full), state(d->udpTransport),
             state(d->tcpTransport), state(d->tlsTransport), srtpKeyExchanges().join(QStringLiteral(", ")));
}

bool PjsipService::checkEncryption()
{
    if (!d->ready || srtpKeyExchanges().isEmpty())
        return false;
    QString error;
    const std::string certificates = trustedCertificates({}, &error);
    return !certificates.empty() && tlsTransport(certificates) >= 0;
}

void PjsipService::useNullAudioDevice()
{
    try {
        d->endpoint.audDevManager().setNullDev();
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "null audio device failed:" << fromStd(error.info());
    }
}

// The trusted CAs belong to the transport, so an account with a different CA file needs a new
// one. Returns -1 if TLS is not available.
int PjsipService::tlsTransport(const std::string &certificates)
{
    if (d->tlsTransport >= 0 && d->tlsCertificates == certificates)
        return d->tlsTransport;

    pj::TransportConfig config;
    config.port = 0;
    config.tlsConfig.CaBuf = certificates;
    config.tlsConfig.verifyServer = true; // off by default
    config.tlsConfig.proto = PJ_SSL_SOCK_PROTO_TLS1_2 | PJ_SSL_SOCK_PROTO_TLS1_3;
    config.tlsConfig.msecTimeout = kTlsHandshakeTimeoutMs;
    int transport = -1;
    try {
        transport = d->endpoint.transportCreate(PJSIP_TRANSPORT_TLS, config);
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "TLS transport unavailable:" << fromStd(error.info());
        return -1;
    }

    const int previous = std::exchange(d->tlsTransport, transport);
    d->tlsCertificates = certificates;
    if (previous >= 0) {
        QTimer::singleShot(kOldTransportLifetimeMs, this, [this, previous] {
            try {
                d->endpoint.transportClose(previous);
            } catch (const pj::Error &error) {
                qCWarning(lcSip) << "closing the old TLS transport failed:" << fromStd(error.info());
            }
        });
    }
    return transport;
}

void PjsipService::registerAccount(const SipAccount &account)
{
    if (!d->ready) {
        setRegistrationState(RegistrationState::Failed, tr("SIP stack is not initialised"));
        return;
    }

    d->account.reset(); // drops the previous registration
    d->settings = account;
    d->certificateError.clear();
    setRegistrationState(RegistrationState::Registering);

    int transportId = account.transport == SipAccount::Transport::Tcp ? d->tcpTransport : d->udpTransport;
    if (account.transport == SipAccount::Transport::Tls) {
        QString error;
        const std::string certificates = trustedCertificates(account.caFile, &error);
        if (!error.isEmpty()) {
            setRegistrationState(RegistrationState::Failed, error);
            return;
        }
        transportId = tlsTransport(certificates);
    } else if (account.mediaEncryption == SipAccount::MediaEncryption::Required) {
        setRegistrationState(RegistrationState::Failed, tr("media encryption needs the TLS transport"));
        return;
    }
    if (transportId < 0) {
        setRegistrationState(RegistrationState::Failed, tr("transport is not available"));
        return;
    }

    pj::AccountConfig config;
    const QString aor = account.uri();
    const QString displayName = QString(account.displayName).replace(u'"', QStringLiteral("\\\""));
    config.idUri = toStd(displayName.isEmpty() ? aor : QStringLiteral("\"%1\" <%2>").arg(displayName, aor));
    const QString transport = transportParameter(account.transport);
    if (account.proxy.isEmpty()) {
        config.regConfig.registrarUri = toStd(QStringLiteral("sip:%1%2").arg(account.domain, transport));
    } else {
        // The transport is for the way to the proxy; how the proxy reaches the PBX is its business.
        config.regConfig.registrarUri = toStd(QStringLiteral("sip:%1").arg(account.domain));
        config.sipConfig.proxies.push_back(toStd(QStringLiteral("<sip:%1%2;lr>").arg(account.proxy, transport)));
        // A proxy may add a Path header, which a PBX accepts only from a client that supports it
        // (RFC 3327). PJSIP says so itself over TCP and TLS, but not over UDP.
        if (account.transport == SipAccount::Transport::Udp) {
            pj::SipHeader supported;
            supported.hName = "Supported";
            supported.hValue = "path";
            config.regConfig.headers.push_back(supported);
        }
    }
    config.sipConfig.authCreds.push_back(
        pj::AuthCredInfo("digest", "*", toStd(account.username), 0, toStd(account.password)));
    config.sipConfig.transportId = transportId;
    // SDES keys are readable in the SIP messages, so without TLS there is no encryption.
    if (account.transport == SipAccount::Transport::Tls)
        config.mediaConfig.srtpUse = srtpUse(account.mediaEncryption);
    // PJSIP keeps one STUN server for all accounts, so each account must say if it uses it.
    // STUN is for audio only: the public address for signaling comes from the PBX's replies.
    config.natConfig.sipStunUse = PJSUA_STUN_USE_DISABLED;
    config.natConfig.mediaStunUse = PJSUA_STUN_USE_DISABLED; // until onStunServerChecked()

    try {
        auto pjAccount = std::make_unique<PjAccount>(*this);
        pjAccount->create(config);
        d->account = std::move(pjAccount);
        d->accountConfig = config;
        if (!account.stunServer.isEmpty())
            d->endpoint.natUpdateStunServers({ toStd(account.stunServer) }, false);
    } catch (const pj::Error &error) {
        if (d->account)
            qCWarning(lcSip) << "STUN server" << account.stunServer << "can't be used:" << fromStd(error.info());
        else
            setRegistrationState(RegistrationState::Failed, fromStd(error.reason));
    }
}

void PjsipService::unregisterAccount()
{
    // Deleting the pjsua account sends the un-REGISTER and drops it, so a stale
    // account can't be used for calls afterwards.
    d->account.reset();
    setRegistrationState(RegistrationState::Unregistered);
}

void PjsipService::networkChanged()
{
    if (!d->ready || !d->account)
        return;
    qCInfo(lcSip) << "the network changed, reconnecting";
    try {
        d->endpoint.handleIpChange(pj::IpChangeParam());
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "reconnecting after a network change failed:" << fromStd(error.info());
    }
}

void PjsipService::setMicrophoneAllowed(bool allowed)
{
    if (!d->ready)
        return;
    try {
        // An open device is opened again in the new mode, otherwise the next call does it.
        d->endpoint.audDevManager().setSndDevMode(PJSUA_SND_DEV_NO_IMMEDIATE_OPEN
                                                  | (allowed ? 0 : PJSUA_SND_DEV_SPEAKER_ONLY));
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "switching the sound device failed:" << fromStd(error.info());
    }
}

int PjsipService::makeCall(const QString &uri)
{
    if (!d->account) {
        emit callFailed(tr("No SIP account is registered."));
        return -1;
    }

    auto call = std::make_unique<PjCall>(*this, *d->account);
    try {
        pj::CallOpParam param = audioOffer();
        // With a proxy, the account's route already names the transport.
        const QString destination = d->settings.proxy.isEmpty() ? withTransport(uri, d->settings.transport) : uri;
        call->makeCall(toStd(destination), param);
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "call to" << uri << "failed:" << fromStd(error.info());
        emit callFailed(describeCallError(error));
        return -1;
    }
    const int callId = call->getId();
    d->calls.insert(callId, call.release());
    return callId;
}

void PjsipService::answer(int callId)
{
    PjCall *call = findCall(callId);
    if (!call)
        return;
    try {
        pj::CallOpParam param;
        param.statusCode = PJSIP_SC_OK;
        call->answer(param);
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "answer failed:" << fromStd(error.info());
    }
}

void PjsipService::hangup(int callId)
{
    PjCall *call = findCall(callId);
    if (!call)
        return;
    try {
        pj::CallOpParam param;
        const pj::CallInfo info = call->getInfo();
        if (info.role == PJSIP_ROLE_UAS && info.state < PJSIP_INV_STATE_CONNECTING)
            param.statusCode = PJSIP_SC_DECLINE; // rejecting a ringing incoming call
        call->hangup(param);
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "hangup failed:" << fromStd(error.info());
    }
}

void PjsipService::setHold(int callId, bool hold)
{
    PjCall *call = findCall(callId);
    if (!call)
        return;
    try {
        pj::CallOpParam param = audioOffer();
        if (hold) {
            call->setHold(param);
        } else {
            param.opt.flag = PJSUA_CALL_UNHOLD;
            call->reinvite(param);
        }
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "hold/resume failed:" << fromStd(error.info());
    }
}

void PjsipService::setMute(int callId, bool mute)
{
    if (PjCall *call = findCall(callId))
        call->setMuted(mute);
}

void PjsipService::sendDtmf(int callId, const QString &digits, DtmfMethod method)
{
    PjCall *call = findCall(callId);
    if (!call)
        return;

    const auto send = [&](pjsua_dtmf_method pjMethod, const char *name) {
        pj::CallSendDtmfParam param;
        param.method = pjMethod;
        param.digits = toStd(digits);
        call->sendDtmf(param);
        qCInfo(lcSip) << "DTMF" << digits << "sent via" << name;
    };

    try {
        if (method == DtmfMethod::SipInfo)
            send(PJSUA_DTMF_METHOD_SIP_INFO, "SIP INFO");
        else
            send(PJSUA_DTMF_METHOD_RFC2833, "RFC 2833");
        return;
    } catch (const pj::Error &error) {
        if (method != DtmfMethod::Auto) {
            qCWarning(lcSip) << "DTMF failed:" << fromStd(error.info());
            return;
        }
        // Typically the remote SDP has no telephone-event, so RFC 2833 isn't possible.
        qCInfo(lcSip) << "RFC 2833 DTMF unavailable, falling back to SIP INFO:" << fromStd(error.info());
    }

    try {
        send(PJSUA_DTMF_METHOD_SIP_INFO, "SIP INFO");
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "DTMF failed:" << fromStd(error.info());
    }
}

CallMediaInfo PjsipService::callMedia(int callId) const
{
    PjCall *call = findCall(callId);
    return call ? call->media() : CallMediaInfo{};
}

void PjsipService::playKeyTone(QChar digit)
{
    if (!d->ready)
        return;
    try {
        if (!d->keyTones) {
            auto tones = std::make_unique<pj::ToneGenerator>();
            tones->createToneGenerator();
            d->keyTones = std::move(tones);
        }
        if (!d->keyTonesConnected) {
            d->keyTones->startTransmit(d->endpoint.audDevManager().getPlaybackDevMedia());
            d->keyTonesConnected = true;
        }

        pj::ToneDigit tone;
        tone.digit = digit.toLatin1();
        tone.on_msec = kKeyToneOnMs;
        tone.off_msec = kKeyToneOffMs;
        tone.volume = kKeyToneVolume;
        d->keyTones->playDigits(pj::ToneDigitVector{ tone });
        d->keyToneIdleCheck.start();
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "key tone failed:" << fromStd(error.info());
    }
}

void PjsipService::playTone(CallTone tone)
{
    // Call states reach PhoneController queued, so the request for ringback can arrive
    // after early media is already connected; the PBX's own audio wins then.
    if (tone == CallTone::Ringback) {
        for (const PjCall *call : std::as_const(d->calls)) {
            if (call->hasAudio()) {
                tone = CallTone::None;
                break;
            }
        }
    }
    if (!d->ready || tone == d->currentTone)
        return;
    d->currentTone = tone;

    const auto makeTone = [](short freq1, short freq2, short onMs, short offMs, short volume) {
        pj::ToneDesc desc;
        desc.freq1 = freq1;
        desc.freq2 = freq2;
        desc.on_msec = onMs;
        desc.off_msec = offMs;
        desc.volume = volume; // 0 = PJMEDIA default
        return desc;
    };

    try {
        pj::AudioMedia &speaker = d->endpoint.audDevManager().getPlaybackDevMedia();
        if (tone == CallTone::None) {
            if (d->callTones)
                d->callTones->stop();
            if (d->callTonesConnected) {
                d->callTones->stopTransmit(speaker);
                d->callTonesConnected = false;
            }
            return;
        }

        if (!d->callTones) {
            auto generator = std::make_unique<pj::ToneGenerator>();
            generator->createToneGenerator();
            d->callTones = std::move(generator);
        }
        pj::ToneDescVector pattern;
        if (tone == CallTone::Incoming) // classic double ring: two short bursts, then a pause
            pattern = { makeTone(440, 480, 400, 200, 0), makeTone(440, 480, 400, 2000, 0) };
        else // ringback as used in Ukraine and most of Europe: 425 Hz, 1 s on, 4 s off
            pattern = { makeTone(425, 0, 1000, 4000, kRingbackVolume) };
        d->callTones->stop();
        d->callTones->play(pattern, true);
        if (!d->callTonesConnected) {
            d->callTones->startTransmit(speaker);
            d->callTonesConnected = true;
        }
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "call tone failed:" << fromStd(error.info());
    }
}

void PjsipService::onCallAudioConnected()
{
    // The call carries its own audio now (answered, or the PBX sends early media such as
    // its own ringback), so a locally generated ringback would only get in the way.
    if (d->currentTone == CallTone::Ringback)
        playTone(CallTone::None);
}

void PjsipService::releaseKeyTonesWhenIdle()
{
    if (!d->keyTones || d->keyTones->isBusy())
        return;
    d->keyToneIdleCheck.stop();
    if (!d->keyTonesConnected)
        return;
    try {
        d->keyTones->stopTransmit(d->endpoint.audDevManager().getPlaybackDevMedia());
    } catch (const pj::Error &) {
    }
    d->keyTonesConnected = false;
}

// Written to the log at startup: which sound devices PJSIP sees and which it uses.
void PjsipService::logAudioDevices()
{
    try {
        pj::AudDevManager &devices = d->endpoint.audDevManager();
        const pj::AudioDevInfoVector2 list = devices.enumDev2();
        qCInfo(lcSip) << "audio devices:" << list.size();
        for (int i = 0; i < int(list.size()); ++i) {
            const pj::AudioDevInfo &device = list[i];
            qCInfo(lcSip).noquote() << QStringLiteral("  [%1] %2 (%3) inputs=%4 outputs=%5")
                                           .arg(i)
                                           .arg(fromStd(device.name), fromStd(device.driver))
                                           .arg(device.inputCount)
                                           .arg(device.outputCount);
        }
        const auto deviceName = [&devices](int id) {
            try {
                return fromStd(devices.getDevInfo(id).name);
            } catch (const pj::Error &error) {
                return QStringLiteral("unavailable: ") + fromStd(error.reason);
            }
        };
        qCInfo(lcSip).noquote() << "default input:" << deviceName(devices.getCaptureDev());
        qCInfo(lcSip).noquote() << "default output:" << deviceName(devices.getPlaybackDev());
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "audio device list failed:" << fromStd(error.info());
    }
}

QList<SipCodec> PjsipService::codecs() const
{
    QList<SipCodec> result;
    if (!d->ready)
        return result;
    try {
        for (const pj::CodecInfo &codec : d->endpoint.codecEnum2())
            result.append({ fromStd(codec.codecId), int(codec.priority) });
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "codec list failed:" << fromStd(error.info());
    }
    return result;
}

void PjsipService::setCodecPriority(const QString &codecId, int priority)
{
    if (!d->ready)
        return;
    try {
        d->endpoint.codecSetPriority(toStd(codecId), pj_uint8_t(qBound(0, priority, 255)));
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "codec priority failed for" << codecId << fromStd(error.info());
    }
}

void PjsipService::setRegistrationState(RegistrationState state, const QString &reason)
{
    if (m_registrationState == state && reason.isEmpty())
        return;
    m_registrationState = state;
    emit registrationStateChanged(state, reason);
}

void PjsipService::onRegistered()
{
    d->certificateError.clear();
    setRegistrationState(RegistrationState::Registered);
}

void PjsipService::onRegistrationFailed(int statusCode, const QString &reason)
{
    QString text = QStringLiteral("%1 %2").arg(QString::number(statusCode), reason);
    // PJSIP reports its own network errors as 408, 502 or 503.
    const bool unreachable = statusCode == 408 || statusCode == 502 || statusCode == 503;
    if (!d->certificateError.isEmpty())
        text = std::exchange(d->certificateError, {});
    else if (unreachable && !d->settings.proxy.isEmpty())
        text = tr("no connection to the SIP proxy %1 (%2)").arg(d->settings.proxy, text);
    setRegistrationState(RegistrationState::Failed, text);
}

// Arrives just before the failure of the request that opened the connection.
void PjsipService::onCertificateRejected(unsigned verifyStatus)
{
    const SipAccount &account = d->settings;
    d->certificateError = describeCertificateError(
        verifyStatus, serverHost(account.proxy.isEmpty() ? account.domain : account.proxy));
    qCWarning(lcSip).noquote() << "TLS connection refused:" << d->certificateError;
}

// STUN is switched on only now, when the server has answered. Otherwise a wrong or silent
// server would hold up every call: PJSIP waits for it, and that would be on the GUI thread.
void PjsipService::onStunServerChecked(const QString &server, const QString &error)
{
    if (!d->account || d->settings.stunServer.isEmpty())
        return;
    if (!error.isEmpty()) {
        qCWarning(lcSip).noquote() << "STUN server" << d->settings.stunServer
                                   << "doesn't work, calls go on without it:" << error;
        return;
    }
    if (server != d->settings.stunServer)
        return; // the answer is for the previous account
    d->accountConfig.natConfig.mediaStunUse = PJSUA_STUN_USE_DEFAULT;
    try {
        d->account->modify(d->accountConfig);
        qCInfo(lcSip).noquote() << "STUN server" << server << "is used for audio";
    } catch (const pj::Error &pjError) {
        qCWarning(lcSip) << "enabling STUN failed:" << fromStd(pjError.info());
    }
}

void PjsipService::postCallState(int callId, CallSession::State state)
{
    // Queued, so a state change raised from inside makeCall() reaches PhoneController
    // only after it has created the CallSession for the returned id.
    QMetaObject::invokeMethod(this, [this, callId, state] { emit callStateChanged(callId, state); },
                              Qt::QueuedConnection);
}

void PjsipService::postCallRejected(int callId, int statusCode, const QString &reason)
{
    // Queued like postCallState(), so it arrives just before the matching Ended state.
    QMetaObject::invokeMethod(this, [this, callId, statusCode, reason] { emit callRejected(callId, statusCode, reason); },
                              Qt::QueuedConnection);
}

void PjsipService::handleIncomingCall(PjAccount &account, int callId)
{
    auto *call = new PjCall(*this, account, callId);
    d->calls.insert(callId, call);

    const pj::CallInfo info = call->getInfo();
    try {
        pj::CallOpParam ringing;
        ringing.statusCode = PJSIP_SC_RINGING;
        call->answer(ringing);
    } catch (const pj::Error &error) {
        qCWarning(lcSip) << "180 Ringing failed:" << fromStd(error.info());
    }

    const auto [name, uri] = parseNameAddr(fromStd(info.remoteUri));
    emit incomingCall(callId, uri, name);
}

void PjsipService::releaseCall(PjCall *call)
{
    // pjsua2 calls must be deleted after DISCONNECTED, but not from inside their callback.
    QTimer::singleShot(0, this, [this, call] {
        for (auto it = d->calls.begin(); it != d->calls.end(); ++it) {
            if (it.value() == call) {
                d->calls.erase(it);
                break;
            }
        }
        delete call;
    });
}

PjsipService::PjCall *PjsipService::findCall(int callId) const
{
    return d->calls.value(callId, nullptr);
}
