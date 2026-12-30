// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/SmokeTest.h"

#include "app/Application.h"
#include "app/Diagnostics.h"
#include "controllers/PhoneController.h"
#include "core/CallSession.h"
#include "core/SipAddress.h"
#include "models/CallHistoryModel.h"
#include "platform/Mobile.h"
#include "settings/AccountManager.h"
#include "ui/StatusIcon.h"
#include "ui/ThemeManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QTemporaryDir>

#include <cstdio>

namespace {

constexpr int kTickMs = 100;
constexpr int kStepTimeoutMs = 15000;
constexpr int kSettleMs = 300; // let bindings, layouts and animations settle before a screenshot

int g_qmlWarnings = 0;

void messageHandler(QtMsgType type, const QMessageLogContext &, const QString &message)
{
    std::fprintf(stderr, "%s\n", qPrintable(message));
    std::fflush(stderr);
    if (type != QtDebugMsg && type != QtInfoMsg && message.contains(QLatin1String(".qml")))
        ++g_qmlWarnings;
}

QString historyValue(const CallHistoryModel *history, int row, int role)
{
    return history->data(history->index(row), role).toString();
}

// The mock backend saves nothing, so check the history file on its own: entries written
// before status codes existed still load, and a failed call keeps its code after a restart.
bool historyStorageWorks()
{
    const QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("history.json"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(R"([{"name":"","number":"1001","kind":"outgoing","startedAt":"2026-01-01T10:00:00","duration":5}])");
    file.close();
    {
        CallHistoryModel history(path);
        CallRecord failed;
        failed.number = QStringLiteral("1002");
        failed.statusCode = 404;
        failed.statusReason = QStringLiteral("Not Found");
        history.addRecord(failed);
    }
    const CallHistoryModel history(path);
    return history.rowCount() == 2
        && historyValue(&history, 0, CallHistoryModel::StatusTextRole) == QLatin1String("404 Not Found")
        && historyValue(&history, 1, CallHistoryModel::NumberRole) == QLatin1String("1001")
        && historyValue(&history, 1, CallHistoryModel::StatusTextRole).isEmpty();
}

// The same for accounts: one saved before encryption, STUN and proxy existed still loads,
// and the new settings survive a restart. Runs on a settings file of its own.
bool accountStorageWorks()
{
    const QTemporaryDir directory;
    const QSettings::Format format = QSettings::defaultFormat();
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    {
        QSettings settings;
        settings.beginWriteArray("accounts", 1);
        settings.setArrayIndex(0);
        settings.setValue("username", "1001");
        settings.setValue("domain", "pbx.example.com");
        settings.setValue("transport", int(SipAccount::Transport::Tcp));
        settings.endArray();
    }

    bool ok = false;
    {
        AccountManager accounts(AccountManager::Storage::Persistent);
        const SipAccount old = accounts.current();
        ok = old.uri() == QLatin1String("sip:1001@pbx.example.com") && old.transport == SipAccount::Transport::Tcp
          && old.mediaEncryption == SipAccount::MediaEncryption::Off && old.caFile.isEmpty()
          && old.proxy.isEmpty() && old.stunServer.isEmpty();
        accounts.update(0, {
            { QStringLiteral("transport"), int(SipAccount::Transport::Tls) },
            { QStringLiteral("mediaEncryption"), int(SipAccount::MediaEncryption::Required) },
            { QStringLiteral("caFile"), QStringLiteral("ca.pem") },
            { QStringLiteral("proxy"), QStringLiteral("sip:proxy.example.com:5061;lr") },
            { QStringLiteral("stunServer"), QStringLiteral(" stun.example.com ") },
        });
    }
    {
        AccountManager accounts(AccountManager::Storage::Persistent);
        const SipAccount saved = accounts.current();
        ok = ok && saved.uri() == QLatin1String("sip:1001@pbx.example.com")
          && saved.transport == SipAccount::Transport::Tls
          && saved.mediaEncryption == SipAccount::MediaEncryption::Required
          && saved.caFile == QLatin1String("ca.pem")
          && saved.proxy == QLatin1String("proxy.example.com:5061")
          && saved.stunServer == QLatin1String("stun.example.com");
        // SRTP keys must not go out in plain SIP, so leaving TLS turns the encryption off.
        accounts.update(0, { { QStringLiteral("transport"), int(SipAccount::Transport::Udp) } });
        ok = ok && accounts.current().mediaEncryption == SipAccount::MediaEncryption::Off;
    }
    QSettings::setDefaultFormat(format);
    return ok;
}

bool addressRulesWork()
{
    const auto address = [](const char *text) { return normalizedServerAddress(QString::fromLatin1(text)); };
    for (const char *valid : { "pbx", "pbx.example.com", "192.168.1.10:5060", "[2001:db8::1]:5061", "a-b.example:1" }) {
        if (address(valid) != QLatin1String(valid))
            return false;
    }
    for (const char *invalid : { "", "a b", "host:", "host:0", "host:70000", "host:port", "http://host", "a..b",
                                 "user@host", "host;transport=tcp", "host/path" }) {
        if (!address(invalid).isEmpty())
            return false;
    }
    const auto uri = [](const char *text, SipAccount::Transport transport) {
        return withTransport(QString::fromLatin1(text), transport);
    };
    using Transport = SipAccount::Transport;
    return address(" sip:proxy.example.com:5080;lr ") == QLatin1String("proxy.example.com:5080")
        && serverHost(QStringLiteral("pbx.example.com:5061")) == QLatin1String("pbx.example.com")
        && serverHost(QStringLiteral("[2001:db8::1]:5061")) == QLatin1String("2001:db8::1")
        && uri("sip:1002@pbx", Transport::Udp) == QLatin1String("sip:1002@pbx")
        && uri("sip:1002@pbx", Transport::Tcp) == QLatin1String("sip:1002@pbx;transport=tcp")
        && uri("sip:1002@pbx:5061?Subject=x", Transport::Tls) == QLatin1String("sip:1002@pbx:5061;transport=tls?Subject=x")
        && uri("sip:1002@pbx;transport=udp", Transport::Tls) == QLatin1String("sip:1002@pbx;transport=udp")
        && uri("sips:1002@pbx", Transport::Tls) == QLatin1String("sips:1002@pbx");
}

} // namespace

SmokeTest::SmokeTest(Application &application, QQmlApplicationEngine &engine, const QString &screenshotDir)
    : m_application(application)
    , m_engine(engine)
    , m_screenshotDir(screenshotDir)
{
    if (!m_screenshotDir.isEmpty())
        QDir().mkpath(m_screenshotDir);
    m_ticker.setInterval(kTickMs);
    connect(&m_ticker, &QTimer::timeout, this, &SmokeTest::tick);
}

void SmokeTest::installMessageHandler()
{
    qInstallMessageHandler(messageHandler);
}

void SmokeTest::start()
{
    PhoneController *phone = m_application.phone();
    const CallHistoryModel *history = m_application.history();
    ThemeManager *theme = m_application.theme();
    const ThemeManager::Mode originalTheme = theme->mode();

    theme->setMode(ThemeManager::Light);
    saveTrayIcons();

    waitFor(QStringLiteral("history storage"), [] { return historyStorageWorks(); }, {});
    waitFor(QStringLiteral("account storage"), [] { return accountStorageWorks(); }, {});
    waitFor(QStringLiteral("server addresses"), [] { return addressRulesWork(); }, {});

    // Outgoing call: connect, DTMF, mute, hold, hang up.
    // A call that cannot start, or that the other side rejects, must explain why on the
    // dial screen.
    waitFor(QStringLiteral("registered"), [phone] { return phone->registrationStatus() == QLatin1String("registered"); },
            [phone] { phone->dial(QStringLiteral("fail")); });
    waitFor(QStringLiteral("call error shown"), [phone] { return !phone->callError().isEmpty() && !phone->inCall(); }, {});
    after(kSettleMs, QStringLiteral("call error screenshot"), [this, phone] {
        screenshot(QStringLiteral("0-call-error-light"));
        phone->clearCallError();
        phone->dial(QStringLiteral("busy"));
    });
    waitFor(QStringLiteral("rejected call explained"), [phone] {
        return !phone->inCall() && phone->callError().contains(QLatin1String("busy"), Qt::CaseInsensitive);
    }, {});
    waitFor(QStringLiteral("rejected call has its code in history"), [history] {
        return historyValue(history, 0, CallHistoryModel::NumberRole) == QLatin1String("busy")
            && historyValue(history, 0, CallHistoryModel::StatusTextRole) == QLatin1String("486 Busy Here")
            && historyValue(history, 0, CallHistoryModel::DurationTextRole).isEmpty();
    }, {});
    after(kSettleMs, QStringLiteral("rejected call screenshot"), [this, phone] {
        screenshot(QStringLiteral("0-call-rejected-light"));
        phone->clearCallError();
        phone->dial(QStringLiteral("1002"));
    });
    waitFor(QStringLiteral("outgoing call connected"), [this] { return callIn(CallSession::Active); }, {});
    waitFor(QStringLiteral("no lock on a call without encryption"), [this, phone] {
        return phone->currentCall() && !phone->currentCall()->codec().isEmpty() && !itemVisible("encryptedIcon");
    }, {});
    after(kSettleMs, QStringLiteral("call screenshot"), [this, phone] {
        screenshot(QStringLiteral("1-call-light"));
        phone->sendDtmf(QStringLiteral("5"));
        phone->toggleMute();
        phone->toggleHold();
    });
    waitFor(QStringLiteral("call on hold"), [this] { return callIn(CallSession::Held); },
            [phone] { phone->hangup(); });

    waitFor(QStringLiteral("successful call has no code in history"), [history] {
        return historyValue(history, 0, CallHistoryModel::NumberRole) == QLatin1String("1002")
            && historyValue(history, 0, CallHistoryModel::StatusTextRole).isEmpty();
    }, {});

    // Incoming call: the popup must appear; answer, then hang up.
    waitFor(QStringLiteral("idle after first call"), [this] { return idle(); },
            [this] { m_application.diagnostics()->simulateIncomingCall(); });
    waitFor(QStringLiteral("incoming popup shown"), [this] { return callIn(CallSession::Alerting) && popupVisible(); }, {});
    after(kSettleMs, QStringLiteral("incoming screenshot"), [this, phone] {
        screenshot(QStringLiteral("2-incoming-light"));
        phone->answer();
    });
    waitFor(QStringLiteral("incoming call connected"), [this] { return callIn(CallSession::Active) && !popupVisible(); },
            [phone] {
                phone->sendDtmf(QStringLiteral("1"));
                phone->hangup();
            });

    waitFor(QStringLiteral("idle after incoming call"), [this] { return idle(); },
            [this] { setRootProperty("currentTab", 2); });

    // History, then Settings with a ComboBox popup open, in both themes.
    after(kSettleMs, QStringLiteral("history light"), [this] {
        screenshot(QStringLiteral("3-history-light"));
        resizeWindow("height", 2300);
        setRootProperty("currentTab", 3);
        setComboPopupOpen("transportBox", true);
    });
    after(kSettleMs, QStringLiteral("settings light"), [this, theme] {
        screenshot(QStringLiteral("3-settings-light"));
        theme->setMode(ThemeManager::Dark);
    });
    after(kSettleMs, QStringLiteral("settings dark"), [this] {
        screenshot(QStringLiteral("3-settings-dark"));
        setComboPopupOpen("transportBox", false);
        setObjectProperty("transportBox", "currentIndex", 2);
        setObjectProperty("encryptionBox", "currentIndex", 2);
        setObjectProperty("settingsPage", "advancedOpen", true);
        setObjectProperty("stunField", "text", QStringLiteral("not a server"));
    });
    after(kSettleMs, QStringLiteral("settings with TLS and advanced fields"), [this] {
        screenshot(QStringLiteral("3-settings-tls-dark"));
        setRootProperty("currentTab", 0);
        resizeWindow("height", 640); // the window's minimum height
        m_application.accounts()->update(0, {
            { QStringLiteral("transport"), int(SipAccount::Transport::Tls) },
            { QStringLiteral("mediaEncryption"), int(SipAccount::MediaEncryption::Required) },
        });
    });
    waitFor(QStringLiteral("registered with encryption"), [phone] {
        return phone->registrationStatus() == QLatin1String("registered");
    }, [phone] { phone->dial(QStringLiteral("700")); });

    // Call layout at the minimum window height, then the wide layout.
    waitFor(QStringLiteral("second call connected"), [this] { return callIn(CallSession::Active); }, {});
    waitFor(QStringLiteral("lock on an encrypted call"), [this] { return itemVisible("encryptedIcon"); }, {});
    after(kSettleMs, QStringLiteral("call at minimum height"), [this] {
        screenshot(QStringLiteral("4-call-dark-min-height"));
        resizeWindow("width", 900);
    });
    after(kSettleMs, QStringLiteral("wide layout"), [this, phone] {
        screenshot(QStringLiteral("5-call-wide-dark"));
        phone->hangup();
    });
    waitFor(QStringLiteral("idle at the end"), [this] { return idle(); }, [theme, originalTheme] {
        theme->setMode(originalTheme);
    });

    m_stepClock.start();
    m_ticker.start();
}

void SmokeTest::waitFor(const QString &name, std::function<bool()> ready, std::function<void()> action)
{
    m_steps.append({ name, std::move(ready), std::move(action), 0 });
}

void SmokeTest::after(int delayMs, const QString &name, std::function<void()> action)
{
    m_steps.append({ name, [] { return true; }, std::move(action), delayMs });
}

void SmokeTest::tick()
{
    if (m_current >= m_steps.size()) {
        finish(g_qmlWarnings == 0, QStringLiteral("QML warnings: %1").arg(g_qmlWarnings));
        return;
    }

    const Step &step = m_steps.at(m_current);
    const qint64 elapsed = m_stepClock.elapsed();
    if (elapsed >= step.minimumWaitMs && step.ready()) {
        std::fprintf(stderr, "smoke step ok: %s (%lld ms)\n", qPrintable(step.name), elapsed);
        if (step.action)
            step.action();
        ++m_current;
        m_stepClock.restart();
    } else if (elapsed > kStepTimeoutMs) {
        finish(false, QStringLiteral("step '%1' timed out").arg(step.name));
    }
}

void SmokeTest::finish(bool success, const QString &message)
{
    m_ticker.stop();
    std::fprintf(stderr, "smoke test %s: %s\n", success ? "finished" : "FAILED", qPrintable(message));
    QCoreApplication::exit(success ? EXIT_SUCCESS : EXIT_FAILURE);
}

bool SmokeTest::callIn(int state) const
{
    const CallSession *call = m_application.phone()->currentCall();
    return call && call->state() == state;
}

bool SmokeTest::idle() const
{
    return !m_application.phone()->inCall();
}

bool SmokeTest::popupVisible() const
{
    if (Mobile::ringsByItself())
        return callIn(CallSession::Alerting); // the system shows the call there
    const QQuickWindow *popup = popupWindow();
    return popup && popup->isVisible();
}

QObject *SmokeTest::root() const
{
    const auto roots = m_engine.rootObjects();
    return roots.isEmpty() ? nullptr : roots.first();
}

QQuickWindow *SmokeTest::popupWindow() const
{
    for (QWindow *window : QGuiApplication::topLevelWindows()) {
        if (window->objectName() == QLatin1String("incomingCallWindow"))
            return qobject_cast<QQuickWindow *>(window);
    }
    return nullptr;
}

void SmokeTest::screenshot(const QString &name) const
{
    if (m_screenshotDir.isEmpty())
        return;
    const auto save = [this](QQuickWindow *window, const QString &file) {
        const QString path = m_screenshotDir + u'/' + file + QStringLiteral(".png");
        if (!window->grabWindow().save(path))
            std::fprintf(stderr, "screenshot failed: %s\n", qPrintable(path));
    };
    if (auto *window = qobject_cast<QQuickWindow *>(root()))
        save(window, name);
    if (QQuickWindow *popup = popupWindow(); popup && popup->isVisible())
        save(popup, name + QStringLiteral("-popup"));
}

// The tray icon in every status, at taskbar (32 px) and high-DPI (64 px) sizes, on
// light and dark backgrounds; the real tray can't be captured offscreen.
void SmokeTest::saveTrayIcons() const
{
    if (m_screenshotDir.isEmpty())
        return;
    const QStringList states = { QStringLiteral("registered"), QStringLiteral("registering"),
                                 QStringLiteral("failed"), QStringLiteral("offline"),
                                 QStringLiteral("registered") };
    const int columnWidth = 120;
    QImage sheet(columnWidth * int(states.size()) + 16, 2 * 80, QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&sheet);
    painter.fillRect(0, 0, sheet.width(), 80, QColor::fromRgb(0xF4F6F9));
    painter.fillRect(0, 80, sheet.width(), 80, QColor::fromRgb(0x0F1318));
    for (int row = 0; row < 2; ++row) {
        for (int i = 0; i < states.size(); ++i) {
            const int missed = i == states.size() - 1 ? 3 : 0;
            const int x = 16 + i * columnWidth;
            const int y = row * 80 + 8;
            painter.drawImage(x, y, StatusIcon::render(states.at(i), missed, 64));
            painter.drawImage(x + 72, y + 16, StatusIcon::render(states.at(i), missed, 32));
        }
    }
    painter.end();
    sheet.save(m_screenshotDir + QStringLiteral("/6-tray-icons.png"));
}

void SmokeTest::setComboPopupOpen(const char *objectName, bool open) const
{
    QObject *combo = root() ? root()->findChild<QObject *>(QLatin1String(objectName)) : nullptr;
    QObject *popup = combo ? combo->property("popup").value<QObject *>() : nullptr;
    if (popup)
        QMetaObject::invokeMethod(popup, open ? "open" : "close");
}

void SmokeTest::setObjectProperty(const char *objectName, const char *name, const QVariant &value) const
{
    QObject *object = root() ? root()->findChild<QObject *>(QLatin1String(objectName)) : nullptr;
    if (!object || !object->setProperty(name, value))
        std::fprintf(stderr, "smoke test: %s.%s could not be set\n", objectName, name);
}

bool SmokeTest::itemVisible(const char *objectName) const
{
    const auto *item = root() ? root()->findChild<QQuickItem *>(QLatin1String(objectName)) : nullptr;
    return item && item->isVisible();
}

void SmokeTest::setRootProperty(const char *name, const QVariant &value) const
{
    if (QObject *object = root())
        object->setProperty(name, value);
}

// On a phone the window always fills the screen.
void SmokeTest::resizeWindow(const char *dimension, int size) const
{
#ifndef Q_OS_ANDROID
    setRootProperty(dimension, size);
#else
    Q_UNUSED(dimension)
    Q_UNUSED(size)
#endif
}
