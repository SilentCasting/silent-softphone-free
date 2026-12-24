// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/SipAccount.h"

#include <QString>

// A server address as typed by the user, reduced to "host" or "host:port". Also accepts
// "sip:host:port", with or without ";lr", which is how many guides write a proxy.
// Returns an empty string when the text is not a server address.
QString normalizedServerAddress(const QString &text);

// "pbx.example.com:5061" -> "pbx.example.com"
QString serverHost(const QString &address);

// ";transport=tcp"; empty for UDP, the default.
QString transportParameter(SipAccount::Transport transport);

// Adds the account's transport to a call URI that doesn't name one. PJSIP refuses to encrypt
// the audio of a call unless its URI (or the account's proxy) says that signaling uses TLS.
QString withTransport(const QString &uri, SipAccount::Transport transport);
