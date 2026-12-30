// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class CallSettings;
class FilePicker;
class Permissions;
class PhoneController;

// What a phone needs around calls and a desktop doesn't: registration that survives in the
// background, the system's incoming-call notification and ringtone, a choice of speaker,
// and following the phone from one network to another.
//
// Mobile_android.cpp implements it together with the Java classes in android/src. Elsewhere
// (Mobile.cpp) `available` is false and nothing happens.
class Mobile : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ isAvailable CONSTANT)
    // Stay registered while the app is not on the screen, so calls still ring.
    Q_PROPERTY(bool backgroundCalls READ backgroundCalls WRITE setBackgroundCalls NOTIFY backgroundCallsChanged)
    // A call can be shown over the lock screen; the rest of the app must stay hidden then.
    Q_PROPERTY(bool locked READ isLocked NOTIFY lockedChanged)
    // Where a call can be heard: "earpiece", "speaker", "headset", "bluetooth".
    Q_PROPERTY(QStringList audioRoutes READ audioRoutes NOTIFY audioRoutesChanged)
    Q_PROPERTY(QString audioRoute READ audioRoute NOTIFY audioRoutesChanged)

public:
    Mobile(PhoneController *phone, CallSettings *settings, Permissions *permissions,
           FilePicker *filePicker, QObject *parent = nullptr);
    ~Mobile() override;

    static constexpr bool ringsByItself()
    {
#ifdef Q_OS_ANDROID
        return true;
#else
        return false;
#endif
    }

    // Returns false if the SIP stack has to play the tone.
    static bool playKeyTone(QChar digit);

    bool isAvailable() const;
    bool backgroundCalls() const { return m_backgroundCalls; }
    void setBackgroundCalls(bool enabled);
    bool isLocked() const { return m_locked; }
    QStringList audioRoutes() const { return m_audioRoutes; }
    QString audioRoute() const { return m_audioRoute; }
    // For the clock and the system's navigation bar around the app.
    void setTheme(bool dark, const QColor &barColor);

    Q_INVOKABLE void selectAudioRoute(const QString &route);
    // What the back button does on the first screen: the app goes away but keeps running.
    Q_INVOKABLE void moveToBackground();
    // Offers the file to other apps (mail, messengers): a phone has no folder to open.
    Q_INVOKABLE void shareFile(const QString &path);

signals:
    void backgroundCallsChanged();
    void lockedChanged();
    void audioRoutesChanged();

private:
    void updateCall();
    void updateRegistration();
    void updateOnline();
    void updateMicrophone();
    void setLocked(bool locked);
    void setAudioRoutes(const QStringList &routes, const QString &current);

    PhoneController *m_phone;
    CallSettings *m_settings;
    Permissions *m_permissions;
    FilePicker *m_filePicker;
    bool m_backgroundCalls = true;
    bool m_microphoneAllowed = true;
    bool m_locked = false;
    QStringList m_audioRoutes;
    QString m_audioRoute;
};
