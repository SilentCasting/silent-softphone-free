// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/ISipService.h"

#include <memory>
#include <string>

// ISipService on top of PJSIP's pjsua2 API.
//
// PJSIP runs without its own worker threads: a timer polls the endpoint on the GUI
// thread, so every pjsua2 callback (and every signal) is delivered on the GUI thread.
// pjsua2 headers stay inside the .cpp to keep them out of the rest of the app.
class PjsipService final : public ISipService
{
    Q_OBJECT

public:
    explicit PjsipService(QObject *parent = nullptr);
    ~PjsipService() override;

    bool isReady() const;
    // One-line summary of the PJSIP version, transports and SRTP key exchange methods.
    QString diagnostics() const;
    // Opens the TLS transport the way an account without its own CA file does. False if TLS,
    // SRTP or the system's CA certificates are missing (--sip-check).
    bool checkEncryption();
    // Replaces the sound card with a silent device, for tests on machines without one.
    void useNullAudioDevice();

    RegistrationState registrationState() const override { return m_registrationState; }
    void registerAccount(const SipAccount &account) override;
    void unregisterAccount() override;
    void networkChanged() override;
    void setMicrophoneAllowed(bool allowed) override;

    int makeCall(const QString &uri) override;
    void answer(int callId) override;
    void hangup(int callId) override;
    void setHold(int callId, bool hold) override;
    void setMute(int callId, bool mute) override;
    void sendDtmf(int callId, const QString &digits, DtmfMethod method) override;
    CallMediaInfo callMedia(int callId) const override;

    void playKeyTone(QChar digit) override;
    void playTone(CallTone tone) override;

    QList<SipCodec> codecs() const override;
    void setCodecPriority(const QString &codecId, int priority) override;

private:
    class PjEndpoint;
    class PjAccount;
    class PjCall;
    struct Private;

    void setRegistrationState(RegistrationState state, const QString &reason = {});
    void onRegistered();
    void onRegistrationFailed(int statusCode, const QString &reason);
    void onCertificateRejected(unsigned verifyStatus);
    void onStunServerChecked(const QString &server, const QString &error);
    int tlsTransport(const std::string &certificates);
    void postCallState(int callId, CallSession::State state);
    void postCallRejected(int callId, int statusCode, const QString &reason);
    void handleIncomingCall(PjAccount &account, int callId);
    void releaseCall(PjCall *call);
    PjCall *findCall(int callId) const;
    void releaseKeyTonesWhenIdle();
    void logAudioDevices();
    void onCallAudioConnected();

    std::unique_ptr<Private> d;
    RegistrationState m_registrationState = RegistrationState::Unregistered;
};
