// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The Android side is io.github.silentcasting.silentsoftphonefree.Phone (android/src). It runs
// on Android's UI thread, everything here on Qt's, so each callback is posted over.

#include "platform/Mobile.h"

#include "controllers/PhoneController.h"
#include "core/CallSession.h"
#include "platform/Permissions.h"
#include "settings/CallSettings.h"
#include "ui/FilePicker.h"

#include <QColor>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QLoggingCategory>
#include <QPointer>
#include <QSettings>

#include <iterator>

Q_LOGGING_CATEGORY(lcMobile, "silentsoftphone.mobile")

namespace {

constexpr auto kPhoneClass = "io/github/silentcasting/silentsoftphonefree/Phone";
constexpr auto kBackgroundCallsKey = "mobile/backgroundCalls";

// The same numbers as in Phone.java.
enum JavaCallState { NoCall = 0, Alerting = 1, Connecting = 2, Active = 3, Held = 4 };

QPointer<Mobile> g_mobile;

template <typename Function>
void post(Function function)
{
    QMetaObject::invokeMethod(qApp, std::move(function), Qt::QueuedConnection);
}

template <typename... Args>
void callPhone(const char *method, const char *signature, Args... args)
{
    QJniObject::callStaticMethod<void>(kPhoneClass, method, signature, args...);
}

jstring javaString(const QJniObject &string)
{
    return string.object<jstring>();
}

JavaCallState javaState(const CallSession *call)
{
    if (!call)
        return NoCall;
    switch (call->state()) {
    case CallSession::Alerting: return Alerting;
    case CallSession::Dialing:
    case CallSession::Ringing:  return Connecting;
    case CallSession::Active:   return Active;
    case CallSession::Held:     return Held;
    case CallSession::Ended:    return NoCall;
    }
    return NoCall;
}

} // namespace

Mobile::Mobile(PhoneController *phone, CallSettings *settings, Permissions *permissions,
               FilePicker *filePicker, QObject *parent)
    : QObject(parent)
    , m_phone(phone)
    , m_settings(settings)
    , m_permissions(permissions)
    , m_filePicker(filePicker)
    , m_backgroundCalls(QSettings().value(kBackgroundCallsKey, true).toBool())
{
    g_mobile = this;

    static const JNINativeMethod methods[] = {
        { "onAnswer", "()V", reinterpret_cast<void *>(+[](JNIEnv *, jclass) {
            post([] { if (g_mobile) g_mobile->m_phone->answer(); });
        }) },
        { "onHangup", "()V", reinterpret_cast<void *>(+[](JNIEnv *, jclass) {
            post([] { if (g_mobile) g_mobile->m_phone->hangup(); });
        }) },
        { "onQuit", "()V", reinterpret_cast<void *>(+[](JNIEnv *, jclass) {
            // Not quit(): that asks the window, and Main.qml refuses to close it on a phone.
            post([] { QCoreApplication::exit(); });
        }) },
        { "onNetworkChanged", "()V", reinterpret_cast<void *>(+[](JNIEnv *, jclass) {
            post([] { if (g_mobile) g_mobile->m_phone->networkChanged(); });
        }) },
        { "onPermissionsChanged", "()V", reinterpret_cast<void *>(+[](JNIEnv *, jclass) {
            post([] { if (g_mobile) g_mobile->m_permissions->refresh(); });
        }) },
        { "onLockedChanged", "(Z)V", reinterpret_cast<void *>(+[](JNIEnv *, jclass, jboolean locked) {
            post([locked] { if (g_mobile) g_mobile->setLocked(locked); });
        }) },
        { "onAudioRoutesChanged", "(Ljava/lang/String;Ljava/lang/String;)V",
          reinterpret_cast<void *>(+[](JNIEnv *, jclass, jstring routes, jstring current) {
            const QStringList list = QJniObject(routes).toString().split(u',', Qt::SkipEmptyParts);
            post([list, route = QJniObject(current).toString()] {
                if (g_mobile)
                    g_mobile->setAudioRoutes(list, route);
            });
        }) },
        { "onCertificateChosen", "(Ljava/lang/String;)V",
          reinterpret_cast<void *>(+[](JNIEnv *, jclass, jstring path) {
            post([file = QJniObject(path).toString()] {
                if (g_mobile)
                    emit g_mobile->m_filePicker->certificateChosen(file);
            });
        }) },
    };
    if (!QJniEnvironment().registerNativeMethods(kPhoneClass, methods, int(std::size(methods)))) {
        qCCritical(lcMobile) << "the Java part of the app is missing";
        return;
    }

    connect(m_phone, &PhoneController::registrationChanged, this, &Mobile::updateRegistration);
    connect(m_settings, &CallSettings::changed, this, &Mobile::updateCall);
    connect(m_phone, &PhoneController::currentCallChanged, this, [this] {
        if (CallSession *call = m_phone->currentCall())
            connect(call, &CallSession::stateChanged, this, &Mobile::updateCall);
        updateCall();
        updateOnline();
    });
    connect(m_phone, &PhoneController::missedCall, this, [](const QString &caller) {
        callPhone("missedCall", "(Ljava/lang/String;)V", javaString(QJniObject::fromString(caller)));
    });
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, &Mobile::updateOnline);
    connect(m_permissions, &Permissions::changed, this, &Mobile::updateMicrophone);

    updateMicrophone();
    updateRegistration();
    callPhone("start", "(Z)V", jboolean(m_backgroundCalls));
}

