// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Desktop systems: nothing to do. The Android implementation is Mobile_android.cpp.

#include "platform/Mobile.h"

Mobile::Mobile(PhoneController *phone, CallSettings *settings, Permissions *permissions,
               FilePicker *filePicker, QObject *parent)
    : QObject(parent)
    , m_phone(phone)
    , m_settings(settings)
    , m_permissions(permissions)
    , m_filePicker(filePicker)
{
}

Mobile::~Mobile() = default;

bool Mobile::isAvailable() const
{
    return false;
}

void Mobile::setBackgroundCalls(bool) {}
void Mobile::selectAudioRoute(const QString &) {}
bool Mobile::playKeyTone(QChar) { return false; }
void Mobile::setTheme(bool, const QColor &) {}
void Mobile::moveToBackground() {}
void Mobile::shareFile(const QString &) {}
