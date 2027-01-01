// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Platforms without a system tray (Android): only the window handling remains.

#include "ui/TrayController.h"

#include <QCoreApplication>
#include <QWindow>

TrayController::TrayController(PhoneController *phone, AccountManager *accounts, QObject *parent)
    : QObject(parent)
    , m_phone(phone)
    , m_accounts(accounts)
{
}

TrayController::~TrayController() = default;

void TrayController::attach(QWindow *window)
{
    m_window = window;
}

void TrayController::showWindow()
{
    if (m_window)
        m_window->show();
}

void TrayController::hideWindow() {}
void TrayController::notifyHiddenToTray() {}

void TrayController::quit()
{
    QCoreApplication::exit();
}