Mobile::~Mobile()
{
    g_mobile = nullptr;
    callPhone("stop", "()V");
}

bool Mobile::isAvailable() const
{
    return true;
}

void Mobile::updateMicrophone()
{
    const bool allowed = m_permissions->microphone() == QLatin1String("granted");
    if (m_microphoneAllowed == allowed)
        return;
    m_microphoneAllowed = allowed;
    m_phone->setMicrophoneAllowed(allowed);
}

void Mobile::setBackgroundCalls(bool enabled)
{
    if (m_backgroundCalls == enabled)
        return;
    m_backgroundCalls = enabled;
    QSettings().setValue(kBackgroundCallsKey, enabled);
    callPhone("setBackgroundCalls", "(Z)V", jboolean(enabled));
    emit backgroundCallsChanged();
}

void Mobile::selectAudioRoute(const QString &route)
{
    callPhone("selectAudioRoute", "(Ljava/lang/String;)V", javaString(QJniObject::fromString(route)));
}

bool Mobile::playKeyTone(QChar digit)
{
    callPhone("playKeyTone", "(Ljava/lang/String;)V", javaString(QJniObject::fromString(QString(digit))));
    return true;
}

void Mobile::setTheme(bool dark, const QColor &barColor)
{
    callPhone("setTheme", "(ZI)V", jboolean(dark), jint(barColor.rgb()));
}

void Mobile::moveToBackground()
{
    callPhone("moveToBackground", "()V");
}

void Mobile::shareFile(const QString &path)
{
    callPhone("shareFile", "(Ljava/lang/String;)V", javaString(QJniObject::fromString(path)));
}

void Mobile::updateCall()
{
    const CallSession *call = m_phone->currentCall();
    const JavaCallState state = javaState(call);
    const QJniObject name = QJniObject::fromString(state == NoCall ? QString() : call->displayName());
    const QJniObject number = QJniObject::fromString(state == NoCall ? QString() : call->number());
    callPhone("callChanged", "(ILjava/lang/String;Ljava/lang/String;Z)V", jint(state), javaString(name),
              javaString(number), jboolean(m_settings->ringtone()));
}

void Mobile::updateRegistration()
{
    callPhone("registrationChanged", "(ZLjava/lang/String;)V",
              jboolean(m_phone->registrationStatus() == QLatin1String("registered")),
              javaString(QJniObject::fromString(m_phone->registrationText())));
}

// Without background calls Android may freeze the app as soon as it leaves the screen. Sign
// off then, so the PBX knows at once that this phone doesn't answer.
void Mobile::updateOnline()
{
    const Qt::ApplicationState state = QGuiApplication::applicationState();
    if (state == Qt::ApplicationActive)
        m_phone->setOnline(true);
    else if (state == Qt::ApplicationSuspended && !m_backgroundCalls && !m_phone->inCall())
        m_phone->setOnline(false);
}

void Mobile::setLocked(bool locked)
{
    if (m_locked == locked)
        return;
    m_locked = locked;
    emit lockedChanged();
}

void Mobile::setAudioRoutes(const QStringList &routes, const QString &current)
{
    if (m_audioRoutes == routes && m_audioRoute == current)
        return;
    m_audioRoutes = routes;
    m_audioRoute = current;
    emit audioRoutesChanged();
}

// FilePicker for Android: Phone.java shows the system's file list and copies the choice.

FilePicker::FilePicker(QObject *parent)
    : QObject(parent)
{
}

void FilePicker::chooseCertificate(const QString &)
{
    callPhone("chooseCertificate", "()V");
}
