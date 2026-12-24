// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QStringList>

// Runs the real SIP stack against a server without the UI, for tests/sip_test.py:
//
//   --sip-probe domain=127.0.0.1:5060 user=1001 password=secret [transport=udp|tcp|tls]
//               [encryption=off|optional|required] [ca=<file>] [proxy=<host:port>]
//               [stun=<host:port>] [call=<number> | answer=yes]
//
// Registers, then makes or answers one call if asked to, and prints "probe ..." lines with
// the results to stderr. Sound goes to a silent device. Needs a QCoreApplication.
int runSipProbe(const QStringList &arguments);
