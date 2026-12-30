// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The questions to the system are asked by AppPermissions.java; Phone.onPermissionsChanged()
// calls refresh() when the user has answered or comes back from the system settings.

#include "platform/Permissions.h"

#include <QJniObject>

namespace {

constexpr auto kPhoneClass = "io/github/silentcasting/silentsoftphonefree/Phone";
const QString kDenied = QStringLiteral("denied");

QString permissionStatus(const char *name)
{
    const QJniObject status = QJniObject::callStaticObjectMethod(
        kPhoneClass, "permissionStatus", "(Ljava/lang/String;)Ljava/lang/String;",
        QJniObject::fromString(QLatin1String(name)).object<jstring>());
    return status.toString();
}

void callPhone(const char *method, const QString &name)
{
    QJniObject::callStaticMethod<void>(kPhoneClass, method, "(Ljava/lang/String;)V",
                                       QJniObject::fromString(name).object<jstring>());
}

} // namespace

Permissions::Permissions(QObject *parent)
    : QObject(parent)
{
    refresh();
}

bool Permissions::isSupported() const
{
    return true;
}

void Permissions::refresh()
{
    const QString battery = permissionStatus("battery");
    const QString lockScreen = permissionStatus("lockScreen");
    const bool different = m_battery != battery || m_lockScreen != lockScreen;
    m_battery = battery;
    m_lockScreen = lockScreen;
    setMicrophone(permissionStatus("microphone"));
    setNotifications(permissionStatus("notifications"));
    if (different)
        emit changed();
}

void Permissions::requestMicrophone()
{
    // After a second refusal Android doesn't ask again; only its settings can change it.
    if (m_microphone == kDenied)
        openSettings(QStringLiteral("microphone"));
    else
        callPhone("requestPermission", QStringLiteral("microphone"));
}

void Permissions::requestNotifications()
{
    if (m_notifications == kDenied)
        openSettings(QStringLiteral("notifications"));
    else
        callPhone("requestPermission", QStringLiteral("notifications"));
}

void Permissions::requestMissing()
{
    callPhone("requestPermission", QStringLiteral("missing"));
}

void Permissions::openSettings(const QString &permission) const
{
    callPhone("openSettings", permission);
}

void Permissions::setMicrophone(const QString &status)
{
    if (m_microphone == status)
        return;
    m_microphone = status;
    emit changed();
}

void Permissions::setNotifications(const QString &status)
{
    if (m_notifications == status)
        return;
    m_notifications = status;
    emit changed();
}
